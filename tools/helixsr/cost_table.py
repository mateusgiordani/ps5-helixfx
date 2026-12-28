# SPDX-License-Identifier: GPL-3.0-only
"""Table of the frame-cost probe's log lines (hx_cost_log.inc; docs/helixsr/loader-costs.md).

  cost_table.py ps5-fsr4-f4.txt      the windows kept and left out, then each comparison
  cost_table.py --fg LOG             the frame generation session: frames that go out by copy are kept
  cost_table.py --probe LOG          the probe's own cost: the module's "15 s pacing" reports with `cost` off and on
  cost_table.py --self-test

Exit code 1: nothing in the log can be used (the probe was off, it is another ELF's log, or every window was left out).

A visit is a run of windows with the same arm, model, sizes, stamps and TAA setting. Its figure is the median of its
windows. A comparison pairs each visit of one arm with the nearest visit of the other arm, or with the mean of both when
one is as near before as after: in an alternating order a slow drift of the scene cancels. Only the pairs at the
shortest distance of that comparison count, and a stretch with `cost` off ends a visit. It is called resolved only
with three pairs or more that all have the same sign, and not if the other arm was always on the same side (the drift is
then in every pair). Otherwise the difference is not known from this run.
"""
import re
import statistics as st
import sys
from pathlib import Path

NEEDED = ("frames", "mean", "p50", "p95", "p99", "f_flips", "f_gpu", "f_limited", "applies", "inserted", "held", "bypassed",
          "skipped", "resets", "notready")
PAIR = re.compile(r"(\S+) (-|\d+(?:/-?[\d.]+){4})(?= |$)")


def num(text, key):
    m = re.search(r"(?:^|[ |])" + re.escape(key) + r" (-?[\d.]+)", text)
    return float(m.group(1)) if m else None


def parse(lines):
    wins, cur, quiet = [], None, 0
    for line in lines:
        quiet += "15 s pacing:" in line
        m = re.search(r"HXC (\d+) (frame|cpu|gpu)\b(.*)", line)
        if not m:
            continue
        n, kind, rest = int(m.group(1)), m.group(2), m.group(3)
        if kind == "frame":
            head, ms, edge, flips, calls = (rest.split(" | ") + [""] * 5)[:5]
            a = re.search(r"arm (\S+) model (\S+) size (\S+) stamps (\d) skip (\d) stats (\d) menu (\d) gens (\d)", head)
            if not a:
                continue
            cur = dict(n=n, gap=bool(wins) and quiet > 3, arm=a[1], model=a[2], size=a[3], stamps=int(a[4]), skip=int(a[5]), stats=int(a[6]),
                       menu=int(a[7]), gens=int(a[8]), frames=num(ms, "n"), mean=num(ms, "mean"), p50=num(ms, "p50"), p95=num(ms, "p95"),
                       p99=num(ms, "p99"), edge=num(edge, "p50") if num(edge, "n") else None, cpu={}, gpu={})
            for k in ("flips", "gpu", "native", "limited"):
                cur["f_" + k] = num(flips, k)
            for k in ("applies", "inserted", "held", "bypassed", "skipped", "resets", "notready"):
                cur[k] = num(calls, k)
            wins.append(cur)
            quiet = 0
        elif cur and cur["n"] == n:
            for k, v in PAIR.findall(rest.split("max:", 1)[-1]):
                if v != "-":
                    cur[kind][k] = [float(x) for x in v.split("/")]
    return wins


