# SPDX-License-Identifier: GPL-3.0-only
"""Follow the picture from the upscaler's output to the display buffer in one dcbprobe dump, and say whether the game
scales it again on the way (docs/helixsr/final-scale.md). Reads local files only.

  scale_trace.py ps5-dcb.bin ps5-dcb.txt [--dest 0xADDR] [--all] [--no-disasm]

Use a deep dump (/data/ps5-fg-dcbdump-deep, or -scale with the staged overlay): it holds the shader code, and so which
image each instruction reads, and how. Without code every image in a pass's tables is only a candidate, and the answer
stays UNKNOWN. Exit code: 0 no second scale by size, 3 a second scale, 4 unknown.
"""
import argparse
import re
import struct
import subprocess
import sys
from collections import namedtuple
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parents[1] / "native/tools"))
from dcb_probe_decode import Walker, records, words  # noqa: E402

PS_UD, CS_UD = 0xC, 0x240
T = namedtuple("T", "base w h fmt sw kind")
WRITES = ("image_store", "image_atomic")


def flt(v):
    return struct.unpack("<f", struct.pack("<I", v & 0xFFFFFFFF))[0]


def tsharp(d):
    """an image descriptor's eight words -> T, or None. The size is the view's first level"""
    kind = d[3] >> 28
    base = ((d[1] & 0xFF) << 32 | d[0]) << 8
    if kind not in (9, 13) or not 0x10000 <= base < 1 << 48:
        return None
    level = (d[3] >> 12) & 15
    w, h = ((d[1] >> 30) | (d[2] & 0xFFF) << 2) + 1, ((d[2] >> 14) & 0x3FFF) + 1
    if w > 8192 or h > 8192:
        return None
    return T(base, max(1, w >> level), max(1, h >> level), (d[1] >> 20) & 0x1FF, (d[3] >> 20) & 31, kind)


def sampler(d):
    f = ("point", "linear", "aniso point", "aniso linear")
    return (f"mag {f[d[2] >> 20 & 3]}, min {f[d[2] >> 22 & 3]}, clamp {d[0] & 7}/{d[0] >> 3 & 7}"
            + (", unnormalized" if d[0] >> 15 & 1 else ""))


class Events(list):
    """the walker's event list; each append keeps the registers this tool reads"""

    def __init__(self, wk):
        super().__init__()
        self.wk, self.regs = wk, []

    def append(self, ev):
        super().append(ev)
        self.regs.append((dict(self.wk.ctx), dict(self.wk.sh)))


def rect_of(ctx):
    """viewport 0's size and the size left of it by the scissors. None: the viewport is not in the dump"""
    v = [ctx.get(r) for r in range(0x10F, 0x113)]
    if None in v:
        return None
    sx, ox, sy, oy = map(flt, v)
    r = [ox - abs(sx), oy - abs(sy), ox + abs(sx), oy + abs(sy)]
    view = (2 * abs(sx), 2 * abs(sy))
    wo = ctx.get(0x80, 0)
    off = [x - 0x10000 if x & 0x8000 else x for x in (wo & 0xFFFF, wo >> 16)]
    mode = ctx.get(0x292)
    for tl, br, rel in ((0xC, 0xD, False), (0x81, 0x82, True), (0x90, 0x91, True), (0x94, 0x95, True)):
        if tl not in ctx or br not in ctx or (tl == 0x94 and mode is not None and not mode & 2):
            continue
        a, b = ctx[tl], ctx[br]
        o = off if rel and not a >> 31 else (0, 0)
        r = [max(r[0], (a & 0x7FFF) + o[0]), max(r[1], (a >> 16 & 0x7FFF) + o[1]),
             min(r[2], (b & 0x7FFF) + o[0]), min(r[3], (b >> 16 & 0x7FFF) + o[1])]
    return view, (max(0, r[2] - r[0]), max(0, r[3] - r[1]))


def colour_targets(ctx):
    mask, out = ctx.get(0x8E, 0), []
    for n in range(8):
        info, lo, a2 = ctx.get(0x31C + 15 * n, 0), ctx.get(0x318 + 15 * n, 0), ctx.get(0x3B0 + n, 0)
        if mask >> 4 * n & 15 and lo and info >> 2 & 31:
            out.append(T((lo | (ctx.get(0x390 + n, 0) & 0xFF) << 32) << 8, (a2 >> 14 & 0x3FFF) + 1, (a2 & 0x3FFF) + 1,
                         info >> 2 & 31, ctx.get(0x3B8 + n, 0) >> 14 & 31, "cb"))
    return out


