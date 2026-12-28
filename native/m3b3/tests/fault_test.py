#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Linux x86-64 harness for the fault handler. Mock only context names, output path and mapping query."""
import re
import resource
import signal
import subprocess
import tempfile
from pathlib import Path

source = (Path(__file__).resolve().parents[1] / "lsfg_test.cpp").read_text()


def function(signature, offset=0):
    i = source.index(signature, offset)
    return source[i:source.index("\n}", i) + 2] + "\n"


code = r"""
#include <signal.h>
#include <stdint.h>
#include <sys/mman.h>
#include <unistd.h>
#include <fcntl.h>
#include <cassert>
#include <ucontext.h>
static bool secondary;
static void crash_handler(int, siginfo_t *, void *);
int sceKernelQueryMemoryProtection(void *p, void **start, void **end, uint32_t *prot)
{
    if (secondary) {
        secondary = false;
        // A concurrent entry must not reopen either file, even with no context.
        crash_handler(SIGFPE, nullptr, nullptr);
        asm volatile("mov (%%rax),%%rax"::"a"(0)); // real nested SIGSEGV
    }
    if ((uintptr_t)p >= 0x500000 && (uintptr_t)p < 0x7ff000000000) return -1;
    *start=(void*)0x400000;
    *end=(void*)0x800000000000;
    *prot=1;
    return 0;
}
"""
code += function("static void hex64(")
code += function("static bool crash_readable(")
code += function("static void crash_diag(", source.index('#include "loop_label.inc"'))
code += function("static void crash_handler(")
code = code.replace("/data/ps5-framegen-logs/", "")


def register(m):
    reg = m[1].upper()
    if reg in ("ONSTACK", "ADDR", "CS", "RFLAGS", "SS"):
        reg = "EFL"
    return "gregs[REG_" + reg + "]"


code = re.sub(r"mc_([a-z0-9]+)", register, code)
i = source.index("        struct sigaction sa = {};", source.index("/* Record synchronous faults"))
code += "int main(int, char **argv) {\n" + source[i:source.index("\n    }", i)]
code += r"""
    int signals[]={SIGBUS,SIGSEGV,SIGILL,SIGFPE};
    for (int s:signals) {
        struct sigaction installed={};
        assert(!sigaction(s,nullptr,&installed));
        for (int masked:signals) assert(sigismember(&installed.sa_mask,masked)==1);
    }
    assert(!crash_readable(1,128) && !crash_readable(0x7fffffffffffull,2) && !crash_readable(~0ull,128));
    int fd=open("empty",O_CREAT|O_RDWR,0600);
    auto p=(volatile char*)mmap(nullptr,4096,PROT_READ,MAP_SHARED,fd,0);
    switch(argv[1][0]) {
        case 'B':return *p;
        case 'N':secondary=true; [[fallthrough]];
        case 'I':asm volatile("ud2"); break;
        case 'F':asm volatile("xor %%ecx,%%ecx; div %%ecx":::"ecx","eax","edx"); break;
        case 'S':asm volatile("mov (%%rax),%%rax"::"a"(0)); break;
    }
}
"""
resource.setrlimit(resource.RLIMIT_CORE, (0, 0))
with tempfile.TemporaryDirectory() as temp:
    root = Path(temp)
    cpp = root / "test.cpp"
    cpp.write_text(code)
    subprocess.run(["g++", "-no-pie", "-O2", cpp, "-o", root / "test"], check=True)
    for fault in ["SEGV", "ILL", "FPE", "BUS", "NESTED"]:
        case = root / fault
        case.mkdir()
        result = subprocess.run([root / "test", fault], cwd=case, timeout=5)
        nested = fault == "NESTED"
        expected = signal.SIGSEGV if nested else getattr(signal, "SIG" + fault)
        assert result.returncode == -expected, (fault, result.returncode)
        regs = (case / "ps5-lsfg-crash.txt").read_text().splitlines()
        assert len(regs) == 7 and int(regs[0].split()[0], 16) == (signal.SIGILL if nested else expected)
        if not nested:
            assert len((case / "ps5-lsfg-crash-raw.txt").read_text().splitlines()) == 584
            diag = (case / "ps5-lsfg-crash-diag.txt").read_text().splitlines()
            assert int(diag[0].split("=")[1], 16) == expected
            assert len(diag) >= 41 and all(len(line) == 32 for line in diag[9:41])
        print(fault, "PASS")