def why_not(w, fg=False):
    """The reason a window cannot be used, or None. Missing GPU times do not make one unusable: they are said apart."""
    if any(w[k] is None for k in NEEDED):
        return "line cut short"
    if w["gens"] and not fg:
        return "frame generation on: use --fg"
    if not w["frames"] or w["frames"] < 100:
        return "too few frames"
    if w["stats"] or w["menu"]:
        return "stats or menu on: frames copied"
    if not w["gens"] and w["f_gpu"] < w["f_flips"] - 2:
        return "frames not on the game's own flip"
    if w["f_limited"] > 0.01 * w["f_flips"]:
        return "held by the frame limiter"
    if w["resets"]:
        return "history reset or game reset"
    ap = w["applies"]
    want = {"on": "inserted", "hold": "held", "bypass": "bypassed"}.get(w["arm"])
    if want and abs(w[want] - ap) > 3:
        return f"{want} {w[want]:.0f} of {ap:.0f} calls"
    if w["arm"] in ("taa", "bypass", "hold") and w["inserted"]:
        return "a block went in"
    if w["arm"] == "on" and w["skip"] and abs(w["skipped"] - ap) > 3:
        return f"the game's TAA skipped {w['skipped']:.0f} of {ap:.0f}"
    if w["arm"] == "on" and not w["skip"] and w["skipped"]:
        return "the game's TAA was skipped with SKIP off"
    if w["arm"] in ("on", "hold") and w["notready"] > 0.01 * ap:
        return "blocks not ready"
    if w["arm"] == "loading":
        return "loading"
    return None


def key(w):
    return (w["arm"], w["model"], w["size"], w["stamps"], w["skip"] if w["arm"] == "on" else 0, w["gens"])


def name(k):
    s = k[0] if k[1] == "-" else f"{k[0]} {k[1]}"
    return s + ("" if k[0] != "on" else " TAA SKIP" if k[4] else " TAA RUN") + (" +stamps" if k[3] else "") + \
        ("" if not k[5] else " FG paused" if k[5] == 9 else f" FG x{k[5] + 1}")


def visits(wins, fg=False):
    out = []
    last = None
    for w in wins:
        bad = why_not(w, fg)
        if w["gap"]:  # `cost` was off for a while: another visit, and not a neighbour of the last
            out.append((("off", "-", w["size"], 0, 0, 0), []))
            last = None
        if key(w) != last:
            out.append((key(w), []))
            last = key(w)
        if not bad:
            out[-1][1].append(w)
    return out  # with the empty ones: they hold their place, so that a pair is never called nearer than it was


def med(v, f):
    x = [f(w) for w in v]
    x = [a for a in x if a is not None]
    return st.median(x) if x else None


def compare(vs, a, b, f):
    """b minus a for each visit of b that has an a as near as any b has, and the sides a was on: -1 before, 1 after."""
    got = []
    for i, (k, v) in enumerate(vs):
        if k != b:
            continue
        at = [j for j, u in enumerate(vs) if u[0] == a and u[1]]
        near = min((abs(j - i) for j in at), default=0)
        pick = [(j, med(vs[j][1], f)) for j in at if abs(j - i) == near]
        pick = [x for x in pick if x[1] is not None]
        own = med(v, f)
        if pick and own is not None:
            got.append((near, own - sum(x[1] for x in pick) / len(pick), {1 if j > i else -1 for j, _ in pick}))
    best = min((g[0] for g in got), default=0)
    got = [g for g in got if g[0] == best]
    return [g[1] for g in got], set().union(*(g[2] for g in got))


def verdict(d, sides=(-1, 1)):
    if len(d) < 3:
        return f"not resolved ({len(d)} pairs, 3 needed)"
    if len(sides) < 2:
        return "not resolved (the other arm always on the same side: drift)"
    return "resolved" if min(d) > 0 or max(d) < 0 else "not resolved (the sign changes)"