class Memory:
    def __init__(self):
        self.m = {}

    def add(self, a, b):
        if len(b) > len(self.m.get(a, b"")):
            self.m[a] = b
        self.keys = None

    def read(self, a, n):
        import bisect
        if self.keys is None:
            self.keys = sorted(self.m)
        i = bisect.bisect_right(self.keys, a) - 1
        while i >= 0 and i > bisect.bisect_right(self.keys, a) - 9:  # copies overlap: the nearest few starts
            k = self.keys[i]
            if a + 4 * n <= k + len(self.m[k]):
                return struct.unpack_from(f"<{n}I", self.m[k], a - k)
            i -= 1
        return None


_cache = {}


def disassemble(programs):
    """{address: code bytes} -> {address: [text lines up to the end of the shader]}, with the toolchain's LLVM"""
    need = {a: c for a, c in programs.items() if c not in _cache}
    if need:
        src, order = [".text"], list(need)
        for i, a in enumerate(order):
            src.append(f"pgm_{i}:")
            w = words(need[a])
            src += [".long " + ",".join(map(hex, w[k:k + 16])) for k in range(0, len(w), 16)]
        t = "artifacts/ps5-build/toolchain/local/usr/lib"
        sh = (f"export LD_LIBRARY_PATH=$PWD/{t}/x86_64-linux-gnu; b={t}/llvm-22/bin; d=$(mktemp -d); cat > $d/a.s; "
              "$b/llvm-mc -triple=amdgcn-- -mcpu=gfx1013 -filetype=obj $d/a.s -o $d/a.o && "
              "$b/llvm-objdump -d --mcpu=gfx1013 $d/a.o; rm -r $d")
        cmd = ["wsl", "--exec", "bash", "-c", sh] if sys.platform == "win32" else ["bash", "-c", sh]
        r = subprocess.run(cmd, input="\n".join(src).encode() + b"\n", cwd=HERE.parents[1], capture_output=True)
        out = r.stdout.decode("utf-8", "replace")
        if "<pgm_0>" not in out:
            raise RuntimeError("no disassembly: " + r.stderr.decode("utf-8", "replace")[:400])
        for part in re.split(r"\n[0-9a-f]+ <pgm_", out)[1:]:
            n, body = part.split(">:", 1)
            lines, last = [], -1
            for line in body.splitlines():
                line = line.split("//")[0].strip()
                if line.startswith(("s_code_end", ".long", "<unknown>")):
                    break
                if line:
                    lines.append(line)
                    if line.startswith("s_endpgm"):
                        last = len(lines)
            _cache[need[order[int(n)]]] = lines[:last] if last > 0 else None  # None: the copy ends inside the shader
    return {a: _cache[c] for a, c in programs.items()}


def sregs(s):
    m = re.fullmatch(r"s\[(\d+):(\d+)\]", s)
    if m:
        return list(range(int(m[1]), int(m[2]) + 1))
    m = re.fullmatch(r"s(\d+)", s)
    return [int(m[1])] if m else None


def image_ops(lines, user, mem):
    """the image instructions, each with its descriptor. Scalar loads are followed with the captured values, in program
    order: a branch is not evaluated, and what is not known stays None"""
    s, out = dict(user), []

    def val(x):
        r = sregs(x)
        if r:
            return s.get(r[0])
        try:
            return int(x, 0) & 0xFFFFFFFF
        except ValueError:
            return 0 if x == "null" else None

    for line in lines:
        op, _, rest = line.partition(" ")
        a = [x.strip() for x in re.split(r",\s*(?![^\[]*\])", rest)]
        if op.startswith("image_"):
            regs = [sregs(x.split()[0]) for x in a]
            t = next((r for r in regs if r and len(r) == 8), None)
            q = next((r for r in regs if r and len(r) == 4), None)
            tw = [s.get(r) for r in t] if t else [None]
            qw = [s.get(r) for r in q] if q else [None]
            out.append((op, None if None in tw else tsharp(tw), None if None in qw else sampler(qw)))
            continue
        d = sregs(a[0]) if a and a[0] else None
        if not op.startswith("s_") or not d or op.startswith(("s_cmp", "s_bitcmp")):
            m = re.fullmatch(r"v_read(first)?lane_b32(_e64)?", op)
            if m and d:
                s[d[0]] = None
            continue
        new = [None] * len(d)
        m = re.fullmatch(r"s_(buffer_)?load_dword(?:x\d+)?", op)
        if m and len(a) >= 3:
            b = sregs(a[1])
            bv = [s.get(r) for r in b] if b else [None]
            parts = a[2].split()
            off = sum(val(p) for p in parts) if None not in map(val, parts) else None
            if None not in bv[:2] and off is not None:
                base = bv[0] | (bv[1] & 0xFFFF) << 32
                got = mem.read((base + off) & ~3, len(d))
                new = list(got) if got else new
        elif op in ("s_mov_b32", "s_movk_i32"):
            new = [val(a[1])]
        elif op == "s_mov_b64" and sregs(a[1]):
            new = [s.get(r) for r in sregs(a[1])]
        elif op in ("s_add_u32", "s_lshl_b32", "s_and_b32", "s_or_b32", "s_lshr_b32") and len(a) == 3:
            x, y = val(a[1]), val(a[2])
            if None not in (x, y):
                new = [{"s_add_u32": x + y, "s_lshl_b32": x << (y & 31), "s_and_b32": x & y, "s_or_b32": x | y,
                        "s_lshr_b32": x >> (y & 31)}[op] & 0xFFFFFFFF]
        for r, v in zip(d, new):
            s[r] = v
    return out


