#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""stress_v145_ps5.py - end-to-end Base PS5 qualification of HelixFX v1.4.5 (contracts: v145-reset-safety).

Console access: checked FTP + a journal (ps5_harness_common). A failed listing or an unverified change stops the
run before further writes; every change is undone newest first in the finally: block, and only where the console
still holds what was written. Phase 0's intentional cleanup is reported apart from the owner's restore, and the
final report lists the exact delta against the owner's start. The game's pid comes from "launch hooked: pid N".
Crash evidence is scoped to that pid and to the active window (a planned close is not a crash). A klog gap makes
"zero crashes" a WARN, never a PASS.

  Phase 0  /data listed (checked) and kept as the owner's snapshot. The ELF must be --elf with its --elf-sha256
           (no ELF carries a version string). Unread triggers (shot-real, compare-go, tr-spawn file or folder,
           the pad file) STOP the run before anything is written; --discard-stale-triggers removes them with the
           game closed, as reported cleanup. Leftover testpad / shot-clean levels are removed as cleanup. The game
           is confirmed closed. Packs: both K pairs (w32 too) and lsfg.pack are required; without lsfg4.pack /
           ls1 / E / FSR4 their steps are skipped.
  Phase 1  Boot with testpad + trainer, Direct K 720p, LSFG 3.1, FG ON. Then FG OFF live (teardown complete,
           left=0) and a menu re-read. Then K HYBRID 4K (M1): "F4q: 4K gate open" or "4K step 2/3 (Output 4K):
           asked", then rout=3840x2160 and HXK_HYBRID. Then Direct K 720p through the menu (Upscaler row Left),
           Render 720P -> 1080P through the menu, and 5x 720P <-> 1080P. Each change needs exactly one reset,
           each reset after its own pool release, free memory compared at the same size, and no crash.
  Phase 2  FG ON (LSFG 3.1) and 5x 720P <-> 1080P. Then 3x R1 on K Hybrid 1080p and 3x R1 on Direct K 1080p.
           R1 ON needs "R1's comparison" + ups=off. The second R1 logs nothing: it needs the pad's ack, a fresh
           seq, ul=0, the mode's ups/rin/rout and its chain; "comparison over" is an unexpected exit. Then the
           generators through the menu's rows (switches + a verified closed -> open -> closed re-read):
           2 -> 3 -> 0 -> 1 -> 2, each needing "F4i: switching generator A -> B", then "Frame gen READY live",
           then a fresh fg=1 eng=. MOTION needs Mode LOCK 60 FG and LSFG 4.0 needs lsfg4.pack (skipped
           otherwise). Then FG OFF.
  Phase 3  capture_all_upscalers.py --burrito --freeze-time --clean-shot --test-f4k under a watchdog (Ctrl-Break,
           then kill; afterwards the child's journal is finished here), then analyze_upscalers.py on the valid
           shots only.
  Phase 5  (--native-4k-launch) Relaunch with hxk-native-4k, FG off, Direct K 720p + Output 4K, then capture
           --native-4k-launch (modes 00 + 11, HXK_720_2160).
  Phase 4  Always: planned close, the journal undone, menu-written switches back to the snapshot, testpad off,
           logs + klog archived to artifacts/ps5ctl/v145-live/<stamp>/ (incl. /data/ps5-devmem.txt), and a
           PASS / FAIL table.

usage:
  python stress_v145_ps5.py --elf PATH --elf-sha256 HEX [--host IP] [--phase 0,1,2,3,4] [--native-4k-launch]
  python stress_v145_ps5.py --dry-run | --self-test
"""
import argparse
import contextlib
import hashlib
import json
import os
import re
import shutil
import signal
import socket
import subprocess
import sys
import threading
import time
from pathlib import Path

from ps5_harness_common import (CheckedFtp, Journal, LogTail, Pad, PadError, FtpError, kv, pack_inventory, crash_lines,
                                state_json, state_unjson, state_repr, F4_LOG, WORKER_LOG, TRAINER_LOG, LOADER_LOG,
                                STATUS, PAD_FILE, SW, RE_HOOKED, RE_NORMAL_CLOSE, RE_CRS, SHORTCUTS, ROUTE_UPSCALING,
                                ROUTE_RENDER_720_TO_1080, ROUTE_RENDER_1080_TO_720, ROUTE_HYBRID_TO_DIRECT,
                                ROUTE_LEAVE_UPSCALING)

HERE = Path(__file__).resolve().parent
REPO = Path(__file__).resolve().parents[2]
PS5CTL = REPO / "tools" / "helixsr" / "ps5ctl.py"
ARCHIVE_ROOT = REPO / "artifacts" / "ps5ctl" / "v145-live"  # gitignored (artifacts/)
CAPTURE = HERE / "capture_all_upscalers.py"
ANALYZE = HERE / "analyze_upscalers.py"
DEFAULT_HOST = os.environ.get("PS5_HOST") or "192.168.0.210"
LOGDIR = "/data/ps5-framegen-logs"
DEVMEM = "/data/ps5-devmem.txt"  # driver/ps5vk_memory.c writes it in /data, not in the log folder
ARCHIVE_LOGS = [F4_LOG, WORKER_LOG, TRAINER_LOG, STATUS, LOADER_LOG, LOGDIR + "/ps5-fg-loader-prev.txt",
                LOGDIR + "/ps5-fg-events.txt", LOGDIR + "/ps5-lsfg-run.txt", LOGDIR + "/helixsr.txt",
                LOGDIR + "/ps5-heap.txt", LOGDIR + "/ps5-lsfg-crash.txt", LOGDIR + "/ps5-shot-last.txt", DEVMEM]
TRIGGERS = ["shot", "shot-gen", "shot-real", "compare-go", "tr-spawn"]  # tr-spawn is a FILE edge; a folder there is stuck for ever
CLEANUP = ["testpad", "shot-clean"]  # the harness's own levels left over from an earlier run
UPS = ["upscaler-taa", "upscaler-fsr4", "upscaler-fsr4full", "upscaler-helixsr", "upscaler-helixsr-fast", "upscaler-helixsr-k",
       "upscaler-helixsr-k-hybrid"]
SIZE = ["render-720", "render-1080", "output-4k"]
GEN_SWITCHES = ["lsfg", "lsfg4", "fsr3", "mvfg", "xrs"]
CRASH_FILES = [LOGDIR + "/ps5-lsfg-crash" + suffix + ".txt" for suffix in ("", "-raw", "-diag")]
ARCHIVE_LOGS.extend(CRASH_FILES[1:])
# generator: (switches, F5_ONE_* id, status eng=, label)
GENS = {"lsfg31": ({"lsfg"}, 2, "lsfg", "LSFG 3.1"), "lsfg40": ({"lsfg4"}, 3, "lsfg", "LSFG 4.0"),
        "motion": ({"mvfg"}, 0, "mvfg", "MOTION"), "fsr3": ({"fsr3"}, 1, "fsr3", "FSR3")}
# key -> (upscaler switch, render, output 4K, ups=, rin=, rout=, chain)
MODES = {
    "direct_k_720": ("helixsr-k", "720", False, "helixsr_k", "1280x720", "2560x1440", r"HXK_1440p"),
    "direct_k_1080": ("helixsr-k", "1080", False, "helixsr_k", "1920x1080", "2560x1440", r"HXK_1080_1440"),
    "hybrid_4k_720": ("helixsr-k-hybrid", "720", True, "helixsr_k_hybrid", "1280x720", "3840x2160", r"HXK_HYBRID"),
    "hybrid_4k_1080": ("helixsr-k-hybrid", "1080", True, "helixsr_k_hybrid", "1920x1080", "3840x2160",
                       r"HXK_HYBRID_1080"),
    "native_k_4k": ("helixsr-k", "720", True, "helixsr_k", "1280x720", "3840x2160", r"HXK_720_2160"),
}
LABEL = {"direct_k_720": "Direct K 720p", "direct_k_1080": "Direct K 1080p", "hybrid_4k_720": "K HYBRID 720p 4K",
         "hybrid_4k_1080": "K HYBRID 1080p 4K", "native_k_4k": "Native K 720p -> 4K"}
RE_POOL = re.compile(r"^fsr4 pool: released ([\d.]+) MiB \(([^;]*); kernel free ([\d.]+) MiB\)", re.M)
RE_VIDEO = re.compile(r"Remote\s*Play Status|VIDEO_OUT_EVENT|DEVICE_REMOVED", re.I)
RE_REMOTE = re.compile(r"Remote\s*Play Status\s*\(\s*\d+\s*->\s*([01])\s*\)", re.I)
RE_RESET = re.compile(r"^upscale: game reset requested #(\d+)", re.M)
RE_TEARDOWN = re.compile(r"F4i live: Frame gen OFF teardown complete[^\n]*?\(left=(\d+)\)[^\n]*")
RE_FG_READY = re.compile(r"F4i live: Frame gen READY live[^\n]*")
RE_FG_REFUSED = re.compile(r"F4i live: Frame gen refused[^\n]*")
RE_GATE = re.compile(r"F4q: (?:4K gate open|4K step 2/3 \(Output 4K\): asked)[^\n]*")
RE_R1_ON = re.compile(r"^upscale: Upscaler OFF for R1's comparison[^\n]*", re.M)
RE_R1_EXIT = re.compile(r"^menu: comparison over[^\n]*", re.M)  # expiry / stuck / another pick: never normal
RE_SWITCH = re.compile(r"F4i: switching generator (\d) -> (\d) after F4e retirement")
RE_GEN_REJECT = re.compile(r"F4i: (?:LSFG pack unavailable|LSFG unavailable, retiring|LSFG store refused)[^\n]*")


class Abort(Exception):
    """a step the rest of the phase depends on failed"""


# ====================================================================== the real console
class RealCtl:
    def __init__(self, host, archive, say):
        sys.path.insert(0, str(PS5CTL.parent))
        import ps5ctl  # noqa: E402  (close / cycle / confirm_closed only: its FTP class hides errors)
        from ps5_harness_common import RealTransport
        ps5ctl.HOST = host
        self.ps5ctl, self.host, self.archive, self.say = ps5ctl, host, Path(archive), say
        self.transport = lambda: RealTransport(host)
        self.klog, self.klog_lock, self.klog_stop, self.klog_file = [], threading.Lock(), threading.Event(), None
        self.video_events = []
        self.sleep, self.clock = time.sleep, time.time

    def port_open(self, port):
        try:
            socket.create_connection((self.host, port), timeout=3).close()
            return True
        except OSError:
            return False

    def _ps5ctl(self, args, timeout):
        cmd = [sys.executable, str(PS5CTL), "--host", self.host] + [str(a) for a in args]
        self.say("  $ ps5ctl " + " ".join(str(a) for a in args))
        try:
            p = subprocess.run(cmd, capture_output=True, timeout=timeout, env=dict(os.environ, MSYS_NO_PATHCONV="1"))
            out, rc = (p.stdout + p.stderr).decode("utf-8", "replace"), p.returncode
        except subprocess.TimeoutExpired as e:
            raw = e.stdout or b""
            out = (raw.decode("utf-8", "replace") if isinstance(raw, bytes) else raw) + f"\n(timed out after {timeout} s)"
            rc = 124
        with open(self.archive / "ps5ctl.log", "a", encoding="utf-8") as fh:
            fh.write(f"\n=== {time.strftime('%H:%M:%S')} ps5ctl {' '.join(map(str, args))} -> rc {rc}\n{out}")
        for line in out.strip().splitlines()[-4:]:
            self.say("    | " + line[:200])
        return rc, out

    def close_game(self):
        rc, out = self._ps5ctl(["close"], 150)
        if rc != 0:
            return False, out
        try:
            return bool(self.ps5ctl.confirm_closed()), out
        except SystemExit:
            return False, out + "\nconfirm_closed: the ELF loader did not answer"

    def cycle(self, elf):
        rc, out = self._ps5ctl(["cycle", elf, "--timeout", "300"], 900)
        return rc == 0, out

    def run_child(self, argv, logname, timeout, grace=180.0):
        """a wall-clock watchdog: at the limit Ctrl-Break (the child's finally: restores), then kill"""
        self.say("  $ " + " ".join(str(a) for a in argv))
        flags = getattr(subprocess, "CREATE_NEW_PROCESS_GROUP", 0)
        fh = open(self.archive / logname, "w", encoding="utf-8")
        p = subprocess.Popen([str(a) for a in argv], stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                             creationflags=flags)

        def pump():
            for raw in iter(p.stdout.readline, b""):
                line = raw.decode("utf-8", "replace")
                fh.write(line)
                fh.flush()
                self.say("    | " + line.rstrip()[:200])
        th = threading.Thread(target=pump, daemon=True)
        th.start()
        t0, how = time.time(), "exited"
        try:
            while p.poll() is None and time.time() - t0 < timeout:
                time.sleep(1.0)
        except KeyboardInterrupt:
            how = "interrupted"
        if p.poll() is None:
            how = "watchdog" if how == "exited" else how
            with contextlib.suppress(Exception):
                p.send_signal(signal.CTRL_BREAK_EVENT if hasattr(signal, "CTRL_BREAK_EVENT") else signal.SIGINT)
            try:
                p.wait(timeout=grace)
            except subprocess.TimeoutExpired:
                p.kill()
                p.wait(timeout=30)
                how = "killed" if how == "watchdog" else how
        th.join(timeout=10)
        fh.close()
        if how == "interrupted":
            raise KeyboardInterrupt
        return p.returncode if how == "exited" else (-9 if how == "killed" else 124)

    # ---- klog: a background thread for the whole run, reconnecting; gaps are marked
    def klog_start(self):
        self.klog_file = open(self.archive / "klog.txt", "a", encoding="utf-8", errors="replace")
        threading.Thread(target=self._klog_loop, daemon=True).start()

    def _klog_loop(self):
        while not self.klog_stop.is_set():
            try:
                s = socket.create_connection((self.host, 3232), timeout=5)
                s.settimeout(1.0)
                self._add(f"#klog connected {time.strftime('%H:%M:%S')}")
                buf = b""
                while not self.klog_stop.is_set():
                    try:
                        c = s.recv(65536)
                    except socket.timeout:
                        continue
                    if not c:
                        break
                    buf += c
                    *lines, buf = buf.split(b"\n")
                    for line in lines:
                        self._add(line.decode("utf-8", "replace").rstrip("\r"))
                s.close()
                self._add(f"#klog down (closed) {time.strftime('%H:%M:%S')}")
            except OSError as e:
                self._add(f"#klog down ({e}) {time.strftime('%H:%M:%S')}")
            self.klog_stop.wait(3.0)

    def _add(self, line):
        with self.klog_lock:
            self.klog.append(line)
            if RE_VIDEO.search(line):
                self.video_events.append((self.clock(), line))
            if self.klog_file:
                self.klog_file.write(f"{time.strftime('%H:%M:%S')} {line}\n")
                self.klog_file.flush()

    def klog_lines(self):
        with self.klog_lock:
            return list(self.klog)

    def klog_end(self):
        self.klog_stop.set()
        if self.klog_file:
            with contextlib.suppress(Exception):
                self.klog_file.close()


# ====================================================================== the harness
class Harness:
    def __init__(self, ctl, archive, elf, elf_sha, phases, opts, say=print):
        self.ctl, self.archive, self.elf, self.elf_sha = ctl, Path(archive), Path(elf), elf_sha
        self.phases, self.o, self.say = set(phases), opts, say
        self.sleep, self.clock = ctl.sleep, ctl.clock
        self.ftp = CheckedFtp(ctl.transport, say=say, sleep=ctl.sleep)
        self.journal = Journal(self.ftp, self.archive / "journal.json", say)
        self.checks, self.kfree, self.before, self.pad, self.pid, self.inv = [], {}, None, None, None, None
        self.active_start, self.active_end, self.child_journals = None, None, []
        self.launch_attempted = False
        self.crash_snapshot = None
        self.fresh = set()
        self.excluded = set()
        self.t_start = self.clock()
        self.f4t = self.wt = None
        self.gen_now = None
        self.reset_index = 0
        self.reset_watch = None

    def video_preflight(self):
        lines = self.ctl.klog_lines()
        states = [m[1] for line in lines if (m := RE_REMOTE.search(line))]
        if states and states[-1] == "1":
            raise Abort("Remote Play active in klog, disconnect it before qualification")
        if not states or any(RE_VIDEO.search(line) for line in lines[-50:]):
            self.check(0, "VideoOut preflight", True, "Remote Play state unknown or recent display/pad activity",
                       level="WARN")

    def worker_tail(self, tag):
        folder = self.archive / "crash" / f"{self.reset_index:04d}-{tag}"
        folder.mkdir(parents=True, exist_ok=True)
        try:
            size = self.ftp.size(WORKER_LOG) or 0
            tail = self.ftp.read(WORKER_LOG, max(0, size - 65536))
            (folder / "ps5-worker.txt").write_bytes(tail)
        except (FtpError, OSError) as exc:
            self.say(f"WARN: {tag} tail {WORKER_LOG}: {exc}")

    def video_window(self, phase, label, first, last, check_start, output_change=False, aborted=False):
        # The reset is bounded by the command and first receipt of its worker line.
        # Wait out the positive half even when the new mode came up immediately.
        if not aborted:
            self.sleep(max(0, last + 10 - self.clock()))
        events = [line for stamp, line in list(getattr(self.ctl, "video_events", ()))
                  if first - 10 <= stamp <= last + 10]
        if not events:
            return False
        # An output switch could emit a display event of its own. Keep the
        # evidence, but require independent controller/session activity on
        # these routes before invalidating an otherwise successful check.
        external = next((e for e in events if re.search(r"Remote\s*Play Status|DEVICE_REMOVED", e, re.I)), None)
        ambiguous = output_change and not external
        for row in self.checks[check_start:]:
            if row["result"] == "FAIL":
                row["detail"] = "VideoOut event within 10 s of reset. " + row["detail"]
            elif not ambiguous and row["result"] == "PASS" and "no crash" not in row["check"]:
                row["result"] = "INVALID"
        if ambiguous:
            self.check(phase, label + " display event", True,
                       f"isolated event during output switch, source unknown: {events[0][:160]}", level="WARN")
            return False
        note = "route aborted" if aborted else "pausing 15 s"
        self.check(phase, label, False, f"{(external or events[0])[:160]} near reset, {note}", level="INVALID")
        if not aborted:
            self.sleep(15)
        return True

    @contextlib.contextmanager
    def reset_route(self, phase, label, output_change=False):
        self.reset_index += 1
        self.worker_tail("pre-reset")
        start, check_start = self.clock(), len(self.checks)
        samples = {key: len(values) for key, values in self.kfree.items()}
        self.reset_watch = []
        aborted = True
        try:
            yield
            aborted = False
        finally:
            observed = self.reset_watch
            self.reset_watch = None
            last = observed[-1] if observed else self.clock()
            self.worker_tail("post-reset")
            if self.video_window(phase, label, start, last, check_start, output_change, aborted):
                # Contaminated memory samples cannot support a leak verdict.
                for key, values in self.kfree.items():
                    del values[samples.get(key, 0):]

    # ---------------------------------------------------------------- bookkeeping
    def check(self, phase, name, ok, detail="", level=None):
        st = level or ("PASS" if ok else "FAIL")
        self.checks.append({"phase": phase, "check": name, "result": st, "detail": str(detail)[:500],
                            "t": round(self.clock() - self.t_start, 1)})
        self.say(f"  [{st}] P{phase} {name}" + (f" - {str(detail)[:240]}" if detail else ""))
        return ok

    def status(self):
        try:
            return kv(self.ftp.read(STATUS).decode("utf-8", "replace").strip())
        except FtpError:
            return {}

    def mark(self):
        self.f4t, self.wt = LogTail(self.ftp, F4_LOG), LogTail(self.ftp, WORKER_LOG)

    def poll(self):
        self.f4t.poll()
        new = self.wt.poll()
        if self.reset_watch is not None:
            for m in RE_RESET.finditer(new):
                self.reset_watch.append(self.clock())
                self.worker_tail(f"armed-{m[1]}")

    def crashes(self):
        if self.active_start is None:
            return []
        kl = self.ctl.klog_lines()
        return crash_lines(kl, self.pid, self.active_start, self.active_end)

    def evidence(self, label):
        folder = self.archive / "crash" / f"{len(self.checks):04d}-{label}"
        folder.mkdir(parents=True, exist_ok=True)
        current = {}
        for path in CRASH_FILES:
            if self.ftp.kind(path) is not None:
                data = self.ftp.read(path)
                (folder / Path(path).name).write_bytes(data)
                current[path] = hashlib.sha256(data).hexdigest()
                if self.crash_snapshot is not None and current[path] != self.crash_snapshot.get(path):
                    self.fresh.add(path)
        (folder / "snapshot.json").write_text(json.dumps(current), encoding="utf8")
        self.crash_snapshot = current

    def wait(self, what, cond, timeout, poll=1.0):
        t0 = self.clock()
        while True:
            v = cond()
            if v:
                return v, round(self.clock() - t0, 1)
            c = self.crashes()
            if c:
                raise Abort(f"{what}: the game crashed or exited (klog: {c[0][:200]})")
            if self.clock() - t0 >= timeout:
                return None, round(self.clock() - t0, 1)
            self.sleep(poll)

    def alive(self, n=3):
        seqs = []
        for _ in range(n):
            seqs.append(self.status().get("seq"))
            self.sleep(1.0)
        return None not in seqs and len(set(seqs)) == n and not self.crashes()

    def need_pad(self):
        if self.pad is None:
            self.pad = Pad(self.ftp, self.sleep, self.clock, self.say, self.journal)
        if not self.pad.on:
            raise Abort("no 'pad: test commands on' in this session: testpad was not there at the launch")
        return self.pad

    # ---------------------------------------------------------------- modes
    def chain_seen(self, chain_re, rin):
        t = self.f4t.text
        m = re.search(r"chain (" + chain_re + r")\b[^:\n]*: READY", t)
        if m:
            return m.group(1)
        for x in re.finditer(r"15 s: chain (" + chain_re + r") \(ready[^)]*\) render (\S+) output \S+ \| applies (\d+)",
                             t):
            if x.group(2) == rin and int(x.group(3)) > 0:
                return x.group(1)
        return None

    def mode_live(self, key, last):
        """two fresh status reads in a row with the mode's ups / rin / rout and ul=0, and its chain in the log"""
        _, _, _, ups, rin, rout, chain = MODES[key]
        self.poll()
        s = self.status()
        fresh = s.get("seq") and s.get("seq") != last.get("seq")
        last["seq"] = s.get("seq")
        if not fresh or s.get("ups") != ups or s.get("ul", "0") != "0" or s.get("rin") != rin or s.get("rout") != rout:
            last["good"] = 0
            return None
        c = self.chain_seen(chain, rin)
        last["good"] = last.get("good", 0) + 1 if c else 0
        return c if last["good"] >= 2 else None

    def set_mode(self, key, why=""):
        ups, render, out4k = MODES[key][:3]
        want = {"upscaler-taa", "upscaler-" + ups, "render-" + render} | ({"output-4k"} if out4k else set())
        dirs, _ = self.ftp.switches()
        names = UPS + SIZE
        for n in [n for n in names if n in want and n not in dirs] + [n for n in names if n not in want and n in dirs]:
            self.journal.switch(n, n in want, why=why or key)  # additions first: never a moment with no upscaler
        self.journal.switch("upscale-keep", True, why="keep the picks across a relaunch")

    def to_mode(self, phase, key, label, route=None, resets=None, timeout=None, output_change=False):
        """route: a pad route (from a closed menu) instead of switches; resets: how many game resets it must cause"""
        with self.reset_route(phase, label, output_change):
            self.mark()
            if route:
                self.journal.begin_menu()
                try:
                    self.need_pad().route(route)
                    self.pad.expect_closed()
                except PadError as e:
                    c = self.crashes()
                    if c:  # a dead game takes no pad command: the crash is the finding
                        raise Abort(f"{label}: the game crashed or exited (klog: {c[0][:200]})")
                    raise Abort(f"{label}: pad route {route!r}: {e}")
                finally:
                    self.journal.record_menu()
            else:
                self.set_mode(key)
            last = {}
            chain, secs = self.wait(label, lambda: self.mode_live(key, last), timeout or self.o["mode_timeout"])
            ok = self.check(phase, f"{label}: {LABEL[key]} live", chain is not None,
                            f"chain {chain} in {secs} s" if chain else f"not live after {secs} s; status {self.status()}")
            if resets is not None:
                self.reset_check(phase, label, key, resets)
            alive = self.alive()
            self.check(phase, f"{label}: no crash", alive, f"pid {self.pid} running, status advancing" if alive else
                       f"crash lines {self.crashes()[:2]} / status {self.status()}")
            if not alive:
                raise Abort(f"{label}: the game is not running")
            if not ok:
                raise Abort(f"{label}: not live - the next steps would start from an unknown mode")
            return ok

    def reset_check(self, phase, label, key, expect):
        self.poll()
        w = self.wt.text
        ev = sorted([(m.start(), "pool", m) for m in RE_POOL.finditer(w)] +
                    [(m.start(), "reset", m) for m in RE_RESET.finditer(w)], key=lambda x: x[0])
        resets = [e for e in ev if e[1] == "reset"]
        self.check(phase, f"{label}: {expect} game reset(s)", len(resets) == expect,
                   f"{len(resets)} reset(s): " + ", ".join("#" + e[2].group(1) for e in resets))
        bad, own = [], None
        for _, kind, m in ev:
            if kind == "pool":
                own = m
            else:
                if own is None:
                    bad.append(f"reset #{m.group(1)} without its own pool release before it")
                own = None
        pools = [e[2] for e in ev if e[1] == "pool"]
        self.check(phase, f"{label}: each reset after its own pool release", not bad and bool(resets),
                   "; ".join(bad) if bad else ", ".join(f"release, {p.group(3)} MiB free" for p in pools))
        if pools:
            self.kfree.setdefault((phase, key), []).append(float(pools[-1].group(3)))

    def leak_check(self, phase, label):
        rows, bad = [], False
        for (ph, key), vals in self.kfree.items():
            if ph != phase or len(vals) < 2:
                continue
            drop = vals[0] - min(vals[1:])
            rows.append(f"{key}: first {vals[0]:.1f}, lowest later {min(vals[1:]):.1f} (drop {drop:.1f})")
            bad = bad or drop > self.o["leak_mib"]
        if not rows:
            return self.check(phase, f"{label}: no leak", True, "too few releases at one size", level="SKIP")
        return self.check(phase, f"{label}: no leak (free memory at the same size)", not bad,
                          "; ".join(rows) + f" (limit {self.o['leak_mib']} MiB)")

    def render_change(self, phase, to, label):
        """720 <-> 1080 within the same upscaler, through the menu's Render row (or switches with --via switch)"""
        r = None
        if self.o["via"] == "pad":
            r = ROUTE_UPSCALING + "," + (ROUTE_RENDER_720_TO_1080 if to.endswith("1080") else ROUTE_RENDER_1080_TO_720)
        return self.to_mode(phase, to, label, route=r, resets=1)

    # ---------------------------------------------------------------- frame generation
    def set_gen(self, key):
        flags = GENS[key][0]
        dirs, _ = self.ftp.switches()
        for n in [n for n in GEN_SWITCHES if n in flags and n not in dirs] + \
                 [n for n in GEN_SWITCHES if n not in flags and n in dirs]:
            self.journal.switch(n, n in flags, why="generator " + key)

    def resync(self, phase, why):
        """the menu's rows re-read from the switches (closed -> open -> closed), or its next write undoes ours"""
        try:
            self.need_pad().resync()
            return self.check(phase, f"menu re-read after {why} (closed -> open -> closed)", True)
        except (Abort, PadError) as e:
            return self.check(phase, f"menu re-read after {why}", False, str(e))

    def fg_on(self, phase, gen="lsfg31"):
        self.mark()
        self.set_gen(gen)
        self.journal.switch("f4-fg", True, why="FG ON")

        def up():
            self.poll()
            s = self.status()
            return bool(RE_FG_READY.search(self.f4t.text) and s.get("fg") == "1" and s.get("eng") == GENS[gen][2])
        v, secs = self.wait("FG ON", up, self.o["fg_timeout"])
        if v:
            self.resync(phase, "FG ON")
        self.gen_now = GENS[gen][1] if v else None
        return self.check(phase, f"FG ON live ({GENS[gen][3]})", bool(v), f"{secs} s" if v else
                          f"after {secs} s: status {self.status()}; refused lines "
                          f"{RE_FG_REFUSED.findall(self.f4t.text)[:2]}")

    def fg_off(self, phase):
        self.mark()
        self.journal.switch("f4-fg", False, why="FG OFF")

        def down():
            self.poll()
            m = RE_TEARDOWN.search(self.f4t.text)
            return m if m and self.status().get("fg") == "0" else None
        m, secs = self.wait("FG OFF", down, self.o["fg_timeout"])
        self.check(phase, "FG OFF live: teardown complete", m is not None,
                   f"{m.group(0)[:200]} ({secs} s)" if m else f"no teardown line in {secs} s; status {self.status()}")
        if m:
            self.check(phase, "FG OFF: nothing left in the pool (left=0)", m.group(1) == "0", f"left={m.group(1)}")
        self.resync(phase, "FG OFF")  # a cached Frame gen ON row would turn FG back on at the next menu write
        self.gen_now = None
        return m is not None

    def gen_switch(self, phase, key, inv, dirs):
        gid, eng, label = GENS[key][1], GENS[key][2], GENS[key][3]
        if key == "lsfg40" and not inv.get("lsfg4"):
            return self.check(phase, f"Generator -> {label}", True, "no /data/ps5-lsfg/lsfg4.pack", level="SKIP")
        if key == "motion" and "lock60-fg" not in dirs:
            return self.check(phase, f"Generator -> {label}", True, "MOTION needs Mode LOCK 60 FG (the row reads FSR3 "
                              "otherwise) - not changed by this harness", level="SKIP")
        frm = self.gen_now
        self.mark()
        self.set_gen(key)
        self.need_pad().resync()  # F4i reads the menu's row (g_ival / the pending snapshot), not the folders

        def done():
            self.poll()
            t = self.f4t.text
            rej = RE_GEN_REJECT.search(t)
            if rej:
                return ("rejected", rej.group(0))
            sw = list(RE_SWITCH.finditer(t))
            if not sw:
                return None
            if (int(sw[0].group(1)), int(sw[0].group(2))) != (frm, gid):
                return ("wrong", sw[0].group(0))
            if not RE_FG_READY.search(t[sw[0].end():]):
                return None
            s = self.status()
            return ("ok", sw[0].group(0)) if s.get("fg") == "1" and s.get("eng") == eng else None
        v, secs = self.wait(label, done, self.o["gen_timeout"])
        ok = bool(v) and v[0] == "ok" and self.alive()
        extra = ""
        if ok and key == "lsfg40":
            m = re.search(r"F4t: LSFG beside FSR4: lsfg4\.pack[^\n]*", self.f4t.text)
            extra = f"; {m.group(0)[:120]}" if m else "; (no lsfg4.pack recording line emitted)"
        self.check(phase, f"Generator {frm} -> {gid} ({label}) live", ok,
                   (f"{v[1]} in {secs} s, eng={eng}{extra}" if ok else
                    f"{v[0]}: {v[1]}" if v else f"no 'F4i: switching generator {frm} -> {gid}' + READY in {secs} s; "
                    f"status {self.status()}"))
        if ok:
            self.gen_now = gid
        return ok

    # ---------------------------------------------------------------- R1
    def r1_trips(self, phase, key, n):
        label = LABEL[key]
        output_4k = MODES[key][2]
        self.to_mode(phase, key, f"R1 base {label}", timeout=self.o["mode_timeout"] + 60,
                     output_change=(self.status().get("rout") == "3840x2160") != output_4k)
        pad = self.need_pad()
        self.mark()
        pad.route(ROUTE_UPSCALING)
        try:
            for i in range(n):
                tag = f"R1 #{i + 1} {label}"
                self.mark()
                with self.reset_route(phase, tag + " native", output_change=output_4k):
                    pad.press("r1")
                    last = {}

                    def native():
                        self.poll()
                        s = self.status()
                        fresh = s.get("seq") != last.get("seq")
                        last["seq"] = s.get("seq")
                        return bool(fresh and RE_R1_ON.search(self.wt.text) and s.get("ups") == "off"
                                    and s.get("ul") == "0")
                    v, secs = self.wait(tag, native, self.o["mode_timeout"])
                    if not v:
                        self.check(phase, f"{tag}: -> ROCKSTAR NATIVE", False,
                                   f"no \"R1's comparison\" + ups=off in {secs} s - the route (page 4 = Upscaling) or "
                                   f"the press missed; status {self.status()}")
                        raise Abort(f"{tag}: missed - no further R1 toggles")
                    self.check(phase, f"{tag}: -> ROCKSTAR NATIVE", True, f"{secs} s")
                self.mark()
                with self.reset_route(phase, tag + " back", output_change=output_4k):
                    pad.press("r1")  # the second R1: back to the pick - this logs NOTHING (no "comparison over")
                    back_last = {}

                    def back():
                        if RE_R1_EXIT.search(self.wt.text):
                            return "exit"
                        return self.mode_live(key, back_last)
                    v, secs = self.wait(tag, back, self.o["mode_timeout"])
                    if v == "exit":
                        self.check(phase, f"{tag}: ROCKSTAR NATIVE -> {label}", False,
                                   f"an unexpected exit: {RE_R1_EXIT.search(self.wt.text).group(0)}")
                        raise Abort(f"{tag}: the comparison ended by itself")
                    self.check(phase, f"{tag}: ROCKSTAR NATIVE -> {label}", bool(v),
                               f"second R1 acknowledged, {secs} s, chain {v}" if v else f"status {self.status()}")
                    if not v:
                        raise Abort(f"{tag}: did not come back - no further toggles")
                alive = self.alive()
                self.check(phase, f"{tag}: no crash", alive, "" if alive else f"{self.crashes()[:2]}")
                if not alive:
                    raise Abort(f"{tag}: the game is not running")
        finally:
            try:
                pad.route(ROUTE_LEAVE_UPSCALING)
                pad.expect_closed()
            except (PadError, FtpError) as exc:
                self.check(phase, "leave Upscaling", False, str(exc))

    # ---------------------------------------------------------------- phases
    def preflight(self, p, cleanup=False):
        got = hashlib.sha256(self.elf.read_bytes()).hexdigest() if self.elf.is_file() else None
        pinned = got is not None and got == (self.elf_sha or "").lower()
        self.check(p, "ELF pinned (sha256)", pinned, f"{self.elf}: {got} (want {self.elf_sha})")
        if not pinned:
            raise Abort("the ELF is not the pinned v1.4.5 build")
        dirs, files = self.ftp.switches()
        if (dirs | files) & SHORTCUTS:
            raise Abort("non-default menu shortcut: restore L1+R1+Touch first")
        if files.intersection(CLEANUP + ["nofxown"]):
            raise Abort("unexpected file in place of diagnostic directory")
        if "nofxown" in dirs and not (cleanup and self.o.get("clean_nofxown")):
            raise Abort("nofxown disables effect memory protection. Confirm leftover with --clean-leftover-nofxown")
        stale = [n for n in TRIGGERS if n in dirs or n in files]
        if self.ftp.kind(PAD_FILE) is not None:
            stale.append("pad file")
        if stale and not (cleanup and self.o["discard_stale"]):  # before anything else: nothing closed, nothing written
            self.check(p, "no unread triggers", False, f"there: {', '.join(stale)} - someone's unread request; "
                       "not removed (--discard-stale-triggers removes them while the game is closed)")
            raise Abort("unread triggers")
        if not cleanup:
            return
        self.evidence("before-preflight-close")
        if self.active_start is not None:
            self.active_end = len(self.ctl.klog_lines())
        closed_ok, out = self.ctl.close_game()
        self.check(p, "game closed (confirmed)", closed_ok, (out.strip().splitlines() or [""])[-1][:200])
        if not closed_ok:
            raise Abort("the game did not close")
        if stale:
            for n in stale:
                path = PAD_FILE if n == "pad file" else SW + n
                self.journal.change(path, None, purpose="cleanup", why="stale trigger, game closed")
            self.check(p, "stale triggers discarded (game closed)", True, ", ".join(stale))
        for n in CLEANUP + ["nofxown"]:
            if self.launch_attempted and n == "testpad":
                continue
            if n in dirs:
                if self.ftp.kind(SW + n) != "dir":
                    raise Abort(f"{n} changed during preflight")
                self.say(f"Removing leftover diagnostic directory {n} with game closed")
                self.journal.switch(n, False, purpose="cleanup", why="left over from an earlier run")

    def phase0(self):
        p = 0
        self.preflight(p, cleanup=True)
        inv = self.inv = pack_inventory(self.ftp)
        for k in ("k720", "k1080", "lsfg"):
            self.check(p, f"pack {k}", bool(inv.get(k)), inv.get(k) or "missing")
        for k in ("lsfg4", "ls1", "e720", "fsr4_lite", "fsr4_full", "k720_2160"):
            self.check(p, f"pack {k}", True, inv.get(k) or "missing: its steps are skipped",
                       level=None if inv.get(k) else "SKIP")
        if not (inv.get("k720") and inv.get("k1080") and inv.get("lsfg")):
            raise Abort("phase 1 needs both K pairs and lsfg.pack")

    def boot(self, phase, extra_on=(), fg=True):
        for n in ("testpad", "trainer") + tuple(extra_on):
            self.journal.switch(n, True, why="boot")
        self.journal.switch("f4-fg", fg, why="boot")
        # the last session's worker log: kept, then removed, so this session's lines are read from offset 0
        if self.ftp.size(WORKER_LOG) is not None:
            (self.archive / f"ps5-worker-before-boot-{len(self.checks)}.txt").write_bytes(self.ftp.read(WORKER_LOG))
            self.ftp.unlink(WORKER_LOG)
        self.evidence("before-cycle")
        self.preflight(phase)
        self.active_end = self.pid = None
        self.active_start = len(self.ctl.klog_lines())
        self.launch_attempted = True
        ok, out = self.ctl.cycle(str(self.elf))
        self.check(phase, "boot (cycle: hooked, module start)", ok, (out.strip().splitlines() or [""])[-1][:200])
        if not ok:
            raise Abort("boot failed")
        m = RE_HOOKED.findall(out) or RE_HOOKED.findall(self.ftp.read(LOADER_LOG).decode("utf-8", "replace"))
        self.pid = int(m[-1]) if m else None
        self.check(phase, "game pid", self.pid is not None, f"pid {self.pid} (launch hooked)")
        self.pad = Pad(self.ftp, self.sleep, self.clock, self.say, self.journal)
        v, secs = self.wait("testpad", lambda: self.pad.refresh() is not None and self.pad.on, 60)
        self.check(phase, "testpad on", bool(v), f"{secs} s" if v else "no 'pad: test commands on' in 60 s")
        self.f4t, self.wt = LogTail(self.ftp, F4_LOG, False), LogTail(self.ftp, WORKER_LOG, False)

    def phase1(self):
        p = 1
        self.preflight(p)
        self.set_mode("direct_k_720", why="boot")
        self.set_gen("lsfg31")
        self.boot(p)
        last = {}
        v, secs = self.wait("boot mode", lambda: self.mode_live("direct_k_720", last) and
                            self.status().get("fg") == "1" and self.status().get("eng") == "lsfg",
                            self.o["boot_timeout"])
        self.check(p, "boot: Direct K 720p + LSFG 3.1 live", bool(v), f"{secs} s" if v else f"status {self.status()}")
        if not v:
            raise Abort("the boot mode never became live")
        self.gen_now = 2
        if not self.fg_off(p):
            raise Abort("FG OFF teardown did not complete")
        # M1: K HYBRID 4K at FG OFF - the 4K gate (direct or staged), then a real 4K output and its chain
        self.mark()
        with self.reset_route(p, "M1 4K gate", output_change=True):
            self.set_mode("hybrid_4k_720")
            gate, secs = self.wait("4K gate", lambda: self.poll() or RE_GATE.search(self.f4t.text), self.o["gate_timeout"])
            last = {}
            chain, secs2 = (self.wait("hybrid live", lambda: self.mode_live("hybrid_4k_720", last), self.o["mode_timeout"])
                            if gate else (None, 0))
            f4q = re.findall(r"F4q:[^\n]*", self.f4t.text)
            self.check(p, "M1: the 4K gate opens and Output 4K arrives", bool(gate and chain),
                       f"{gate.group(0)[:160]} ({secs} s); rout=3840x2160, chain {chain} ({secs2} s)" if gate and chain else
                       f"gate line: {bool(gate)}, live: {bool(chain)}; F4q lines {f4q[-3:]}; status {self.status()}")
            if not (gate and chain):
                raise Abort("M1: no 4K")
        self.to_mode(p, "direct_k_720", "Hybrid -> Direct K 720p", output_change=True,
                     route=ROUTE_UPSCALING + "," + ROUTE_HYBRID_TO_DIRECT if self.o["via"] == "pad" else None)
        self.render_change(p, "direct_k_1080", "Render 720P -> 1080P (the pid 163 path)")
        for i in range(self.o["cycles"]):
            n = f"{i + 1}/{self.o['cycles']}"
            self.render_change(p, "direct_k_720", f"FG OFF cycle {n} 1080P -> 720P")
            self.render_change(p, "direct_k_1080", f"FG OFF cycle {n} 720P -> 1080P")
        self.leak_check(p, f"{self.o['cycles']}x 720P <-> 1080P FG OFF")
        self.zero_crash(p)

    def zero_crash(self, p):
        self.evidence(f"phase-{p}")
        kl = self.ctl.klog_lines()
        start = self.active_start or 0
        window = kl[start:self.active_end]
        c = crash_lines(window, self.pid) + sorted(self.fresh)
        if c:
            return self.check(p, f"zero crashes in phase {p}", False, str(c[:4]))
        last = next((l for l in reversed(kl[:start]) if l.startswith("#klog ")), "")
        uncertain = [l for l in window if l.startswith("#klog ") or RE_CRS.search(l)
                     or RE_NORMAL_CLOSE.search(l) or ("Sending signal" in l and not
                         re.search(r"Sending signal\(pid: \d+", l))]
        if not self.pid or not last.startswith("#klog connected") or uncertain:
            return self.check(p, f"zero crashes in phase {p}", False,
                              f"uncertain: pid={self.pid}, initial={last}, events={uncertain[:3]}", level="WARN")
        return self.check(p, f"zero crashes in phase {p}", True, f"pid {self.pid}, klog covered")

    def need_game(self, phase):
        if self.active_start is None:
            self.active_start = len(self.ctl.klog_lines())
            with contextlib.suppress(FtpError):
                hooked = RE_HOOKED.findall(self.ftp.read(LOADER_LOG).decode("utf-8", "replace"))
                self.pid = int(hooked[-1]) if hooked else None
        if not self.alive():
            self.check(phase, "the game is running with the module", False, f"status {self.status() or '(none)'}")
            raise Abort("the game is not running")
        if self.f4t is None:
            self.mark()

    def phase2(self):
        p = 2
        self.need_game(p)
        if self.status().get("fg") != "0":
            self.fg_off(p)
        self.to_mode(p, "direct_k_720", "start at Direct K 720p")
        if not self.fg_on(p, "lsfg31"):
            raise Abort("FG did not come up live")
        for i in range(self.o["cycles"]):
            n = f"{i + 1}/{self.o['cycles']}"
            self.render_change(p, "direct_k_1080", f"FG ON cycle {n} 720P -> 1080P")
            self.render_change(p, "direct_k_720", f"FG ON cycle {n} 1080P -> 720P")
        self.leak_check(p, f"{self.o['cycles']}x 720P <-> 1080P FG ON")
        st = self.status()
        self.check(p, "FG still on after the render cycles", st.get("fg") == "1" and st.get("eng") == "lsfg",
                   f"fg={st.get('fg')} eng={st.get('eng')}")
        for key in ("hybrid_4k_1080", "direct_k_1080"):
            try:
                self.r1_trips(p, key, self.o["r1_trips"])
            except Abort as e:
                self.check(p, f"R1 round trips {LABEL[key]}", False, str(e))
        inv = self.inv or pack_inventory(self.ftp)
        dirs, _ = self.ftp.switches()
        for g in ("lsfg40", "motion", "fsr3", "lsfg31"):
            self.gen_switch(p, g, inv, dirs)
        self.fg_off(p)
        self.zero_crash(p)

    def child_capture(self, p, sub, extra):
        out = self.archive / sub
        argv = [sys.executable, str(CAPTURE), "--out", str(out), "--host", self.o["host"]] + extra
        if self.o.get("modes") and "--native-4k-launch" not in extra:
            argv += ["--modes", self.o["modes"]]
        self.child_journals.append(out / "journal.json")
        rc = self.ctl.run_child(argv, sub + ".log", self.o["capture_timeout"])
        # whatever the child could not undo (killed, link lost): finished here from its journal
        j = Journal.load(self.ftp, out / "journal.json", self.say)
        pend = j.pending()
        if pend:
            rep = j.restore()
            self.check(p, f"{sub}: the child's unfinished restore completed here", not rep["failed"],
                       f"{len(pend)} pending: {rep}")
            if rep["failed"] or j.pending():
                raise Abort("child rollback incomplete")
        self.excluded.update(j.exclusions())
        if j.exclusions():
            raise Abort(f"child preserved concurrent changes {sorted(j.exclusions())}")
        run = {}
        with contextlib.suppress(OSError, ValueError):
            run = json.loads((out / "run.json").read_text(encoding="utf-8"))
        return rc, run, out

    def phase3(self):
        p = 3
        self.need_game(p)
        if self.status().get("fg") != "0" or self.ftp.kind(SW + "f4-fg") is not None:
            self.fg_off(p)
        rc, run, out = self.child_capture(p, "capture", ["--burrito", "--freeze-time", "--clean-shot", "--test-f4k"])
        shots = run.get("shots", [])
        valid = [s for s in shots if s.get("ok") and s.get("valid")]
        self.check(p, "capture_all_upscalers.py finished", rc == 0,
                   f"rc {rc}; errors {run.get('errors', ['no run.json'])[:3]}")
        bur = run.get("burrito", {})
        self.check(p, "BURRITO spawned and settled (timed height)", bool(bur.get("ok") and bur.get("settled")),
                   bur.get("line"))
        fr = run.get("freeze", {})
        self.check(p, "freeze applied (byte -> 1)", bool(fr.get("ok")), fr.get("line"))
        f4k = run.get("test_f4k", {})
        self.check(p, "F4k at FG OFF: set=upscalers done=1 failed=0, FG stayed off", bool(f4k.get("ok")),
                   {k: f4k.get(k) for k in ("images", "real", "problems", "menu_side_effects")})
        self.check(p, f"{len(valid)}/{len(shots)} shots valid", bool(shots) and len(valid) == len(shots),
                   ", ".join(f"{s['key']}: {s.get('error', '')[:60]}" for s in shots if s not in valid)[:400])
        skipped = run.get("skipped", [])
        self.check(p, "skipped modes", True, ", ".join(f"{s['key']} ({s['why']})" for s in skipped) or "none",
                   level="SKIP" if skipped else None)
        self.check(p, "the capture's own restore", bool(run.get("restored", {}).get("ok")),
                   run.get("restored", {}).get("unexplained_delta"))
        if not valid:
            return self.check(p, "analyze_upscalers.py", False, "no valid shot to score", level="SKIP")
        argv = [sys.executable, str(ANALYZE), str(out), "--out", str(out / "analysis")]
        for r in self.o.get("roi") or []:
            argv += ["--roi", r]
        rc = self.ctl.run_child(argv, "analyze.log", 1800)
        self.check(p, "analyze_upscalers.py (valid shots only)", rc == 0, f"rc {rc}; {out / 'analysis'}")

    def phase5(self):
        """Native K 4K: hxk-native-4k and its pack are read at the launch only - a launch of its own"""
        p = 5
        inv = self.inv or pack_inventory(self.ftp)
        if not inv.get("k720_2160"):
            return self.check(p, "Native K 4K launch", True, "no 720 -> 2160 K pack", level="SKIP")
        if self.active_start is not None:
            self.zero_crash(p)
            self.preflight(p, cleanup=True)
        else:
            self.preflight(p)
        self.set_mode("native_k_4k", why="Native K 4K launch")
        self.boot(p, extra_on=("hxk-native-4k",), fg=False)
        last = {}
        v, secs = self.wait("native", lambda: self.mode_live("native_k_4k", last), self.o["boot_timeout"])
        self.check(p, "Native K 720p -> 4K live (HXK_720_2160)", bool(v), f"{secs} s" if v else str(self.status()))
        if not v:
            raise Abort("Native K 4K never became live")
        rc, run, out = self.child_capture(p, "capture-native4k", ["--native-4k-launch", "--clean-shot"])
        k11 = next((s for s in run.get("shots", []) if s["key"].startswith("11")), {})
        self.check(p, "mode 11 shot valid", bool(k11.get("ok") and k11.get("valid")),
                   k11.get("error") or k11.get("chain") or "no mode 11 shot")
        self.zero_crash(p)

    # ---------------------------------------------------------------- the end (always)
    def finish(self, interrupted):
        try:
            with contextlib.ExitStack() as stack:
                stack.callback(self.ftp.close)
                if hasattr(self.ctl, "klog_end"):
                    stack.callback(self.ctl.klog_end)
                self.cleanup()
        except Exception as exc:
            self.check(4, "cleanup incomplete", False, repr(exc))
            if not isinstance(exc, (OSError, FtpError)):
                raise
        finally:
            self.write_summary(interrupted)

    def cleanup(self):
        self.say("\n=== Phase 4 (cleanup, always)")

        def retry(label, action):
            for attempt in range(3):
                try:
                    if attempt:
                        self.ftp.reconnect()
                    return action()
                except Exception as exc:
                    self.check(4, f"{label} attempt {attempt+1}", False, repr(exc),
                               level="WARN" if attempt < 2 else "FAIL")
                    self.sleep(2)
            return None

        def close():
            ok, out = self.ctl.close_game()
            if not ok:
                raise Abort(out[-200:])
            self.check(4, "game closed (planned)", True)
            return True

        def recover(j):
            result = j.restore(self.excluded)
            self.excluded.update(j.exclusions())
            if result["failed"] or j.pending():
                raise Abort(str(result["failed"] or "pending journal entries"))
            return result

        safe = True
        if self.active_start is not None:
            retry("archive before close or abort", lambda: self.zero_crash(4))
            if self.launch_attempted or 4 in self.phases:
                self.active_end = len(self.ctl.klog_lines())
                safe = retry("close", close)
                retry("post-close evidence", lambda: self.evidence("after-close"))
                if self.fresh:
                    self.check(4, "fresh crash files", False, sorted(self.fresh))
        elif self.crash_snapshot is not None:
            retry("abort evidence", lambda: self.evidence("abort-or-preflight-end"))
            if self.fresh:
                self.check(4, "fresh crash files", False, sorted(self.fresh))
        if safe:
            for path in reversed(self.child_journals):
                if retry("child restore", lambda: recover(Journal.load(self.ftp, path, self.say))) is None:
                    safe = False
                    break
        rep = retry("restore", lambda: recover(self.journal)) if safe else None
        if rep is None:
            rep = dict(failed=["rollback incomplete, inspect journals"], restored=[], consumed=[],
                       kept_concurrent=[], cleanup=[])
        if self.launch_attempted or any(e["path"] == SW + "testpad" for e in self.journal.entries):
            self.check(4, "testpad removed", retry("testpad verification",
                       lambda: self.ftp.kind(SW + "testpad") is None) is True)
        self.check(4, "journal undone", not rep["failed"],
                   f"{len(rep['restored'])} put back, {len(rep['consumed'])} triggers taken by the module, "
                   f"{len(rep['kept_concurrent'])} changed by someone else (left): {rep['kept_concurrent'][:3]}; "
                   f"failed {rep['failed'][:3]}")
        self.check(4, "intentional cleanup (not undone)", True, "; ".join(rep["cleanup"]) or "none",
                   level="WARN" if rep["cleanup"] else None)
        if self.before is not None:
            delta = []
            concurrent = self.excluded
            cleaned = {c.split(":", 1)[0] for c in rep["cleanup"]}
            try:
                now = self.full_snapshot()
                for path in sorted(set(now) | set(self.before)):
                    if now.get(path) != self.before.get(path):
                        delta.append(f"{path}: was {state_repr(state_unjson(self.before.get(path)))}, now "
                                     f"{state_repr(state_unjson(now.get(path)))}")
            except (OSError, FtpError) as e:
                delta.append(f"(final snapshot /data not verified: {e!r})")
            unexplained = [d for d in delta if d.split(":", 1)[0] not in concurrent | cleaned]
            self.check(4, "owner's switches as at the start", not unexplained,
                       f"delta: {delta or 'none'}; unexplained: "
                       f"{unexplained or 'none'}")
            if self.active_end is None and any(e["path"] == SW + "testpad" for e in self.journal.entries):
                self.check(4, "testpad", True, "the switch is removed, but this session's pad hook stays active "
                           "until the game restarts (padhook.inc latches it at the start)", level="WARN")
        retry("archive logs", lambda: self.archive_logs())

    def full_snapshot(self):
        out = {}
        for n, (d, _) in self.ftp.entries("/data").items():
            if not n.startswith("ps5-fg-") or n in ("ps5-fg-status.txt", "ps5-fg-status.txt.tmp", "ps5-fg-compare", "ps5-fg-gfx-kbase.txt"):
                continue
            p = "/data/" + n
            out[p] = state_json(("dir",) if d else ("file", self.ftp.read(p)))
        return out

    def archive_logs(self):
        d = self.archive / "console-logs"
        d.mkdir(parents=True, exist_ok=True)
        n, missing = 0, []
        for p in ARCHIVE_LOGS:
            try:
                (d / p.rsplit("/", 1)[1]).write_bytes(self.ftp.read(p))
                n += 1
            except FtpError:
                missing.append(p)
        kl = self.ctl.klog_lines()
        if not (self.archive / "klog.txt").exists():
            (self.archive / "klog.txt").write_text("\n".join(kl) + "\n", encoding="utf-8")
        self.check(4, "logs archived", n > 0, f"{n} logs + klog ({len(kl)} lines) -> {self.archive}; missing: "
                   f"{missing or 'none'}")

    def run(self):
        interrupted = False
        try:
            if hasattr(self.ctl, "klog_start"):
                self.ctl.klog_start()
                self.sleep(1)  # let the initial klog backlog arrive before any switch writes
            self.video_preflight()
            try:
                self.before = self.full_snapshot()
            except FtpError as e:
                self.check(0, "the owner's switches listed", False, f"{e} - nothing written")
                raise Abort("no checked listing of /data")
            (self.archive / "switches-before.json").write_text(json.dumps(self.before, indent=1), encoding="utf-8")
            self.say(f"owner's /data/ps5-fg-* at the start: {len(self.before)} entries")
            if 0 not in self.phases and (1 in self.phases or (5 in self.phases and not self.phases & {2, 3})):
                self.preflight(0, cleanup=True)
            elif 0 not in self.phases and self.phases & {2, 3}:
                if 5 in self.phases:
                    self.preflight(0)
                dirs, files = self.ftp.switches()
                if (dirs | files) & (SHORTCUTS | {"nofxown"}):
                    raise Abort("attach refused: non-default shortcut or nofxown")
                self.evidence("attach")
            for ph in (0, 1, 2, 3, 5):
                if ph not in self.phases:
                    continue
                self.say(f"\n=== Phase {ph}")
                try:
                    getattr(self, f"phase{ph}")()
                except (Abort, PadError, FtpError) as e:
                    self.check(ph, "phase aborted", False, f"{type(e).__name__}: {e}")
                    if isinstance(e, FtpError) or ph in (0, 1, 3):  # the console's state is not known: stop writing
                        for later in (1, 2, 3, 5):
                            if later in self.phases and later > ph:
                                self.check(later, "skipped", False, f"phase {ph} aborted", level="SKIP")
                        break
        except (Abort, FtpError, OSError, ValueError) as exc:
            self.check(0, "run aborted", False, str(exc))
        except KeyboardInterrupt:
            interrupted = True
            self.check(4, "run interrupted (Ctrl-C)", False, "the cleanup below still runs")
        finally:
            with no_sigint():
                self.finish(interrupted)
        return self.checks

    def write_summary(self, interrupted=False):
        res = {"started": self.o.get("started"), "elf": str(self.elf), "elf_sha256": self.elf_sha,
               "phases": sorted(self.phases), "pid": self.pid, "interrupted": interrupted, "checks": self.checks,
               "kernel_free_after_release": {f"P{k[0]} {k[1]}": v for k, v in self.kfree.items()},
               "crash_lines": self.crashes()[:20]}
        (self.archive / "results.json").write_text(json.dumps(res, indent=1), encoding="utf-8")
        table = summary_table(self.checks)
        (self.archive / "summary.md").write_text("# HelixFX v1.4.5 Base PS5 qualification\n\n" + table + "\n",
                                                 encoding="utf-8")
        self.say("\n" + table)
        fails = [c for c in self.checks if c["result"] == "FAIL"]
        invalid = any(c["result"] == "INVALID" for c in self.checks)
        verdict = "FAIL" if fails else "INVALID" if invalid else "PASS"
        self.say(f"\nOVERALL: {verdict} ({len(fails)} failed) - archive {self.archive}")


def summary_table(checks):
    rows = ["| phase | result | check | detail |", "|---|---|---|---|"]
    for c in checks:
        rows.append(f"| {c['phase']} | {c['result']} | {c['check']} | {c['detail'].replace('|', '/')[:140]} |")
    by = {}
    for c in checks:
        by.setdefault(c["phase"], {}).setdefault(c["result"], 0)
        by[c["phase"]][c["result"]] += 1
    rows += ["", "| phase | PASS | FAIL | WARN | SKIP | verdict |", "|---|---|---|---|---|---|"]
    for ph in sorted(by):
        r = by[ph]
        rows.append(f"| {ph} | {r.get('PASS', 0)} | {r.get('FAIL', 0)} | {r.get('WARN', 0)} | {r.get('SKIP', 0)} | "
                    f"{'FAIL' if r.get('FAIL') else 'INVALID' if r.get('INVALID') else 'PASS'} |")
    return "\n".join(rows)


@contextlib.contextmanager
def no_sigint():
    if threading.current_thread() is not threading.main_thread():
        yield
        return
    old = signal.signal(signal.SIGINT, lambda *a: print("(Ctrl-C held off: the cleanup is running)"))
    try:
        yield
    finally:
        signal.signal(signal.SIGINT, old)


def default_opts(**kw):
    o = {"host": DEFAULT_HOST, "cycles": 5, "r1_trips": 3, "mode_timeout": 90.0, "gate_timeout": 120.0,
         "fg_timeout": 90.0, "gen_timeout": 90.0, "boot_timeout": 180.0, "leak_mib": 32.0, "capture_timeout": 7200.0,
         "via": "pad", "roi": [], "modes": None, "discard_stale": False,
         "started": time.strftime("%Y-%m-%d %H:%M:%S")}
    o.update(kw)
    return o


# ====================================================================== --self-test
class FakeCtl:
    """the stress harness's view of ps5_fake_console.FakeConsole; the capture child runs in-process on its own link"""

    def __init__(self, con, child_kill_after=None):
        self.con, self.child_kill_after, self.runs = con, child_kill_after, []
        self.transport = con.transport("parent")
        self.sleep, self.clock = con.sleep, con.clock

    def close_game(self):
        return self.con.close_game()

    def cycle(self, elf):
        return self.con.cycle(elf)

    def klog_lines(self):
        return self.con.klog_lines()

    def run_child(self, argv, logname, timeout):
        argv = [str(a) for a in argv]
        self.runs.append(argv)
        if Path(argv[1]).name != "capture_all_upscalers.py":
            return 0  # the analyzer has its own --self-test
        import capture_all_upscalers as cap
        out = Path(argv[argv.index("--out") + 1])
        native = "--native-4k-launch" in argv

        def child(tf, sleep, clock):
            r = cap.Runner(tf, out, settle=1.0, sleep=sleep, clock=clock, log=lambda *a: None,
                           burrito="--burrito" in argv, freeze="--freeze-time" in argv, clean="--clean-shot" in argv,
                           test_f4k="--test-f4k" in argv, native_launch=native)
            modes = cap.select_modes(argv[argv.index("--modes") + 1] if "--modes" in argv else "all", native)
            run = r.capture(modes)
            return 0 if not run["errors"] and run.get("restored", {}).get("ok") else 1
        self.con.dead_links.pop("child", None)
        try:
            return self.con.run_child(child, "child", self.child_kill_after or timeout)
        except Exception:  # the killed child's own cleanup met a dead link
            return -9


def self_test():
    from ps5_fake_console import FakeConsole
    base = HERE / "out" / "stress-selftest"
    shutil.rmtree(base, ignore_errors=True)
    report = []
    owner = ["upscaler-taa", "upscaler-helixsr-k", "render-1080", "upscale-keep", "patch-fps-unlock", "lsfg",
             "f4-x3", "testpad"]

    def quiet(*a):
        pass

    def go(name, con, phases=(0, 1, 2, 3, 4), kill=None, sha=None, **kw):
        d = base / name
        d.mkdir(parents=True)
        elf = d / "vicefx-external.elf"
        elf.write_bytes(b"\x7fELF test build")
        ctl = FakeCtl(con, kill)
        h = Harness(ctl, d, elf, sha or hashlib.sha256(elf.read_bytes()).hexdigest(), phases, default_opts(**kw),
                    say=quiet)
        checks = h.run()
        res = {}
        for c in checks:
            res.setdefault(c["check"], c["result"])
        fails = [f"{c['check']}: {c['detail'][:160]}" for c in checks if c["result"] == "FAIL"]
        return h, ctl, checks, res, fails

    def start_of(con):
        return {p: v for p, v in con.fs.items() if p.startswith(SW) and p.count("/") == 2 and p != STATUS
                and p != "/data/ps5-fg-compare"}

    def owner_back(con, start, allow=(SW + "testpad",)):
        now = start_of(con)
        diff = sorted(p for p in set(now) | set(start) if now.get(p) != start.get(p) and p not in allow)
        assert not diff, f"not as at the start: {diff}"

    # 1. all phases on a good v1.4.5 (another pid's crash in klog is ignored), the Native K 4K launch as well
    con = FakeConsole(owner_dirs=owner, other_pid_crash=True, native_pack=True)
    con.fs[DEVMEM] = ("file", b"devmem 1\n")
    start = start_of(con)
    h, ctl, checks, res, fails = go("ok", con, phases=(0, 1, 2, 3, 4, 5))
    assert not fails, fails
    assert res["M1: the 4K gate opens and Output 4K arrives"] == "PASS"
    assert sum(1 for c in checks if c["check"].endswith("each reset after its own pool release")
               and c["result"] == "PASS") == 1 + 10 + 10
    assert sum(1 for c in checks if c["check"].startswith("R1 #") and c["check"].endswith("-> ROCKSTAR NATIVE")
               and c["result"] == "PASS") == 6
    assert res["Generator 2 -> 3 (LSFG 4.0) live"] == "PASS" and res["Generator 3 -> 1 (FSR3) live"] == "PASS"
    assert res["Generator -> MOTION"] == "SKIP" and res["Generator 1 -> 2 (LSFG 3.1) live"] == "PASS"
    assert res["mode 11 shot valid"] == "PASS", res
    assert not any(e[0] in ("cross on main row", "left/right on main row", "finish row changed")
                   for e in con.side_effects), con.side_effects
    assert res["zero crashes in phase 1"] == "PASS" and res["zero crashes in phase 2"] == "PASS"
    cap_runs = [r for r in ctl.runs if r[1].endswith("capture_all_upscalers.py")]
    assert all(x in cap_runs[0] for x in ("--burrito", "--freeze-time", "--clean-shot", "--test-f4k")), cap_runs
    assert "--native-4k-launch" in cap_runs[1] and "--test-f4k" not in cap_runs[1]
    assert any(r[1].endswith("analyze_upscalers.py") for r in ctl.runs)
    assert not con.running
    owner_back(con, start)
    assert res["intentional cleanup (not undone)"] == "WARN"  # the leftover testpad, reported apart
    assert (h.archive / "console-logs" / "ps5-devmem.txt").read_bytes() == b"devmem 1\n"
    report.append(f"all phases + Native K 4K launch PASS ({len(checks)} checks, {con.t / 60:.0f} simulated min)")
    # 2. the owner's crash comes back: caught on its pid, the later phases skipped, everything restored
    con = FakeConsole(owner_dirs=owner, crash_at_1080=1)
    start = start_of(con)
    h, ctl, checks, res, fails = go("crash", con)
    assert any("crashed" in f for f in fails), fails
    assert res.get("skipped") == "SKIP"
    crash = json.loads((h.archive / "results.json").read_text())["crash_lines"]
    assert any(f"Sending signal(pid: {h.pid}" in line for line in crash), crash
    owner_back(con, start)
    report.append("pid crash caught")
    # 3. v1.4.4's order (reset before the release); 4. M1 deadlock and the direct gate string; 5. a leak
    con = FakeConsole(owner_dirs=owner, reset_first=True)
    start = start_of(con)
    h, ctl, checks, res, fails = go("order", con, phases=(0, 1, 4), cycles=1)
    assert res["Render 720P -> 1080P (the pid 163 path): each reset after its own pool release"] == "FAIL", res
    owner_back(con, start)
    con = FakeConsole(owner_dirs=owner, gate="deadlock")
    start = start_of(con)
    h, ctl, checks, res, fails = go("gate", con, phases=(0, 1, 4), gate_timeout=30.0)
    assert res["M1: the 4K gate opens and Output 4K arrives"] == "FAIL"
    owner_back(con, start)
    con = FakeConsole(owner_dirs=owner, gate="direct")
    h, ctl, checks, res, fails = go("gate_direct", con, phases=(0, 1, 4), cycles=1)
    assert res["M1: the 4K gate opens and Output 4K arrives"] == "PASS", fails
    con = FakeConsole(owner_dirs=owner, leak_mib=40.0)
    h, ctl, checks, res, fails = go("leak", con, phases=(0, 1, 4), cycles=2)
    assert any("no leak" in f for f in fails), fails
    report.append("order / deadlock / staged + direct gate / leak")
    # 6. a stale tr-spawn FOLDER stops phase 0 before anything (no close, nothing deleted); discarded on request
    con = FakeConsole(owner_dirs=owner + ["tr-spawn"])
    start = start_of(con)
    h, ctl, checks, res, fails = go("stale", con, phases=(0, 1, 4))
    assert res["no unread triggers"] == "FAIL" and con.exists("tr-spawn") and con.running and not h.journal.entries
    owner_back(con, start, allow=())
    con = FakeConsole(owner_dirs=owner + ["tr-spawn"])
    h, ctl, checks, res, fails = go("stale_discard", con, phases=(0, 4), discard_stale=True)
    assert res["stale triggers discarded (game closed)"] == "PASS" and not con.exists("tr-spawn"), fails
    assert res["owner's switches as at the start"] == "PASS", fails
    report.append("stale trigger refused / discarded on request")
    # 7. LOCK 60 FG: MOTION switches live; no lsfg4.pack: LSFG 4.0 skipped
    con = FakeConsole(owner_dirs=owner, lock60=True, lsfg4_pack=False)
    h, ctl, checks, res, fails = go("gens", con, phases=(0, 1, 2, 4), cycles=1, r1_trips=1)
    assert not fails, fails
    assert res["Generator -> LSFG 4.0"] == "SKIP" and res["Generator 2 -> 0 (MOTION) live"] == "PASS", res
    report.append("MOTION with LOCK 60 FG, LSFG 4.0 skipped without its pack")
    # 8. Ctrl-C in phase 2; 9. the capture child killed by the watchdog - its journal finished by the parent
    con = FakeConsole(owner_dirs=owner, interrupt_at=400.0)
    start = start_of(con)
    h, ctl, checks, res, fails = go("ctrlc", con)
    assert res["run interrupted (Ctrl-C)"] == "FAIL" and not any(c["phase"] == 3 for c in checks)
    owner_back(con, start)
    con = FakeConsole(owner_dirs=owner)
    start = start_of(con)
    h, ctl, checks, res, fails = go("childkill", con, phases=(0, 1, 3, 4), kill=150.0, cycles=1)
    assert res["capture: the child's unfinished restore completed here"] == "PASS", res
    assert res["capture_all_upscalers.py finished"] == "FAIL"
    owner_back(con, start)
    report.append("Ctrl-C; a killed child's journal finished by the parent")
    # 10. a klog gap: zero crashes is a WARN; 11. no testpad hook: explained; 12. phase 2 alone, game left running
    con = FakeConsole(owner_dirs=owner, klog_gap=True)
    h, ctl, checks, res, fails = go("gap", con, phases=(0, 1, 4), cycles=1)
    assert res["zero crashes in phase 1"] == "WARN", res
    con = FakeConsole(owner_dirs=owner, testpad_boot=False)
    h, ctl, checks, res, fails = go("nopad", con, phases=(0, 1, 4), cycles=1)
    assert any("pad: test commands on" in f for f in fails), fails
    con = FakeConsole(owner_dirs=owner + ["f4-fg"])
    start = start_of(con)
    h, ctl, checks, res, fails = go("phase2", con, phases=(2,), cycles=1, r1_trips=1)
    assert not fails, fails
    assert con.running
    owner_back(con, start, allow=())
    for tag in ("pre-reset", "armed-*", "post-reset"):
        assert list((h.archive / "crash").glob(f"*-{tag}/ps5-worker.txt")), tag
    report.append("klog gap WARN, no testpad explained, --phase 2 alone")
    # 13. /data cannot be listed: nothing written; 14. a wrong ELF hash stops before anything
    con = FakeConsole(owner_dirs=owner)
    con.ftp_faults.append({"op": "list", "path": "/data", "n": 99})
    start = start_of(con)
    h, ctl, checks, res, fails = go("nolist", con)
    con.ftp_faults.clear()
    assert res["the owner's switches listed"] == "FAIL" and not h.journal.entries and con.running
    owner_back(con, start, allow=())
    con = FakeConsole(owner_dirs=owner)
    h, ctl, checks, res, fails = go("badsha", con, sha="00" * 32)
    assert res["ELF pinned (sha256)"] == "FAIL" and not h.journal.entries and con.running
    report.append("unlistable /data and an unpinned ELF stop before writes")
    # T9. Receipt two seconds after a reset invalidates the cycle even if mode_live already passed.
    t = h.clock()
    ctl.video_events, ctl.klog, ctl.klog_file, ctl.klog_lock = [], [], None, threading.Lock()
    h.sleep(2)
    RealCtl._add(ctl, "RemotePlay Status (0 -> 1)")
    assert RE_VIDEO.search("SCE_MBUS_EVENT_VIDEO_OUT_EVENT") and RE_VIDEO.search("DEVICE_REMOVED")
    start = len(h.checks)
    h.check(2, "cycle", True)
    h.check(2, "mode failed", False, "no chain")
    h.video_window(2, "reset", t, t, start)
    failure = h.checks[start + 1]
    assert failure["result"] == "FAIL" and "VideoOut event" in failure["detail"] and "no chain" in failure["detail"]
    assert h.checks[start]["result"] == "INVALID" and h.clock() >= t + 25
    h.check(2, "next cycle", True)
    assert h.checks[-1]["result"] == "PASS"
    ctl.klog_lines = lambda: list(ctl.klog)
    try:
        h.video_preflight()
        raise AssertionError("preflight missed active Remote Play")
    except Abort:
        pass
    RealCtl._add(ctl, "RemotePlay Status (1 -> 0)")
    h.video_preflight()
    h.full_snapshot = lambda: (_ for _ in ()).throw(TimeoutError("LIST /data"))
    (h.archive / "summary.md").unlink()
    h.finish(False)
    assert "final snapshot" in (h.archive / "summary.md").read_text(encoding="utf8")
    report.append("T9 Remote Play window INVALID, pause and resume, final snapshot timeout")
    # A standalone display event is ambiguous only on output transitions.
    ctl.video_events.clear()
    start = len(h.checks)
    with h.reset_route(1, "M1", output_change=True):
        RealCtl._add(ctl, "SCE_MBUS_EVENT_VIDEO_OUT_EVENT eventType=0x2")
        h.check(1, "gate", True)
        h.kfree[(1, "test")] = [650.0]
    assert h.checks[start]["result"] == "PASS" and h.checks[-1]["result"] == "WARN"
    assert h.kfree[(1, "test")] == [650.0]
    with h.reset_route(1, "M1 plus removal", output_change=True):
        RealCtl._add(ctl, "DEVICE_REMOVED")
        RealCtl._add(ctl, "VIDEO_OUT_EVENT")
        h.kfree[(1, "test")].append(620.0)
    assert h.checks[-1]["result"] == "INVALID" and h.kfree[(1, "test")] == [650.0]
    with h.reset_route(2, "render only"):
        RealCtl._add(ctl, "VIDEO_OUT_EVENT")
    assert h.checks[-1]["result"] == "INVALID"
    h.cleanup = lambda: (_ for _ in ()).throw(RuntimeError("fixture cleanup"))
    try:
        h.finish(False)
        raise AssertionError("unexpected cleanup error swallowed")
    except RuntimeError as exc:
        assert str(exc) == "fixture cleanup"
    assert h.checks[-1]["result"] == "FAIL"
    assert "cleanup incomplete" in (h.archive / "summary.md").read_text(encoding="utf8")
    report.append("FAIL preserved, output switch event classification and cleanup exception")
    plan = plan_text(default_opts(), {0, 1, 2, 3, 4}, Path("x.elf"))
    assert "Phase 1" in plan and "4K step 2/3" in plan and "--burrito" in plan and DEVMEM in plan
    print("SELF-TEST OK: " + "; ".join(report))
    return 0


def plan_text(o, phases, elf):
    n, r = o["cycles"], o["r1_trips"]
    P = {0: ["checked LIST of /data -> switches-before.json (the owner's snapshot)",
             "ELF sha256 must equal --elf-sha256",
             "unread triggers (shot, shot-gen, shot-real, compare-go, tr-spawn file/folder, pad file) -> STOP before anything "
             "(--discard-stale-triggers: removed while the game is closed, as reported cleanup)",
             "ps5ctl close + confirm_closed", "leftover testpad / shot-clean -> removed (reported cleanup)",
             "packs: k720 + k1080 (w32 too) + lsfg.pack required; lsfg4 / ls1 / E / FSR4 / 720->2160 optional"],
         1: ["klog 3232 streamed; crash evidence scoped to the 'launch hooked: pid N' pid and the active window",
             "switches: testpad, trainer, upscaler-taa + helixsr-k, render-720, upscale-keep, lsfg, f4-fg",
             f"ps5ctl cycle {elf}; the last worker log archived and removed first",
             "boot: Direct K 720p (rout 2560x1440, HXK_1440p) + fg=1 eng=lsfg",
             "f4-fg OFF -> 'teardown complete ... (left=0)' -> menu re-read (open, Circle)",
             "K HYBRID 4K by switches -> 'F4q: 4K gate open' or 'F4q: 4K step 2/3 (Output 4K): asked', then "
             "rout=3840x2160 + HXK_HYBRID",
             f"Hybrid -> Direct K: pad {ROUTE_UPSCALING},{ROUTE_HYBRID_TO_DIRECT}",
             f"Render 720P -> 1080P: pad {ROUTE_UPSCALING},{ROUTE_RENDER_720_TO_1080} - exactly 1 reset, after its "
             "own pool release; HXK_1080_1440; status advancing",
             f"{n}x (1080P -> 720P [{ROUTE_RENDER_1080_TO_720}], 720P -> 1080P), the same checks; leak: free memory "
             f"after the release at the same size (limit {o['leak_mib']} MiB)"],
         2: ["f4-fg ON (lsfg) + menu re-read -> 'Frame gen READY live', fg=1 eng=lsfg",
             f"{n}x render round trips with FG ON",
             f"{r}x R1 on K HYBRID 1080p 4K and on Direct K 1080p: '{ROUTE_UPSCALING}', r1 (\"R1's comparison\", "
             "ups=off), r1 (no log: ack + fresh seq + ul=0 + the mode + its chain; 'comparison over' = unexpected "
             f"exit), '{ROUTE_LEAVE_UPSCALING}'",
             "generators: switches + menu re-read; 'F4i: switching generator 2 -> 3', READY live, eng=lsfg; 3 -> 0 "
             "MOTION (LOCK 60 FG only); -> 1 FSR3; -> 2 LSFG 3.1",
             "f4-fg OFF -> teardown complete"],
         3: ["capture_all_upscalers.py --burrito --freeze-time --clean-shot --test-f4k (watchdog: Ctrl-Break, then "
             "kill; the child's journal finished here; its menu side effects put back)",
             "analyze_upscalers.py on the valid shots" + "".join(f" --roi {x}" for x in o.get("roi") or [])],
         5: ["(--native-4k-launch) relaunch with hxk-native-4k, FG off, Direct K 720p + output-4k -> "
             "capture --native-4k-launch (00 + 11, HXK_720_2160)"],
         4: ["planned close (klog after it is not crash evidence)",
             "always: the child's and our journal undone newest first, menu-written switches back to the snapshot, "
             "the delta reported",
             f"always: logs (incl. {DEVMEM}) + klog -> " + str(ARCHIVE_ROOT / "<stamp>")]}
    out = [f"HelixFX v1.4.5 qualification plan - host {o['host']}, phases {sorted(phases)}"]
    for ph in (0, 1, 2, 3, 5, 4):
        if ph in phases or ph == 4:
            out.append(f"\nPhase {ph}" + ("" if ph in phases else " (cleanup part only)"))
            out += ["  - " + s for s in P[ph] if ph in phases or "always" in s]
    return "\n".join(out)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--host", default=DEFAULT_HOST)
    ap.add_argument("--phase", default="0,1,2,3,4", help="comma list of 0..5 (the cleanup part of 4 always runs)")
    ap.add_argument("--elf", type=Path, help="the v1.4.5 build to boot (required for phases 0, 1 or 5)")
    ap.add_argument("--elf-sha256", help="its sha256 (required for phases 0, 1 or 5: the ELF has no version string)")
    ap.add_argument("--archive", type=Path)
    ap.add_argument("--cycles", type=int, default=5)
    ap.add_argument("--r1-trips", type=int, default=3,
                    help="fixed route: L1+R1+Touch, Up twice, Cross, isolated R1 toggles (also with --via switch)")
    ap.add_argument("--via", choices=["pad", "switch"], default="pad",
                    help="render and Hybrid -> Direct changes through the menu (default) or switches")
    ap.add_argument("--native-4k-launch", action="store_true", help="add phase 5 (a launch for Native K 4K)")
    ap.add_argument("--discard-stale-triggers", action="store_true")
    ap.add_argument("--leak-mib", type=float, default=32.0)
    ap.add_argument("--roi", action="append", default=[])
    ap.add_argument("--modes", help="passed to capture_all_upscalers.py --modes")
    ap.add_argument("--capture-timeout", type=float, default=7200.0)
    ap.add_argument("--clean-leftover-nofxown", action="store_true", help="remove confirmed leftover directory while closed")
    ap.add_argument("--dry-run", action="store_true")
    ap.add_argument("--self-test", action="store_true")
    a = ap.parse_args()
    if a.self_test:
        return self_test()
    try:
        phases = {int(x) for x in a.phase.split(",") if x.strip()}
    except ValueError:
        ap.error("--phase: a comma list of 0..5")
    if a.native_4k_launch:
        phases.add(5)
    if not phases <= {0, 1, 2, 3, 4, 5}:
        ap.error("--phase: a comma list of 0..5")
    o = default_opts(host=a.host, cycles=a.cycles, r1_trips=a.r1_trips, via=a.via, leak_mib=a.leak_mib, roi=a.roi,
                     modes=a.modes, clean_nofxown=a.clean_leftover_nofxown, discard_stale=a.discard_stale_triggers, capture_timeout=a.capture_timeout)
    if a.dry_run:
        print(plan_text(o, phases, a.elf or Path("<--elf>")))
        return 0
    if phases & {0, 1, 5} and (not a.elf or not a.elf_sha256):
        ap.error("a live run needs --elf and --elf-sha256 (the verified v1.4.5 build)")
    archive = a.archive or ARCHIVE_ROOT / time.strftime("%Y%m%d-%H%M%S")
    archive.mkdir(parents=True, exist_ok=True)
    fh = open(archive / "harness.log", "a", encoding="utf-8")

    def say(*x):
        s = " ".join(str(v) for v in x)
        print(s, flush=True)
        for line in s.splitlines() or [""]:
            fh.write(time.strftime("%Y-%m-%d %H:%M:%S ") + line + "\n")
        fh.flush()
    ctl = RealCtl(a.host, archive, say)
    for port, what in ((2121, "ftp"), (9021, "the ELF loader")):
        if not ctl.port_open(port):
            say(f"FAILED: {what} ({port}) on {a.host} does not answer")
            return 1
    checks = Harness(ctl, archive, a.elf or Path("."), a.elf_sha256, phases, o, say=say).run()
    return 1 if any(c["result"] in ("FAIL", "INVALID") for c in checks) else 0


if __name__ == "__main__":
    sys.exit(main() or 0)