def report(wins, out=print, fg=False):
    for w in wins:
        bad = why_not(w, fg)
        if bad:
            out(f"window {w['n']} ({name(key(w))}) left out: {bad}")
    vs = visits(wins, fg)
    if not any(v for _, v in vs):
        out("no usable window" if wins else "no HXC windows: `cost` was off, or this is another ELF's log")
        return False
    for k, v in vs:  # times that are missing are said, never shown as zero
        if v and any(w["edge"] is None for w in v):
            out(f"{name(k)}: no GPU edge in {sum(w['edge'] is None for w in v)} of {len(v)} windows")
        if v and k[3] and k[0] == "on":
            few = sum(w["gpu"].get("stamped", [0])[0] < 10 for w in v)
            if few:
                out(f"{name(k)}: fewer than 10 stamped blocks in {few} of {len(v)} windows")
    out("\nvisit | windows | frame ms mean | p50 | p95 | p99 | GPU edge ms")
    for k, v in vs:
        if not v:
            continue
        e = med(v, lambda w: w["edge"])
        out(f"{name(k)} {k[2]} | {len(v)} | {med(v, lambda w: w['mean']):.3f} | {med(v, lambda w: w['p50']):.3f} | "
            f"{med(v, lambda w: w['p95']):.3f} | {med(v, lambda w: w['p99']):.3f} | " + ("-" if e is None else f"{e:.3f}"))
    keys = list(dict.fromkeys(k for k, v in vs if v))

    def is_(k, arm, **kw):
        return k[0] == arm and all(k[{"model": 1, "size": 2, "stamps": 3, "skip": 4, "gens": 5}[n]] == x for n, x in kw.items())

    out("\ncomparison, frame ms (mean) | median | range | pairs | result")
    for b in keys:
        arm, model, size, stamps, skip, gens = b
        rows = []
        if arm == "taa":
            rows += [("idle hook", k) for k in keys if is_(k, "bypass", size=size, stamps=stamps, gens=gens)]
        if arm == "hold":
            rows += [("CPU preparation", k) for k in keys if is_(k, "taa", size=size, stamps=stamps, gens=gens)]
        if arm == "on" and not skip:
            rows += [("block, TAA kept", k) for k in keys if is_(k, "hold", model=model, size=size, stamps=stamps, gens=gens)]
        if arm == "on" and skip:
            rows += [("net of the exchange", k) for k in keys if is_(k, "taa", size=size, stamps=stamps, gens=gens)]
        if arm == "on" and not skip:
            rows += [("the game's TAA", k) for k in keys if k == (arm, model, size, stamps, 1, gens)]
        if stamps:
            rows += [("stamps' overhead", k) for k in keys if k == (arm, model, size, 0, skip, gens)]
        if gens % 9:
            rows += [("frame generation", k) for k in keys if k[:5] == b[:5] and k[5] in (0, 9)]
        for what, a in rows:
            d, sides = compare(vs, a, b, lambda w: w["mean"])
            if d:
                out(f"{what}: {name(b)} minus {name(a)}, {size} | {st.median(d):+.3f} | {min(d):+.3f} .. {max(d):+.3f} | "
                    f"{len(d)} | {verdict(d, sides)}")
    for kind, unit in (("cpu", "CPU"), ("gpu", "GPU, stamped blocks")):
        out(f"\n{unit} us: arm | span | windows | p50 median (range) | p90 | max")
        for k in keys:
            ws = [w for kk, v in vs if kk == k for w in v]
            for span in dict.fromkeys(s for w in ws for s in w[kind]):
                x = [w[kind][span] for w in ws if span in w[kind]]
                p50 = [a[2] for a in x]
                out(f"{name(k)} | {span} | {len(x)} | {st.median(p50):.2f} ({min(p50):.2f} .. {max(p50):.2f}) | "
                    f"{st.median(a[3] for a in x):.2f} | {max(a[4] for a in x):.2f}")
    return True