class Node:
    """one image as one pass left it. region: the part written; view: the size the source is drawn at"""

    def __init__(self, event, image, region, view=None, edges=(), note=""):
        self.event, self.image, self.region, self.edges, self.note = event, image, region, edges, note
        self.view = view or region
        own = region[0] * region[1]
        self.best = max(edges, key=lambda e: (min(e.src.cap, e.sw * e.sh), e.known), default=None)
        self.cap = min(own, self.best.src.cap, self.best.sw * self.best.sh) if self.best else own


Edge = namedtuple("Edge", "src sw sh known ops")


def same(a, b):
    return abs(a - b) <= max(1, .002 * b)


def trace(binary, text, dest=None, disasm=True):
    """-> dict: verdict, steps on the best path, gaps, every pass that reads the picture"""
    tables, calls, links, udmem, pgm, applies, flip = {}, {}, [], Memory(), {}, {}, None
    for kind, index, addr, b in records(binary):
        if kind in (2, 8, 9):
            udmem.add(addr, b)
        if kind == 2:
            tables[addr] = b
        elif kind == 3:
            calls[addr] = words(b)
        elif kind == 4:
            flip = (addr, words(b))
        elif kind == 7:
            links.append((index >> 16, index & 0xFFFF, addr, words(b)))
        elif kind == 10:
            pgm[(index, addr)] = b
        elif kind == 11:
            applies[min(index, 1)] = words(b)
    gaps = []
    if "TRUNCATED" in text:
        gaps.append("the dump is truncated")
    up = re.search(r"up before (0x[0-9a-f]+) after (0x[0-9a-f]+)", text)
    nup = re.search(r"next apply 1: cb 0x[0-9a-f]+ up before (0x[0-9a-f]+) after (0x[0-9a-f]+)", text)
    ranges = [tuple(int(x, 16) for x in m.groups()) for m in (nup, up) if m]
    apply_rec = None
    r0 = next((r for r in ranges if r[0] and any(a <= r[0] < a + 4 * len(w) for *_, a, w in links)), (0, 0))
    if up and r0[0]:
        apply_rec = applies.get(0 if r0[0] == int(up.group(1), 16) else 1)
    m = re.search(r"display buffers: game (0x[0-9a-f]+) (0x[0-9a-f]+)", text)
    display = {int(x, 16) for x in m.groups()} if m else set()
    wk = Walker(tables, calls, True, *r0)
    wk.events = Events(wk)
    if not r0[0]:
        return dict(verdict="UNKNOWN", why="the upscaler's commands are not in the dump", steps=[], gaps=gaps, readers=[])
    for k, i, a, w in sorted(links):
        wk.walk(w, a, f"k{k}.{i}")
    if flip:
        wk.walk(flip[1], flip[0], "flip")
    if wk.missing_tables or wk.missing_calls:
        gaps.append(f"{wk.missing_tables} register tables and {wk.missing_calls} called buffers are not in the dump")
    if wk.ops.get(0x16):
        gaps.append(f"{wk.ops[0x16]} indirect dispatches have no size here")

    want, after = {}, []
    for i, ev in enumerate(wk.events):
        stage = 0 if ev[0] == "draw" else 1
        if ev[8] in ("UPSCALER", "after the upscaler"):
            after.append(i)
            if (stage, ev[7]) in pgm:
                want[(stage, ev[7])] = pgm[(stage, ev[7])]
    code = disassemble(want) if disasm and want else {}

    def reads(i):
        """[(op or None, T, sampler)], code known?"""
        ev, (_, sh) = wk.events[i], wk.events.regs[i]
        stage, first, n = (0, PS_UD, 32) if ev[0] == "draw" else (1, CS_UD, 16)
        user = {k: sh[first + k] for k in range(n) if first + k in sh}
        lines = code.get((stage, ev[7]))
        if lines is not None:
            ops = image_ops(lines, user, udmem)
            if all(t for _, t, _ in ops):
                return ops, True
        else:
            ops = []
        found = [o for o in ops if o[1]]
        for k in range(n - 1):
            if k in user and k + 1 in user:
                p = user[k] | (user[k + 1] & 0xFFFF) << 32
                b = next((x for x in (udmem.m.get(p),) if x), b"") if p >= 1 << 32 else b""
                for o in range(0, len(b) - 31, 16):
                    t = tsharp(struct.unpack_from("<8I", b, o))
                    if t:
                        found.append((None, t, None))
        return found, False

    by_link = {f"k{k}.{i}": w for k, i, _, w in links}

    def groups(ev):
        head, _, call = ev[1].rpartition(">")
        w = by_link.get(call) if not head else calls.get(int(call, 16)) if call.startswith("0x") else None
        return w[ev[2] + 1:ev[2] + 3] if w else None

    # the upscaler's output: named, recorded by the overlay, or the one image its last dispatch stores into
    out, guess = None, False
    if dest:
        out = dest
    elif apply_rec and len(apply_rec) >= 32 and tsharp(apply_rec[24:32]):
        out = tsharp(apply_rec[24:32]).base
    else:
        st = [t.base for i in after if wk.events[i][8] == "UPSCALER" for o, t, _ in reads(i)[0] if o and o.startswith(WRITES)]
        out, guess = st[-1] if st else None, True  # with a model's block or SKIP the output may be another image
    if not out:
        return dict(verdict="UNKNOWN", why="the upscaler's output image is not known: give --dest", steps=[], gaps=gaps,
                    readers=[])
    live, readers, final = {}, [], None
    for i in after:
        ev, (ctx, sh) = wk.events[i], wk.events.regs[i]
        if ev[8] == "UPSCALER":
            continue
        got, known = reads(i)
        if out not in live and not readers:
            t = next((t for _, t, _ in got if t.base == out), None)
            if t:
                live[out] = Node(None, t, (t.w, t.h))
        edges = {}
        for op, t, smp in got:
            n = live.get(t.base)
            if n is None or (op and op.startswith(WRITES)):
                continue
            sw, sh_ = round(min(t.w, n.region[0])), round(min(t.h, n.region[1]))  # a bigger view of a partly written image
            e = edges.setdefault(t.base, Edge(n, sw, sh_, op is not None, []))
            e.ops.append((op or "in its tables", smp))
        note = ""
        if ev[0] == "draw":
            tg, r = colour_targets(ctx), rect_of(ctx)
            if r is None:
                if edges:
                    gaps.append(f"{ev[1]}@{ev[2]}: no viewport in the dump")
            view, region = r or (None, None)
        else:
            tg = [t for o, t, _ in got if o and o.startswith(WRITES)]
            if edges and not tg:
                gaps.append(f"{ev[1]}@{ev[2]}: a compute pass reads the picture, its output is not known")
            g = groups(ev)
            view = region = None
            nt = [sh.get(0x207 + k, 0) & 0xFFFF for k in range(2)]
            if g and all(nt):
                region = (g[0] * nt[0], g[1] * nt[1])  # rounded up to whole groups: cut to the image below
        for t in {t.base: t for t in tg}.values():
            reg = (min(region[0], t.w), min(region[1], t.h)) if region else (t.w, t.h)
            if not region:
                note = "written size not known"
            if edges:
                n = Node(ev, t, reg, view or reg, tuple(edges.values()), note)
                prev = live.get(t.base)
                if prev and prev.event and n.cap < prev.cap and prev.image[1:3] == t[1:3] and t.base in display:
                    n = prev  # a small thing drawn over the finished picture
                live[t.base] = n
                readers.append(n)
                if t.base in display and (final is None or n.cap >= final.cap):
                    final = n
            elif t.base in live and (live[t.base].image.w, live[t.base].image.h) != (t.w, t.h):
                del live[t.base]  # the memory is another image now
    steps, n = [], final
    while n is not None and n.best is not None:
        steps.append(n)
        n = n.best.src
    steps.reverse()
    res = dict(code=code, regs={id(n): wk.events.regs[wk.events.index(n.event)] for n in steps}, pgm=pgm, steps=steps, gaps=gaps, readers=readers, out=out, display=display)
    if final is None:
        res.update(verdict="UNKNOWN", why="no pass was seen taking the picture to a display buffer")
        return res
    scales = [s for s in steps if not (same(s.view[0], s.best.sw) and same(s.view[1], s.best.sh))]
    partial = [s for s in steps if s.region[0] < .9 * s.image.w or s.region[1] < .9 * s.image.h]
    res["scales"] = scales
    if not all(s.best.known for s in steps) or any(s.note for s in steps):
        res.update(verdict="UNKNOWN", why="a pass on the path has no readable code or size")
    elif scales:
        res.update(verdict="SCALED", why="; ".join(f"{s.best.sw}x{s.best.sh} -> {s.view[0]:.0f}x{s.view[1]:.0f}"
                                                   for s in scales))
    elif partial:
        res.update(verdict="UNKNOWN", why="a pass on the path writes part of its image")
    else:
        res.update(verdict="1:1", why="every pass on the path reads and writes the same size")
    if guess:
        res.update(verdict="UNKNOWN", why=f"the upscaler's output is only guessed ({out:#x}); with it: {res['verdict']}, "
                   f"{res['why']}. Give --dest from the same frame")
    return res