def probe_cost(lines, out=print):
    """The only figures there are with `cost` off: the pacing reports. On: a window's line inside the report's time and
    none missing between it and the last. Off: no window in the report's time, nor in the one before and the two after
    (the probe is on for 20 s before its first line). The rest is left out."""
    reps, seen = [], []
    for line in lines:
        m = re.search(r"HXC (\d+) frame: arm (\S+) model \S+ size \S+ stamps (\d) skip \d stats (\d) menu (\d)", line)
        if m:
            seen.append(m.groups())
            continue
        m = re.search(r"15 s pacing: real ([\d.]+) fps .* by the game's (\d+) flips\) .* limiter ([\d.]+) fps", line)
        if m:
            reps.append(dict(fps=float(m[1]), lim=float(m[3]), hxc=seen, size="", ins=0))
            seen = []
            continue
        m = re.search(r"15 s: chain .*? render (\S+) output (\S+) \| applies \d+, inserted (\d+), .*?history resets (\d+)", line)
        if m and reps:
            reps[-1].update(size=f"{m[1]}->{m[2]}", ins=int(m[3]), resets=int(m[4]))
    vs = []
    for i, r in enumerate(reps):
        none = lambda j: j >= len(reps) and not seen or 0 <= j < len(reps) and not reps[j]["hxc"]
        state = None
        if len(r["hxc"]) and i and reps[i - 1]["hxc"] and all(h[1:] == ("taa", "0", "0", "0") for h in r["hxc"]):
            state = "on"
        elif not r["hxc"] and (i == 0 or none(i - 1)) and none(i + 1) and none(i + 2):
            state = "off"
        good = state and r["fps"] > 0 and not r["ins"] and not r.get("resets") and r["fps"] < .99 * r["lim"] and r["size"]
        if state and (not vs or vs[-1][0] != (state, r["size"])):
            vs.append(((state, r["size"]), []))
        if good:
            vs[-1][1].append(dict(ms=1000 / r["fps"]))
    if not any(v and k[0] == "on" for k, v in vs) or not any(v and k[0] == "off" for k, v in vs):
        out("the probe's cost is not known from this log: it needs GAME TAA reports with `cost` on and with it off")
        return False
    for k, v in vs:
        if v:
            out(f"cost {k[0]} {k[1]} | {len(v)} reports | {med(v, lambda w: w['ms']):.3f} ms")
    for k in dict.fromkeys(k for k, v in vs if v and k[0] == "on"):
        d, sides = compare(vs, ("off", k[1]), k, lambda w: w["ms"])
        if d:
            out(f"probe on minus off, {k[1]} | {st.median(d):+.3f} ms | {min(d):+.3f} .. {max(d):+.3f} | {len(d)} | "
                f"{verdict(d, sides)}")
    return True