def show(n):
    ev, e = n.event, n.best
    ops = {}
    for op, smp in e.ops:
        ops[(op, smp)] = ops.get((op, smp), 0) + 1
    how = "; ".join(f"{k}x {op}" + (f" ({smp})" if smp else "") for (op, smp), k in ops.items())
    rx, ry = n.view[0] / e.sw, n.view[1] / e.sh
    return (f"{ev[0]} {ev[1]}@{ev[2]} program {ev[7]:#x}: {e.src.image.base:#x} {e.sw}x{e.sh} fmt {e.src.image.fmt} -> "
            f"{n.image.base:#x} {n.region[0]:.0f}x{n.region[1]:.0f} of {n.image.w}x{n.image.h} fmt {n.image.fmt}"
            f" | x{rx:.3f} y{ry:.3f} | {how}" + (f" | {n.note}" if n.note else ""))


def listing(r):
    """the shaders of the path, with the vertex stage when the overlay copied it: for reading the UV by hand"""
    out = []
    for n in r["steps"]:
        ctx, sh = r["regs"][id(n)]
        stage = 0 if n.event[0] == "draw" else 1
        out += ["== " + show(n), "-- " + ("pixel" if stage == 0 else "compute"), *(r["code"].get((stage, n.event[7])) or ["not known"])]
        for k, name, lo in ((2, "ES (vertex)", 0xC8), (3, "GS", 0x88), (4, "VS", 0x48)) if stage == 0 else ():
            a = (sh.get(lo, 0) | (sh.get(lo + 1, 0) & 0xFF) << 32) << 8
            if (k, a) in r["pgm"]:
                out += [f"-- {name} {a:#x}", *(disassemble({a: r["pgm"][(k, a)]})[a] or ["not whole"])]
        out.append("")
    return "\n".join(out)


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("bin", type=Path)
    p.add_argument("txt", type=Path)
    p.add_argument("--dest", type=lambda x: int(x, 0), help="the upscaler's output image")
    p.add_argument("--all", action="store_true", help="every pass that reads the picture, not only the path")
    p.add_argument("--no-disasm", action="store_true")
    p.add_argument("--listing", type=Path, help="write the path's shaders here (game code: keep it in artifacts/)")
    a = p.parse_args()
    r = trace(a.bin.read_bytes(), a.txt.read_text(errors="replace"), a.dest, not a.no_disasm)
    print(f"second scale: {r['verdict']} - {r['why']}")
    if r.get("out"):
        print(f"upscaler output {r['out']:#x}")
    for s in r["steps"]:
        print("  " + show(s))
    if a.all:
        print("every pass that reads the picture or something made from it:")
        for s in r["readers"]:
            print("  " + show(s))
    for g in dict.fromkeys(r["gaps"]):
        print("gap: " + g)
    if a.listing and r["steps"]:
        a.listing.write_text(listing(r))
    print("The sizes do not show a shift of the sampling point: check it with scale_evidence.py.")
    return {"1:1": 0, "SCALED": 3}.get(r["verdict"], 4)


if __name__ == "__main__":
    sys.exit(main())