def self_test():
    n = 0

    def win(arm, mean, model="-", skip=1, stamps=0, **o):
        nonlocal n
        n += 1
        c = dict(flips=600, gpu=600, native=600, limited=0, applies=600, inserted=600 if arm == "on" else 0,
                 held=600 if arm == "hold" else 0, bypassed=600 if arm == "bypass" else 0,
                 skipped=600 if arm == "on" and skip else 0, resets=0, notready=0, stats=0, menu=0, gens=0)
        c.update(o)
        t = [f"12:00 HXC {n} frame: arm {arm} model {model} size 1280x720->3840x2160 stamps {stamps} skip {skip} stats "
             f"{c['stats']} menu {c['menu']} gens {c['gens']} s 15.00 | ms n 600 mean {mean:.3f} p50 {mean:.3f} p95 {mean + 1:.3f} p99 "
             f"{mean + 2:.3f} max 40.000 | gpuedge n 590 mean {mean:.3f} p50 {mean - .1:.3f} p95 {mean + 1:.3f} | flips "
             f"{c['flips']} gpu {c['gpu']} native {c['native']} limited {c['limited']} | applies {c['applies']} inserted "
             f"{c['inserted']} held {c['held']} bypassed {c['bypassed']} skipped {c['skipped']} resets {c['resets']} "
             f"notready {c['notready']} | tsc pair min 2 p50 3 ticks",
             f"12:00 HXC {n} cpu us n/min/p50/p90/max: pre 35/1.00/2.00/3.00/9.00 game 35/5.00/6.00/7.00/8.00 walk - "
             f"setflip 35/0.10/0.20/0.30/0.40"]
        if stamps:
            t.append(f"12:00 HXC {n} gpu us n/min/p50/p90/max: stamped 35/5700.00/5750.00/5800.00/5900.00 over "
                     f"35/-9.00/12.00/30.00/50.00")
        return t

    log = ["noise", "HXC broken"]
    hx, run = dict(model="hx"), dict(model="hx", skip=0)
    order = [("bypass", 0, {}), ("taa", .05, {})] * 4 + [("bypass", 0, {})]
    half = [("taa", .05, {}), ("hold", .15, hx), ("on", 6.15, run), ("on", 3.05, hx), ("on", 3.06, dict(hx, stamps=1))]
    order += (half + half[-2::-1]) * 2
    for i, (arm, off, kw) in enumerate(order):  # the scene drifts by 0.1 ms a visit, twice what the idle hook costs
        log += win(arm, 23 + .1 * i + off, **kw) + win(arm, 23 + .1 * i + off, **kw)
    good = n
    bad = [win("on", 99, model="hx", gpu=0, native=0), win("taa", 99, limited=300), win("taa", 99, resets=1),
           win("on", 99, model="hx", inserted=500), win("bypass", 99, bypassed=0), win("on", 99, model="hx", skipped=10),
           win("taa", 99, stats=1), win("hold", 99, model="hx", inserted=5), win("loading", 99, model="hx")]
    wins = parse(log + sum(bad, []))
    assert len(wins) == good + len(bad)
    assert all(why_not(w) is None for w in wins[:good]), [why_not(w) for w in wins[:good]]
    assert all(why_not(w) for w in wins[good:])
    w = wins[0]
    assert w["cpu"]["pre"] == [35, 1, 2, 3, 9] and "walk" not in w["cpu"] and w["cpu"]["setflip"][2] == .2
    assert next(x for x in wins if x["stamps"])["gpu"]["over"][1] == -9
    vs = visits(wins)
    size = "1280x720->3840x2160"
    f = lambda w: w["mean"]
    taa, byp = ("taa", "-", size, 0, 0, 0), ("bypass", "-", size, 0, 0, 0)
    hold, run = ("hold", "hx", size, 0, 0, 0), ("on", "hx", size, 0, 0, 0)
    d, _ = compare(vs, byp, taa, f)
    assert len(d) == 5 and all(abs(x - .05) < 1e-9 for x in d[:4]), d
    d, _ = compare(vs, hold, run, f)
    assert len(d) == 4 and verdict(d) == "resolved" and abs(st.median(d) - 6) < 1e-9, d
    assert verdict([.1, .1]).startswith("not") and verdict([.1, -.1, .2]).startswith("not")
    text = []
    report(wins, text.append)
    text = "\n".join(text)
    for s in ("idle hook: taa minus bypass", "CPU preparation: hold hx minus taa", "block, TAA kept: on hx TAA RUN",
              "net of the exchange: on hx TAA SKIP minus taa", "stamps' overhead: on hx TAA SKIP +stamps"):
        assert s in text, s
    log = sum((win("on", 27 + 4 * (i & 1), model="hx", gens=i & 1 or 9, gpu=0) for i in range(7)), [])
    text = []
    report(parse(log), text.append, fg=True)
    assert any("frame generation: on hx TAA SKIP FG x2 minus" in t and "+4.000" in t and "| resolved" in t for t in text), text
    assert all(why_not(w) for w in parse(log) if w["gens"] == 1)

    def told(lines, fn=report, **kw):
        t = []
        return fn(parse(lines) if fn is report else lines, t.append, **kw), "\n".join(t)

    # GPU times missing: the frame figures stand, the missing ones are said and never shown as zero
    cut = lambda ls, a, b: [re.sub(a, b, x) for x in ls]
    ab = sum((win("on", 27 + .5 * (i & 1), model="hx", stamps=i & 1) for i in range(7)), [])
    ok, t = told([x for x in ab if " gpu us " not in x])
    assert ok and "fewer than 10 stamped blocks in 1 of 1" in t and "+0.500" in t and "| resolved" in t, t
    ok, t = told(cut(ab, r"stamped 35", "stamped 4"))
    assert ok and "fewer than 10 stamped blocks" in t, t
    ok, t = told(cut(ab, r"gpuedge n 590 mean \S+ p50 \S+ p95 \S+", "gpuedge n 0 mean 0.000 p50 0.000 p95 0.000"))
    assert ok and "no GPU edge in 1 of 1" in t and "| 0.000" not in t, t
    ok, t = told([ab[0][:ab[0].index(" | applies")]] + ab[1:2])
    assert not ok and "line cut short" in t and "no usable window" in t, t
    # references: the same arm against itself gives nothing, and a drift alone never counts as a cost
    same = [(("a", i & 1), [dict(mean=23 + (.01 if i % 4 in (1, 2) else 0))]) for i in range(12)]
    assert verdict(*compare(same, ("a", 0), ("a", 1), f)).startswith("not")
    drift = [(("a", i % 3), [dict(mean=23 + .1 * i)]) for i in range(12)]
    assert verdict(*compare(drift, ("a", 0), ("a", 1), f)).startswith("not resolved (the other arm")
    gap = [(("a", 0), [dict(mean=1)]), (("a", 1), [dict(mean=9)]), (("a", 2), []), (("a", 0), [dict(mean=5)])]
    assert compare(gap, ("a", 0), ("a", 1), f) == ([8], {-1})
    # a stretch with `cost` off: what ran before it is no neighbour of what comes after, however it drifted meanwhile
    quiet = ["15 s pacing: real 42.50 fps"] * 6
    far = parse(win("taa", 30) + quiet + win("taa", 29) + quiet + sum((win("taa" if i & 1 else "bypass", 23) for i in range(9)), []))
    assert compare(visits(far), byp, taa, f) == ([0] * 4, {-1, 1}), compare(visits(far), byp, taa, f)
    # the probe off, or a log with nothing of it
    for lines in ([], ["15 s pacing: real 42.50 fps"], ["HXC cost switch"]):
        ok, t = told(lines)
        assert not ok and "`cost` was off" in t, t

    def pacing(on, ms, arm="taa", **o):
        line = [x for x in win(arm, ms, **o) if "frame:" in x] if on else []
        return line + [f"15 s pacing: real {1000 / ms:.2f} fps (640 applies in 15.10 s; 42.00 by the game's 640 flips) | mode "
                       "UNLOCK 60HZ | game frame rate 0 (0 = free) | limiter 59.94 fps (1 vblank a frame)",
                       "15 s: chain - (none) render 1280x720 output 3840x2160 | applies 640, inserted 0, skipped: not ready 0"
                       " | history resets 0, gaps bridged 0"]

    phases = [(i & 1, 23.5 + .02 * i + .2 * (i & 1)) for i in range(7)]
    log = sum((pacing(on, ms) for on, ms in phases for _ in range(6)), [])
    ok, t = told(log, probe_cost)
    assert ok and re.search(r"\+0\.(19|20|21)\d ms .* \| 3 \| resolved", t), t
    flat = sum((pacing(i & 1, 23.5 + (.03 if i in (1, 4) else 0)) for i in range(7) for _ in range(6)), [])
    ok, t = told(flat, probe_cost)
    assert ok and "not resolved" in t, t
    for lines in (sum((pacing(0, 23.5) for _ in range(9)), []), sum((pacing(1, 23.5) for _ in range(9)), []), []):
        ok, t = told(lines, probe_cost)
        assert not ok and "not known" in t, t
    # the lines as the module's own source writes them
    src = Path(__file__).with_name("hx_cost_log.inc")
    if src.exists():
        c = src.read_text(encoding="utf-8")
        a = c.index('"HXC %u frame:')
        fmt = "".join(re.findall(r'"([^"]*)"', c[a:c.index("F4L(", a)]))
        texts = iter(["taa", "-"])
        real = re.sub(r"%(?:\.\d)?(?:llu|[usdf])", lambda m: next(texts) if m[0] == "%s" else
                      "1.500" if m[0][-1] == "f" else "7", fmt)
        w = parse([real])[0]
        assert all(w[k] is not None for k in NEEDED) and w["edge"] == 1.5 and (w["arm"], w["model"]) == ("taa", "-"), w
    print("cost_table: self-test passed")


if __name__ == "__main__":
    sys.stdout.reconfigure(encoding="utf-8")
    if sys.argv[1:] == ["--self-test"]:
        self_test()
    elif len(sys.argv) == 2 or len(sys.argv) == 3 and sys.argv[1] in ("--fg", "--probe"):
        raw = Path(sys.argv[-1]).read_bytes()
        text = raw.decode("utf-16" if raw[:2] == b"\xff\xfe" else "utf-8", "replace").splitlines()
        sys.exit(0 if (probe_cost(text) if sys.argv[1] == "--probe" else report(parse(text), fg=len(sys.argv) == 3)) else 1)
    else:
        sys.exit(__doc__)
