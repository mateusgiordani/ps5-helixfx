#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""capture_all_upscalers.py - lossless F4v scanouts + 15 s GPU / FPS / VRAM stats of every upscaler, Frame Gen OFF.

Contracts: HelixFX v1.4.5 (v145-reset-safety). All console access is checked (ps5_harness_common.CheckedFtp): a failed
listing or an unverified change stops the run BEFORE further writes; every change is journalled (OUT/journal.json)
with the exact state before it, and undone in the finally: block newest first - also on Ctrl-C / Ctrl-Break, on
errors, and by the stress harness when this process was killed. Edge triggers (shot-real, compare-go, tr-spawn, the
pad file) must be absent before they are made; one that is already there is someone's unread request: the run is
refused, nothing is deleted or replayed.

Per mode (00-10, 12-17, then 00 again as the bookend; 11 Native K 4K only with --native-4k-launch):
  1. the mode's switches as the menu writes them (additions first, then removals: fewer odd intermediate states)
  2. live: two fresh status lines in a row (seq moving) with ups= rin= rout= exactly the mode's, ul=0, fg=0, no f4-fg
     switch; the exact chain READY (or a fresh "15 s: chain X (ready)" with applies) for neural modes; a Hybrid finish
     must be the one asked (its "picked" / applied line) - a fallback to EASU fails the mode instead of scoring it
  3. a 15 s stats window (the mode is re-checked on every sample)
  4. one F4v shot (/data/ps5-fg-shot-real): the manifest must say bytes=33423360 tile=64KB_R_X w=3840 h=2160,
     kind=real menu=0 stats=0 banner=0 (clean=1 with --clean-shot), the file named in ps5-shot-last.txt, a capture
     line, done=1 images=1 failed=0, and the raw must be 33,423,360 bytes - else the shot is INVALID (kept on disk,
     ok=false in run.json, never scored)
The Bilinear finish has its own keys 37 (K Hybrid 720p), 38 (K Hybrid 1080p), 39 (E FAST 720p) and 40 (E FAST 1080p),
by --modes only: the older keys keep their numbers. Its switches are cleared for every other mode, as every finish's.

CR-SHARP is not in the default set: 41 / 42 (K HYBRID 720p / 1080p) and 43 / 44 (E FAST to 4K) by --modes.
Modes whose packs are missing are skipped with the reason (K 720 / 1080 pairs incl. w32, model-e, the external FSR4
packs unless --fsr4-builtin, ls1.pack for the LS1 finish).

v1.4.5 options (--burrito and --freeze-time need the Trainer: HelixFX v1.4.8, or a v1.4.9 Full build made with SLIM=0.
A v1.4.9 Slim build has no Trainer, so there both fail before any shot; the other options work on both):
  --burrito      the Trainer must be live (script tick on, mode story, state ON LIVE); /data/ps5-fg-tr-vehicle (a file)
                 = "burrito\\n", then the FILE /data/ps5-fg-tr-spawn = "1\\n" (absent before); waits for "spawn:
                 BURRITO by ...", "done" and the timed height line ("N ms after the call: height"); "not seen within",
                 "dropped after 30 s" or a refusal fail
  --freeze-time  /data/ps5-fg-tr-freeze; requires "freeze: byte N -> 1" (or that line for a freeze already held)
  --clean-shot   /data/ps5-fg-shot-clean for the set; every manifest must say clean=1
  --test-f4k     before the set: the menu re-read (closed -> open -> closed through testpad, so the menu's cached
                 Frame gen row is OFF), then one /data/ps5-fg-compare-go; the fresh set=upscalers manifest must end
                 done=1 failed=0 images=N with N real image lines, no "step ... failed=" lines; fg stays 0 throughout
  --native-4k-launch  only for a session LAUNCHED with /data/ps5-fg-hxk-native-4k and the 720 -> 2160 pack (the stress
                 harness's --native-4k-launch makes one): modes 00 and 11, chain exactly HXK_720_2160

usage:
  python capture_all_upscalers.py --out DIR [--host IP] [--modes 00,05,..] [--settle 6] [--dry-run]
                                  [--burrito] [--freeze-time] [--clean-shot] [--test-f4k] [--native-4k-launch]
  python capture_all_upscalers.py --self-test
then:  python analyze_upscalers.py DIR --out DIR/analysis --roi badge:x,y,w,h
"""
import argparse
import contextlib
import json
import re
import signal
import sys
import threading
import time
from pathlib import Path

from ps5_harness_common import (CheckedFtp, Journal, LogTail, Pad, FtpError, PendingTrigger, kv,
                                pack_inventory, F4_LOG, TRAINER_LOG, STATUS, PAD_FILE, SW, state_json,
                                SHORTCUTS, menu_snapshot)

REPO = Path(__file__).resolve().parents[2]
SHOT_LAST = "/data/ps5-framegen-logs/ps5-shot-last.txt"
SW_SHOT = SW + "shot-real"
TR_VEHICLE = SW + "tr-vehicle"  # a FILE: the Spawn row's pick (trainer.inc TR_VEHICLE_FILE)
SW_SPAWN = SW + "tr-spawn"      # a FILE: unlinked by the Trainer when it takes the request (tr_spawn_edge)
SW_FREEZE = SW + "tr-freeze"    # a folder level
SW_CLEAN = SW + "shot-clean"    # a folder level
COMPARE_GO = SW + "compare-go"  # a folder, rising edge, never removed by the module
COMPARE_DIR = "/data/ps5-fg-compare"
RAW_BYTES = 33423360

UPS = ["upscaler-taa", "upscaler-fsr4", "upscaler-fsr4full", "upscaler-helixsr", "upscaler-helixsr-fast", "upscaler-helixsr-k",
       "upscaler-helixsr-k-hybrid"]
SIZE = ["render-720", "render-1080", "output-4k"]
FIN = ["hxk-finish-cr-sharp", "hxk-finish-easu", "hxk-finish-lanczos", "hxk-finish-catmull", "hxk-finish-jinc", "hxk-finish-bilinear", "hxk-ls1"]
FAST_FIN = ["hx-fast-finish-cr-sharp", "hx-fast-finish-lanczos", "hx-fast-finish-jinc", "hx-fast-finish-bilinear", "hx-fast-finish-easu",
            "hx-fast-ls1"]  # none: Catmull-Rom
WRITABLE = UPS + SIZE + FIN + ["hxk-cr-sharp"] + FAST_FIN  # hxk-native-4k is read at launch only: never switched here; upscale-keep left alone
FIN_LOG = {"easu": "EASU", "lanczos2ar": "Lanczos2-AR", "catmullrom": "Catmull-Rom", "jinc2ar": "Jinc2-AR", "ls1": "LS1",
           "bilinear": "Bilinear", "crsharp": "CR-SHARP"}
FINISH = {"easu": "hxk-finish-easu", "lanczos2ar": "hxk-finish-lanczos", "catmullrom": "hxk-finish-catmull",
          "jinc2ar": "hxk-finish-jinc", "ls1": "hxk-ls1", "bilinear": "hxk-finish-bilinear",
          "crsharp": "hxk-finish-cr-sharp"}
FAST_FINISH = {"catmullrom": None, "lanczos2ar": "hx-fast-finish-lanczos", "jinc2ar": "hx-fast-finish-jinc",
               "easu": "hx-fast-finish-easu", "ls1": "hx-fast-ls1", "bilinear": "hx-fast-finish-bilinear",
               "crsharp": "hx-fast-finish-cr-sharp"}
# Preserve the original five-mode groups. Bilinear and CR-SHARP have explicit keys 37 through 44.
FIN_KEYS = ("easu", "lanczos2ar", "catmullrom", "jinc2ar", "ls1")
FAST_FIN_KEYS = ("catmullrom", "lanczos2ar", "jinc2ar", "easu", "ls1")
FIN_FALLBACK = re.compile(r"(?:(?:K Hybrid|E FAST) finish: (?:LS1 not used|LS1 asked, [^\n]* - (?:EASU|Catmull-Rom)|"
                          r"LS1 picked, no )|1440p to 4K finish: (?P<filter>\S+) did not compile - "
                          r"(?:EASU|Catmull-Rom) in its place)[^\n]*")


def finish_fallback(log, chain, finish):
    """why the running chain cannot draw this finish, or None. A chain compiles every filter before its READY line,
    whatever is picked, and a later live pick is logged as picked all the same: so its own build's lines count, for the
    asked filter only (hx_finish.inc hx_finish_compile / hx_finish_kind)"""
    start, build = 0, ""
    for r in re.finditer(r"^.*?chain (\S+)[^:\n]*: READY", log, re.M):
        if r.group(1) == chain:
            build = log[start:r.start()]
        start = r.end()
    pipeline = "catmullrom" if finish == "bilinear" else finish
    return next((m.group(0) for m in FIN_FALLBACK.finditer(build) if m.group("filter") == FIN_LOG[pipeline]), None)


RE_SPAWN_BY = re.compile(r"^spawn: burrito by /data/ps5-fg-tr-spawn", re.M | re.I)
RE_SPAWN_DONE = re.compile(r"^spawn: BURRITO done", re.M)
RE_SPAWN_SETTLED = re.compile(r"^spawn: BURRITO (\d+) ms after the call: height [-\d.]+[^\n]*", re.M)
RE_SPAWN_FAIL = re.compile(r"^spawn: (BURRITO not seen within[^\n]*|/data/ps5-fg-tr-spawn dropped after 30 s[^\n]*|"
                           r"not a vehicle model[^\n]*|model did not load[^\n]*|BURRITO stopped before[^\n]*|"
                           r"caller did not run[^\n]*|busy[^\n]*|the game's vehicle function was not found[^\n]*|"
                           r"taken back[^\n]*)", re.M)


def mode(key, label, ups, render=None, out4k=False, finish=None, native4k=False, chain=None, needs=(), rin=None):
    on = set()
    if ups != "off":
        on.add("upscaler-taa")
        if ups != "taa":
            on.add("upscaler-" + ups)
    if render:
        on.add("render-" + render)
    if out4k:
        on.add("output-4k")
    switch = finish and (FAST_FINISH if ups == "helixsr-fast" else FINISH)[finish]
    if switch:
        on.add(switch)
    status_ups = {"off": "off", "taa": "taa", "fsr4": "fsr4", "fsr4full": "fsr4full", "helixsr": "helixsr",
                  "helixsr-fast": "helixsr_fast",
                  "helixsr-k": "helixsr_k", "helixsr-k-hybrid": "helixsr_k_hybrid"}[ups]
    rin = rin or {"720": "1280x720", "1080": "1920x1080", None: None}[render]
    needs = list(needs) + (["ls1"] if finish == "ls1" else [])
    return {"key": key, "label": label, "on": sorted(on), "ups": status_ups, "rin": rin,
            "rout": "3840x2160" if out4k else "2560x1440", "chain": chain, "finish": finish, "out4k": out4k,
            "native4k": native4k, "needs": needs}


MODES = [
    mode("00_rockstar_native", "ROCKSTAR NATIVE (1440p TAA + game CR5 -> 4K)", "off", rin="2560x1440"),
    mode("01_game_taa_720", "GAME TAA 720p -> 1440p", "taa", "720"),
    mode("02_fsr4_lite_720", "FSR4 Lite 720p -> 1440p", "fsr4", "720", chain=r"S3_\w+", needs=["fsr4_lite"]),
    mode("03_fsr4_full_720", "FSR4 Full 720p -> 1440p", "fsr4full", "720", chain=r"P5h_\w+", needs=["fsr4_full"]),
    mode("04_helixsr_e_720", "HELIXSR E 720p -> 1440p", "helixsr", "720", chain=r"HX_1440p", needs=["e720"]),
    mode("05_helixsr_k_720", "HELIXSR K 720p -> 1440p", "helixsr-k", "720", chain=r"HXK_1440p", needs=["k720"]),
] + [mode(f"{6 + i:02d}_k_hybrid_720_{f}", f"K HYBRID 720p -> 1440p -> 4K, {f}", "helixsr-k-hybrid", "720", True, f,
          chain=r"HXK_HYBRID", needs=["k720"]) for i, f in enumerate(FIN_KEYS)] + [
    mode("11_native_k_4k_720", "Native K 720p -> 4K (launch-only diagnostic)", "helixsr-k", "720", True, native4k=True,
         chain=r"HXK_720_2160", needs=["k720_2160"]),
] + [mode(f"{12 + i:02d}_k_hybrid_1080_{f}", f"K HYBRID 1080p -> 1440p -> 4K, {f}", "helixsr-k-hybrid", "1080", True,
          f, chain=r"HXK_HYBRID_1080", needs=["k1080"]) for i, f in enumerate(FIN_KEYS)] + [
    mode("17_helixsr_k_1080", "HELIXSR K 1080p -> 1440p", "helixsr-k", "1080", chain=r"HXK_1080_1440", needs=["k1080"]),
]
EXTRA_MODES = [
    mode("18_fsr4_lite_1080_1440", "FSR4 Lite 1080p -> 1440p", "fsr4", "1080", chain=r"S3_stuq", needs=["fsr4_lite"]),
    mode("19_fsr4_full_1080_1440", "FSR4 Full 1080p -> 1440p", "fsr4full", "1080", chain=r"P5h_q", needs=["fsr4_full"]),
    mode("20_helixsr_e_1080_1440", "HELIXSR E 1080p -> 1440p", "helixsr", "1080", chain=r"HX_1440q", needs=["e1080"]),
    mode("21_fsr4_lite_1080_4k", "FSR4 Lite 1080p -> 4K", "fsr4", "1080", True, chain=r"S3_stu4", needs=["fsr4_lite"]),
    mode("22_fsr4_full_1080_4k", "FSR4 Full 1080p -> 4K", "fsr4full", "1080", True, chain=r"P5h_4", needs=["fsr4_full"]),
    mode("23_helixsr_e_1080_4k", "HELIXSR E 1080p -> 4K", "helixsr", "1080", True, chain=r"HX_4k1080", needs=["e4k1080"]),
    mode("24_helixsr_e_720_4k", "HELIXSR E 720p -> 4K", "helixsr", "720", True, chain=r"HX_4k720", needs=["e4k720"]),
    mode("25_e_fast_720_1440", "E FAST 720p -> 1440p (HELIXSR E's own blocks)", "helixsr-fast", "720", chain=r"HXF_1440p",
         needs=["e720"]),
    mode("26_e_fast_1080_1440", "E FAST 1080p -> 1440p (HELIXSR E's own blocks)", "helixsr-fast", "1080",
         chain=r"HXF_1440q", needs=["e1080"]),
] + [mode(f"{27 + i:02d}_e_fast_720_4k_{f}", f"E FAST 720p -> 1440p -> 4K, {f}", "helixsr-fast", "720", True, f,
          chain=r"HXF_4k720", needs=["e720"]) for i, f in enumerate(FAST_FIN_KEYS)] + [
    mode(f"{32 + i:02d}_e_fast_1080_4k_{f}", f"E FAST 1080p -> 1440p -> 4K, {f}", "helixsr-fast", "1080", True, f,
         chain=r"HXF_4k1080", needs=["e1080"]) for i, f in enumerate(FAST_FIN_KEYS)] + [
    mode("37_k_hybrid_720_bilinear", "K HYBRID 720p -> 1440p -> 4K, bilinear", "helixsr-k-hybrid", "720", True, "bilinear",
         chain=r"HXK_HYBRID", needs=["k720"]),
    mode("38_k_hybrid_1080_bilinear", "K HYBRID 1080p -> 1440p -> 4K, bilinear", "helixsr-k-hybrid", "1080", True,
         "bilinear", chain=r"HXK_HYBRID_1080", needs=["k1080"]),
    mode("39_e_fast_720_4k_bilinear", "E FAST 720p -> 1440p -> 4K, bilinear", "helixsr-fast", "720", True, "bilinear",
         chain=r"HXF_4k720", needs=["e720"]),
    mode("40_e_fast_1080_4k_bilinear", "E FAST 1080p -> 1440p -> 4K, bilinear", "helixsr-fast", "1080", True, "bilinear",
         chain=r"HXF_4k1080", needs=["e1080"]),
    mode("41_k_hybrid_720_crsharp", "K HYBRID 720p -> 1440p -> 4K, crsharp", "helixsr-k-hybrid", "720", True, "crsharp",
         chain=r"HXK_HYBRID", needs=["k720"]),
    mode("42_k_hybrid_1080_crsharp", "K HYBRID 1080p -> 1440p -> 4K, crsharp", "helixsr-k-hybrid", "1080", True,
         "crsharp", chain=r"HXK_HYBRID_1080", needs=["k1080"]),
    mode("43_e_fast_720_4k_crsharp", "E FAST 720p -> 1440p -> 4K, crsharp", "helixsr-fast", "720", True, "crsharp",
         chain=r"HXF_4k720", needs=["e720"]),
    mode("44_e_fast_1080_4k_crsharp", "E FAST 1080p -> 1440p -> 4K, crsharp", "helixsr-fast", "1080", True, "crsharp",
         chain=r"HXF_4k1080", needs=["e1080"]),
]
ALL_MODES = MODES + EXTRA_MODES
ORDINARY = [m for m in MODES if not m["native4k"]]
NATIVE_SET = [m for m in MODES if m["key"].startswith(("00_", "11_"))]


def select_modes(spec, native=False):
    pool = NATIVE_SET if native else [m for m in ALL_MODES if not m["native4k"]]
    if spec in (None, "", "all"):
        return list(NATIVE_SET if native else ORDINARY)
    want = [p.strip() for p in spec.split(",") if p.strip()]
    bad = [p for p in want if not re.fullmatch(r"\d\d", p) and not any(m["key"] == p for m in ALL_MODES)]
    if bad:
        raise ValueError(f"--modes takes two-digit keys or full keys: {bad}")
    if not native and any(p == "11" or p.startswith("11_") for p in want):
        raise ValueError("mode 11 (Native K 4K) is launch-only: use --native-4k-launch on a session launched for it")
    return [m for m in pool if m["key"][:2] in want or m["key"] in want]


class Refused(Exception):
    """refused before anything was written"""


class Runner:
    def __init__(self, ftp_factory, out, settle=6.0, switch_timeout=60.0, reset_timeout=90.0, sleep=time.sleep,
                 clock=time.time, log=print, burrito=False, freeze=False, clean=False, test_f4k=False,
                 trainer_timeout=45.0, f4k_timeout=600.0, f4k_grace=120.0, fsr4_builtin=False, native_launch=False):
        self.out, self.settle = Path(out), settle
        self.switch_timeout, self.reset_timeout = switch_timeout, reset_timeout
        self.sleep, self.clock, self.say = sleep, clock, log
        self.ftp = CheckedFtp(ftp_factory, say=log, sleep=sleep)
        self.opts = {"burrito": burrito, "freeze": freeze, "clean": clean, "test_f4k": test_f4k,
                     "native_launch": native_launch, "fsr4_builtin": fsr4_builtin}
        self.trainer_timeout, self.f4k_timeout, self.f4k_grace = trainer_timeout, f4k_timeout, f4k_grace
        self.journal = None
        self.f4k_running = None
        self.run = {"started": time.strftime("%Y-%m-%d %H:%M:%S"), "shots": [], "skipped": [], "bookends": [],
                    "errors": [], "options": dict(self.opts), "journal": "journal.json"}

    # ---------------------------------------------------------------- reads
    def status(self):
        try:
            return kv(self.ftp.read(STATUS).decode("utf-8", "replace").strip())
        except FtpError:
            return {}

    def fresh_status(self, gap=1.2):
        a = self.status()
        self.sleep(gap)
        b = self.status()
        return b if a.get("seq") and b.get("seq") and a["seq"] != b["seq"] else None

    def save(self):
        with contextlib.suppress(OSError):
            (self.out / "run.json").write_text(json.dumps(self.run, indent=1), encoding="utf-8")

    # ---------------------------------------------------------------- preflight (no writes)
    def preflight(self):
        try:
            dirs, files = self.ftp.switches()
        except FtpError as e:
            raise Refused(f"/data cannot be listed ({e}): the owner's switches are unknown - nothing written")
        st = self.fresh_status()
        if not st:
            raise Refused("no fresh /data/ps5-fg-status.txt (seq not moving) - is the game running with the module?")
        if st.get("hdr") == "1":
            raise Refused("HDR capture unsupported, switch to SDR")
        if (dirs | files) & (SHORTCUTS | {"nofxown"}):
            raise Refused("non-default shortcut or nofxown present")
        if st.get("fg") != "0" or st.get("gens") not in ("0", None):
            raise Refused(f"Frame gen is running (fg={st.get('fg')} gens={st.get('gens')}) - turn it OFF first")
        if "f4-fg" in dirs:
            raise Refused("/data/ps5-fg-f4-fg is there: Frame gen is asked (fg=0 can be a generated count of 0) - OFF "
                          "first")
        pending = [n for n in ("shot", "shot-gen", "shot-real", "compare-go") if n in dirs or n in files]
        if "tr-spawn" in dirs:
            pending.append("tr-spawn (a FOLDER: the Trainer can never take it - an old harness made it; remove by hand)")
        elif "tr-spawn" in files:
            pending.append("tr-spawn")
        if self.ftp.kind(PAD_FILE) is not None:
            pending.append("ps5-fg-pad.txt")
        if pending:
            raise Refused("unread triggers are there - not replaced, not removed: " + ", ".join(pending))
        if self.ftp.kind(TR_VEHICLE) == "dir":
            raise Refused("/data/ps5-fg-tr-vehicle is a folder (it is a file) - left alone")
        warn = []
        if "stats" in dirs and not self.opts["clean"]:
            warn.append("the stats overlay switch is ON: it is drawn into every F4v shot (shots will be INVALID) - "
                        "turn Overlay OFF or use --clean-shot")
        self.inv = pack_inventory(self.ftp)
        for w in warn:
            self.say("WARNING: " + w)
        self.run["preflight"] = {"status": st, "switches": sorted(dirs), "files": sorted(files), "warnings": warn,
                                 "packs": self.inv}
        tracked = [SW + n for n in WRITABLE] + [SW_FREEZE, SW_CLEAN, SW_SPAWN, COMPARE_GO, SW_SHOT, TR_VEHICLE]
        self.run["before"] = {p: state_json(self.ftp.read_state(p)) for p in tracked}
        self.save()
        return dirs

    def schedule(self, modes):
        out = []
        for m in modes:
            miss = [n for n in m["needs"] if not self.inv.get(n) and not (n.startswith("fsr4") and
                                                                          self.opts["fsr4_builtin"])]
            if miss:
                self.run["skipped"].append({"key": m["key"], "why": "missing pack: " + ", ".join(miss)})
                self.say(f"skip {m['key']}: missing {', '.join(miss)}")
            else:
                out.append(m)
        if self.opts["native_launch"]:
            dirs, _ = self.ftp.switches()
            if "hxk-native-4k" not in dirs or not self.inv.get("k720_2160"):
                raise Refused("--native-4k-launch: /data/ps5-fg-hxk-native-4k and the 720 -> 2160 pack must have been "
                              "there at this session's launch (it is read only then)")
        return out

    # ---------------------------------------------------------------- the Trainer
    def trainer_ready(self):
        if self.ftp.size(TRAINER_LOG) is None:
            return False, ("no ps5-trainer.txt: the Trainer did not start (is /data/ps5-fg-trainer on at the launch? "
                           "A v1.4.9 Slim build has none)")
        text = self.ftp.read(TRAINER_LOG).decode("utf-8", "replace")
        tick = re.findall(r"script tick (switched on|off)", text)
        modes = re.findall(r"^trainer: mode [^\n]*-> ([^\n]+)", text, re.M)
        states = re.findall(r"^trainer: state ([^\n]+)", text, re.M)
        if not tick or tick[-1] != "switched on":
            return False, "the Trainer's script tick is off (/data/ps5-fg-trainer was not there at the launch)"
        if not modes or modes[-1].strip() != "story":
            return False, f"the game is not in story mode (last mode: {modes[-1].strip() if modes else 'none yet'})"
        if not states or states[-1].strip() != "ON LIVE":
            return False, f"the Trainer is not live (state {states[-1].strip() if states else 'none yet'})"
        return True, "script tick on, story, ON LIVE"

    def setup_freeze(self):
        ok, why = self.trainer_ready()
        if not ok:
            raise RuntimeError(f"--freeze-time: {why}")
        tail = LogTail(self.ftp, TRAINER_LOG)
        if self.ftp.kind(SW_FREEZE) == "dir":
            text = self.ftp.read(TRAINER_LOG).decode("utf-8", "replace")
            held = [m.start() for m in re.finditer(r"^freeze: held by", text, re.M)]
            app = [m for m in re.finditer(r"^freeze: (byte \d+ -> 1|not now[^\n]*|byte \d+ -> \d+)", text, re.M)]
            if held and app and app[-1].start() > held[-1] and re.fullmatch(r"byte \d+ -> 1", app[-1].group(1)):
                self.run["freeze"] = {"ok": True, "line": app[-1].group(0), "prior": True}
                return
            raise RuntimeError("--freeze-time: /data/ps5-fg-tr-freeze is there but the Trainer never said it applied "
                               "the freeze (no 'freeze: byte N -> 1' after 'held')")
        self.journal.switch("tr-freeze", True, why="--freeze-time")
        t0 = self.clock()
        while self.clock() - t0 < 8.0:
            self.sleep(0.5)
            tail.poll()
            m = re.search(r"^freeze: (byte \d+ -> 1|not now \([^)]*\))", tail.text, re.M)
            if m:
                if m.group(1).startswith("not now"):
                    raise RuntimeError(f"--freeze-time: the Trainer said freeze: {m.group(1)}")
                self.run["freeze"] = {"ok": True, "line": m.group(0)}
                self.say("    freeze-time: " + m.group(0))
                return
        raise RuntimeError("--freeze-time: no 'freeze: byte N -> 1' in 8 s - the freeze is not applied (silence is not "
                           f"success; trainer lines: {tail.text.strip()[-200:]!r})")

    def setup_burrito(self):
        ok, why = self.trainer_ready()
        if not ok:
            raise RuntimeError(f"--burrito: {why}")
        tail = LogTail(self.ftp, TRAINER_LOG)
        self.journal.change(TR_VEHICLE, ("file", b"burrito\n"), why="--burrito: the Spawn pick")
        self.journal.change(SW_SPAWN, ("file", b"1\n"), purpose="trigger", why="--burrito")
        self.say("    burrito: tr-vehicle = burrito, the file tr-spawn made - waiting for the Trainer")
        t0 = self.clock()
        while self.clock() - t0 < self.trainer_timeout:
            self.sleep(1.0)
            tail.poll()
            t = tail.text
            bad = RE_SPAWN_FAIL.search(t)
            if bad:
                raise RuntimeError(f"--burrito: {bad.group(0).strip()} (spawn lines: "
                                   f"{' | '.join(l for l in t.splitlines() if l.startswith('spawn:'))[-400:]})")
            settled = RE_SPAWN_SETTLED.search(t)
            if settled and RE_SPAWN_BY.search(t) and RE_SPAWN_DONE.search(t):
                self.sleep(2.0)
                self.run["burrito"] = {"ok": True, "settled": True, "line": settled.group(0),
                                       "lines": [l for l in t.splitlines() if l.startswith("spawn:")][-8:]}
                self.say("    burrito: " + settled.group(0))
                return
        taken = bool(RE_SPAWN_BY.search(tail.text))
        raise TimeoutError(f"--burrito: no settled BURRITO in {self.trainer_timeout:.0f} s (trigger "
                           f"{'taken' if taken else 'NOT taken'}; spawn lines: "
                           f"{' | '.join(l for l in tail.text.splitlines() if l.startswith('spawn:'))[-400:]!r})")

    # ---------------------------------------------------------------- F4k at FG OFF
    def test_f4k(self):
        pad = Pad(self.ftp, self.sleep, self.clock, self.say, self.journal)
        if not pad.on:
            raise RuntimeError("--test-f4k: the menu must re-read its rows first and that needs testpad (no 'pad: test "
                               "commands on' this session) - without it a cached Frame gen row can turn FG back on")
        if self.ftp.kind(SW + "f4-fg") is not None or self.status().get("fg") != "0":
            raise RuntimeError("--test-f4k: Frame gen is on or asked")
        pad.resync()
        before = {n for n, (d, _) in self.ftp.entries(COMPARE_DIR, missing_ok=True).items() if d}
        self.journal.begin_menu()
        self.journal.change(COMPARE_GO, ("dir",), purpose="trigger", why="--test-f4k")
        self.f4k_running = {"before": before, "t0": self.clock(), "stamp": None}
        self.say(f"    test-f4k: menu re-read, compare-go made at FG OFF - up to {self.f4k_timeout:.0f} s")
        text, fg_seen = self.wait_f4k(self.f4k_timeout)
        if text is None:
            raise TimeoutError(f"--test-f4k: no done= line in {self.f4k_timeout:.0f} s "
                               f"(folder {self.f4k_running['stamp'] or 'never made'})")
        self.retire(COMPARE_GO)
        res = self.check_f4k(text)
        res["menu_side_effects"] = self.undo_menu_writes()
        if fg_seen:
            res["ok"] = False
            res["problems"].append(f"Frame gen came on during the set: {fg_seen}")
        self.run["test_f4k"] = res
        self.say(f"    test-f4k: {'OK' if res['ok'] else 'FAILED'} {res}")
        if not res["ok"]:
            raise RuntimeError(f"--test-f4k: {res['problems']}")

    def wait_f4k(self, limit):
        k, t0, fg_seen = self.f4k_running, self.clock(), None
        while self.clock() - t0 < limit:
            self.sleep(5.0)
            st = self.status()
            if (st.get("fg") not in ("0", None) or self.ftp.kind(SW + "f4-fg") is not None) and not fg_seen:
                fg_seen = f"status fg={st.get('fg')}, f4-fg {self.ftp.kind(SW + 'f4-fg') or 'absent'}"
            if k["stamp"] is None:
                for n in sorted(n for n, (d, _) in self.ftp.entries(COMPARE_DIR, missing_ok=True).items()
                                if d and n not in k["before"] and not n.endswith(("-shot", "-fg"))):
                    mf = f"{COMPARE_DIR}/{n}/manifest.txt"
                    if self.ftp.size(mf) and "set=upscalers" in self.ftp.read(mf).decode("utf-8", "replace")[:400]:
                        k["stamp"] = n
            if k["stamp"]:
                text = self.ftp.read(f"{COMPARE_DIR}/{k['stamp']}/manifest.txt").decode("utf-8", "replace")
                if re.search(r"^done=", text, re.M):
                    (self.out / "f4k_sanity").mkdir(parents=True, exist_ok=True)
                    (self.out / "f4k_sanity" / f"{k['stamp']}-manifest.txt").write_text(text, encoding="utf-8")
                    return text, fg_seen
        return None, fg_seen

    def undo_menu_writes(self):
        start = len(self.journal.entries)
        self.journal.record_menu()
        self.f4k_running = None
        rep = self.journal.restore(start=start)
        if rep["failed"] or rep["kept_concurrent"]:
            raise FtpError(f"menu restore: {rep}")
        return rep["restored"]

    @staticmethod
    def check_f4k(text):
        lines = text.splitlines()
        head = kv(lines[0]) if lines else {}
        done = next((kv(l) for l in lines if l.startswith("done=")), {})
        imgs = [kv(l) for l in lines if l.startswith("img=")]
        real = [i for i in imgs if i.get("kind") == "real"]
        failed_steps = [l for l in lines if l.startswith("step ") and "failed=" in l]
        skipped = [l for l in lines if l.startswith("step ") and "skipped=" in l]
        probs = []
        if head.get("set") != "upscalers":
            probs.append(f"set={head.get('set')}")
        if done.get("done") != "1":
            probs.append("no done=1")
        if done.get("failed") != "0":
            probs.append(f"failed={done.get('failed')}")
        if not done.get("images", "").isdigit() or int(done["images"]) != len(real) or not real:
            probs.append(f"images={done.get('images')} but {len(real)} real image lines")
        if any(i.get("fg") not in ("0", None) for i in imgs):
            probs.append("an image line says fg=1")
        probs += failed_steps
        return {"ok": not probs, "images": len(imgs), "real": len(real), "failed_steps": failed_steps,
                "skipped_no_chain": skipped, "done": done, "problems": probs}

    def retire(self, path):
        """our own trigger: taken back if still unread (never made again)"""
        for e in reversed(self.journal.entries):
            if e["path"] == path and e["purpose"] == "trigger" and not e.get("reverted"):
                cur = self.ftp.read_state(path)
                if cur == e["after"]:
                    self.ftp.set_state(path, None)
                elif cur is not None:
                    e["excluded"] = True
                e["reverted"] = True
                self.journal._save()
                return

    # ---------------------------------------------------------------- one mode
    def apply(self, m):
        want = set(m["on"])
        dirs, files = self.ftp.switches()
        for n in [n for n in WRITABLE if n in want and n not in dirs] + [n for n in WRITABLE if n not in want and n in dirs]:
            if n in files:
                raise FtpError(f"/data/ps5-fg-{n} is a file - left alone")
            self.journal.switch(n, n in want, why=m["key"])

    def mode_ok(self, st, m):
        why = []
        for k in ("ups", "rin", "rout"):
            if m.get(k) and st.get(k) != m[k]:
                why.append(f"{k}={st.get(k)} (want {m[k]})")
        if st.get("ul", "0") != "0":
            why.append("ul=" + st.get("ul"))
        if st.get("fg") != "0":
            why.append("fg=" + str(st.get("fg")))
        return why

    def wait_live(self, m, f4tail, prev_finish):
        limit = self.reset_timeout if m.get("_reset") else self.switch_timeout
        t0, last_seq, good, chain, why = self.clock(), None, 0, None, ["no status"]
        pat_ready = re.compile(r"chain (" + m["chain"] + r")\b[^:\n]*: READY") if m["chain"] else None
        pat_15 = re.compile(r"15 s: chain (" + m["chain"] + r") \(ready[^)]*\) render (\S+) output (\S+) \| applies "
                            r"(\d+)") if m["chain"] else None
        n, builds = 0, None
        while self.clock() - t0 < limit:
            self.sleep(1.0)
            n += 1
            st = self.status()
            fresh = st.get("seq") and st.get("seq") != last_seq
            last_seq = st.get("seq")
            why = self.mode_ok(st, m) if fresh else ["status not moving"]
            if not why and n % 5 == 0 and self.ftp.kind(SW + "f4-fg") is not None:
                why = ["the f4-fg switch appeared"]
            if not why and pat_ready:
                f4tail.poll()
                t = f4tail.text
                mm = pat_ready.search(t)
                if not mm:
                    for x in pat_15.finditer(t):
                        if x.group(2) == m["rin"] and int(x.group(4)) > 0:
                            mm = x
                chain = mm.group(1) if mm else None
                if not chain:
                    why = ["chain not READY"]
                elif m["finish"]:
                    fb = next((x.group(0) for x in FIN_FALLBACK.finditer(t) if not x.group("filter")), None)
                    if not fb and builds != t.count(": READY"):  # the chain's build may be older than this mode: whole log
                        builds = t.count(": READY")
                        fb = finish_fallback(self.ftp.read(F4_LOG).decode("utf-8", "replace"), chain, m["finish"])
                    if fb:
                        raise RuntimeError(f"{m['key']}: finish fell back - {fb.strip()} (not scored)")
                    name = FIN_LOG[m["finish"]]
                    fast = m["ups"] == "helixsr_fast"
                    head = "E FAST finish: " if fast else "K Hybrid finish: "
                    base = "catmullrom" if fast else "easu"
                    need = m["finish"] != base or prev_finish != base
                    if need:
                        ok = (re.search(head + re.escape(name) + r" picked", t) or
                              (name == "LS1" and re.search(head + "LS1 Performance", t)) or
                              (name != "LS1" and re.search(head + re.escape(name) + r"\n", t)))
                        if name == "LS1" and not re.search(head + "LS1 Performance", t):
                            ok = None  # LS1 must be READY, not only picked
                        if not ok:
                            why = [f"finish {name} not confirmed"]
            good = good + 1 if not why else 0
            if good >= 2:
                return st, chain, round(self.clock() - t0, 1)
        raise TimeoutError(f"{m['key']}: not live after {limit:.0f} s ({'; '.join(why)}; status {self.status()})")

    def stats_window(self, m, f4tail, seconds=15.0):
        samples, t0 = [], self.clock()
        blk = re.compile(r"15 s: chain (" + (m["chain"] or "$^") + r") \(ready[^)]*\)[^\n]*")
        f4tail.mark()
        while self.clock() - t0 < seconds or (m["chain"] and self.clock() - t0 < seconds + 12 and
                                                 not blk.search(f4tail.text)):
            st = self.status()
            bad = self.mode_ok(st, m)
            if bad:
                raise RuntimeError(f"{m['key']}: the mode changed during the stats window: {bad}")
            samples.append(st)
            self.sleep(1.0)
            f4tail.poll()
        text = f4tail.text
        block = None
        vram = []
        for l in text.splitlines():
            if m["chain"] and blk.match(l):
                block = l
            if "VRAM:" in l or l.startswith("memory (after a chain became READY)"):
                vram.append(l[:400])
        fps = [int(s["base"]) / 100 for s in samples if s.get("base", "").isdigit()]
        gpu = [int(s["gpu"]) / 100 for s in samples if s.get("gpu", "").isdigit()]
        out = {"n": len(samples), "fps_avg": round(sum(fps) / len(fps), 2) if fps else None,
               "fps_min": min(fps) if fps else None, "frame_gpu_ms_avg": round(sum(gpu) / len(gpu), 2) if gpu else None,
               "frame_gpu_ms_max": max(gpu) if gpu else None, "vram_lines": vram[-2:]}
        if block:
            g = re.search(r"GPU (?:\(no timestamps\) )?([\d.]+) ms min ([\d.]+) ms avg", block)
            nr = re.search(r"skipped: not ready (\d+)", block)
            out.update({"chain_gpu_min_ms": float(g.group(1)) if g else None,
                        "chain_gpu_avg_ms": float(g.group(2)) if g else None,
                        "not_ready": int(nr.group(1)) if nr else None})
        return out

    def shot(self, m):
        key = m["key"]
        if self.status().get("hdr") == "1":
            raise RuntimeError("HDR capture unsupported")
        if self.ftp.kind(SW_SHOT) is not None:
            raise PendingTrigger(f"{key}: /data/ps5-fg-shot-real is already there (an unread shot) - not replaced")
        prev = ""
        with contextlib.suppress(FtpError):
            prev = self.ftp.read(SHOT_LAST).decode("utf-8", "replace").strip()
        self.journal.change(SW_SHOT, ("dir",), purpose="trigger", why=key)
        t0, cur = self.clock(), prev
        while self.clock() - t0 < 30:
            self.sleep(0.5)
            with contextlib.suppress(FtpError):
                cur = self.ftp.read(SHOT_LAST).decode("utf-8", "replace").strip()
            if cur and cur != prev:
                break
        self.retire(SW_SHOT)
        if cur == prev or "ok=1" not in cur:
            raise RuntimeError(f"{key}: shot refused or not taken ({cur!r})")
        s = kv(cur)
        d = self.out / key
        d.mkdir(parents=True, exist_ok=True)
        mf = self.ftp.read(s["dir"] + "/manifest.txt")
        raw = self.ftp.read(s["dir"] + "/" + s["file"])
        (d / s["file"]).write_bytes(raw)
        (d / "manifest.txt").write_bytes(mf)
        problems, meta = validate_shot_manifest(mf.decode("utf-8", "replace"), s["file"], len(raw),
                                                self.opts["clean"])
        after = self.status()
        if after.get("hdr") == "1":
            problems.append("HDR status")
        bad = self.mode_ok(after, m)
        if bad:
            problems.append("status after the shot: " + ", ".join(bad))
        rec = {"raw": f"{key}/{s['file']}", "manifest": f"{key}/manifest.txt", "shot_last": cur,
               "path": meta["img"].get("path"), "stage": meta["img"].get("stage"), "pin_ms": meta["img"].get("pin_ms"),
               "clean": meta["img"].get("clean"), "capture": meta["capture"], "problems": problems,
               "valid": not problems}
        if problems:
            raise InvalidShot(rec)
        return rec

    # ---------------------------------------------------------------- the set
    def capture(self, modes, bookend=True):
        self.out.mkdir(parents=True, exist_ok=True)
        self.journal = Journal(self.ftp, self.out / "journal.json", self.say)
        try:
            self.preflight()
            modes = self.schedule(modes)
            if not modes:
                raise RuntimeError("no mode left to capture (packs missing)")
            if any(self.opts[k] for k in ("burrito", "freeze", "clean", "test_f4k")):
                self.say("v1.4.5 setup: " + ", ".join(k for k in ("freeze", "burrito", "clean", "test_f4k")
                                                     if self.opts[k]))
            if self.opts["freeze"]:
                self.setup_freeze()
            if self.opts["burrito"]:
                self.setup_burrito()
            if self.opts["clean"]:
                self.journal.switch("shot-clean", True, why="--clean-shot")
                self.sleep(1.2)
            if self.opts["test_f4k"]:
                self.test_f4k()
            self.run_modes(modes, bookend)
        except KeyboardInterrupt:
            self.run["interrupted"] = True
            self.run["errors"].append("interrupted (Ctrl-C / Ctrl-Break)")
            self.say("\ninterrupted: putting every change back before stopping ...")
            raise
        except Refused as e:
            self.run["errors"].append(f"refused: {e}")
            self.run["refused"] = str(e)
            self.say(f"REFUSED (nothing written): {e}")
        except Exception as e:
            self.run["errors"].append(f"setup: {type(e).__name__}: {e}")
            self.say(f"FAILED: {type(e).__name__}: {e}")
        finally:
            with no_sigint():
                self.cleanup()
        return self.run

    def run_modes(self, modes, bookend):
        plan = list(modes) + ([dict(modes[0], key=modes[0]["key"] + "_Aprime")] if bookend else [])
        prev_size, prev_finish = None, None
        f4tail = LogTail(self.ftp, F4_LOG)
        for i, m in enumerate(plan):
            m = dict(m)
            size_key = (m["rin"], m["rout"])
            m["_reset"] = prev_size is not None and size_key != prev_size
            prev_size = size_key
            self.say(f"[{i + 1}/{len(plan)}] {m['key']}: {m['label']} ({' '.join(m['on']) or '-'}"
                     f"{', a game reset' if m['_reset'] else ''})")
            rec = {"key": m["key"], "mode": m["label"], "switches": m["on"], "ok": False, "finish": m["finish"]}
            try:
                f4tail.mark()
                self.apply(m)
                st, chain, t_live = self.wait_live(m, f4tail, prev_finish)
                rec.update({"status_live": st, "chain": chain, "live_s": t_live})
                self.sleep(self.settle + (4.0 if m["_reset"] else 0.0))
                rec["stats"] = self.stats_window(m, f4tail)
                rec.update(self.shot(m))
                rec["ok"] = True
                self.say(f"    live {t_live} s, chain {chain}, {rec['stats'].get('fps_avg')} fps, chain GPU "
                         f"{rec['stats'].get('chain_gpu_avg_ms')} ms, shot {rec['path']}/{rec['stage']} valid")
            except InvalidShot as e:
                rec.update(e.rec)
                rec["error"] = "INVALID shot: " + "; ".join(e.rec["problems"])
                self.run["errors"].append(f"{m['key']}: {rec['error']}")
                self.say("    " + rec["error"])
            except (FtpError, PendingTrigger) as e:
                rec["error"] = f"{type(e).__name__}: {e}"
                self.run["errors"].append(f"{m['key']}: {rec['error']}")
                self.run["shots"].append(rec)
                self.save()
                raise  # the console's state is not known any more: stop before further writes
            except Exception as e:
                rec["error"] = f"{type(e).__name__}: {e}"
                if "finish fell back - " in str(e):  # kept for the analyzer's report: not scored
                    rec["finish_fallback"] = str(e).split("finish fell back - ", 1)[1].split(" (not scored)")[0]
                self.run["errors"].append(f"{m['key']}: {rec['error']}")
                self.say("    FAILED: " + rec["error"])
            prev_finish = m["finish"] if rec.get("ok") else None
            self.run["shots"].append(rec)
            self.save()
        if bookend and self.run["shots"] and self.run["shots"][0]["ok"] and self.run["shots"][-1]["ok"]:
            self.run["bookends"] = [[self.run["shots"][0]["key"], self.run["shots"][-1]["key"]]]
        self.run["reference"] = plan[0]["key"] if plan[0]["key"].startswith("00_") else None

    def cleanup(self):
        if self.f4k_running:
            self.say(f"  the F4k set may still run: waiting up to {self.f4k_grace:.0f} s before putting switches back")
            try:
                text, _ = self.wait_f4k(self.f4k_grace)
                self.run["f4k_at_cleanup"] = "finished" if text else "STILL RUNNING at the restore"
            except Exception as exc:
                self.run["errors"].append(f"F4k cleanup wait: {exc}")

        rep = None
        if self.journal is not None:
            for attempt in range(3):
                try:
                    if attempt:
                        self.ftp.reconnect()
                    if self.f4k_running:
                        self.run["f4k_menu_side_effects"] = self.undo_menu_writes()
                    rep = self.journal.restore()
                    if not rep["failed"]:
                        break
                except Exception as e:  # not hidden: recorded, retried, reported
                    rep = {"failed": [f"{type(e).__name__}: {e}"], "restored": [], "consumed": [],
                           "kept_concurrent": [], "cleanup": []}
                self.say(f"  restore attempt {attempt + 1}: {rep['failed']}")
                self.sleep(2.0)
        rep = rep or {"failed": [], "restored": [], "consumed": [], "kept_concurrent": [], "cleanup": []}
        delta = []
        try:
            for p, was in self.run.get("before", {}).items():
                now = state_json(self.ftp.read_state(p))
                if now != was:
                    delta.append(f"{p}: was {describe(was)}, now {describe(now)}")
        except Exception as exc:
            rep["failed"].append(f"verification: {exc}")
        concurrent = {c.split(":", 1)[0] for c in rep["kept_concurrent"]}
        unexplained = [d for d in delta if d.split(":", 1)[0] not in concurrent]
        self.run["restored"] = {"ok": not rep["failed"] and not unexplained, "report": rep, "delta": delta,
                                "unexplained_delta": unexplained, "status": self.status()}
        self.say(f"restore: {len(rep['restored'])} put back, {len(rep['consumed'])} triggers taken by the module, "
                 f"{len(rep['kept_concurrent'])} changed by someone else (left), {len(rep['failed'])} FAILED; "
                 f"delta vs start: {delta or 'none'}")
        if rep["failed"]:
            self.run["errors"].append("RESTORE FAILED: " + "; ".join(rep["failed"]))
        self.run["finished"] = time.strftime("%Y-%m-%d %H:%M:%S")
        self.save()
        self.ftp.close()


class InvalidShot(Exception):
    def __init__(self, rec):
        super().__init__("; ".join(rec["problems"]))
        self.rec = rec


def describe(j):
    return "absent" if j is None else "folder" if j[0] == "dir" else "file"


def validate_shot_manifest(text, want_file, raw_len, clean):
    """the F4v contract (fsr4_f4v.inc): returns (problems, parsed)"""
    lines = text.splitlines()
    head = kv(lines[0]) if lines and lines[0].startswith("f4k=") else {}
    img = next((kv(l) for l in lines if l.startswith("img=")), {})
    cap = next((kv(l[len("capture "):]) for l in lines if l.startswith("capture ")), {})
    done = next((kv(l) for l in lines if l.startswith("done=")), {})
    p = []
    if head.get("hdr") == "1":
        p.append("hdr=1")
    if head.get("set") != "shot":
        p.append(f"header set={head.get('set')}")
    for k, v in (("bytes", str(RAW_BYTES)), ("tile", "64KB_R_X"), ("w", "3840"), ("h", "2160")):
        if head.get(k) != v:
            p.append(f"header {k}={head.get(k)}")
    for k in ("menu", "stats", "banner"):
        if img.get(k) != "0":
            p.append(f"{k}={img.get(k)}")
    if clean and img.get("clean") != "1":
        p.append(f"clean={img.get('clean')}")
    if img.get("kind") != "real":
        p.append(f"kind={img.get('kind')}")
    if img.get("file") != want_file:
        p.append(f"file={img.get('file')} (shot-last says {want_file})")
    if "FAILED=" in text:
        p.append("FAILED= on the img line")
    if raw_len != RAW_BYTES:
        p.append(f"raw bytes={raw_len}")
    if not cap:
        p.append("no capture line")
    if (done.get("done"), done.get("images"), done.get("failed")) != ("1", "1", "0"):
        p.append(f"done={done.get('done')} images={done.get('images')} failed={done.get('failed')}")
    return p, {"head": head, "img": img, "capture": cap, "done": done}


@contextlib.contextmanager
def no_sigint():
    """a second Ctrl-C / Ctrl-Break must not cut the restore short (main thread only)"""
    if threading.current_thread() is not threading.main_thread():
        yield
        return
    sigs = [signal.SIGINT] + ([signal.SIGBREAK] if hasattr(signal, "SIGBREAK") else [])
    old = {s: signal.signal(s, lambda *a: print("(held off until the switches are back)")) for s in sigs}
    try:
        yield
    finally:
        for s, h in old.items():
            signal.signal(s, h)


# ====================================================================== self-test
def self_test(out):
    import shutil
    from ps5_fake_console import FakeConsole
    out = Path(out) / "capture-selftest"
    shutil.rmtree(out, ignore_errors=True)
    quiet = lambda *a: None  # noqa: E731
    report = []

    def runner(con, sub, **kw):
        o = dict(settle=1.0, sleep=con.sleep, clock=con.clock, log=quiet)
        o.update(kw)
        return Runner(con.transport(), out / sub, **o)

    def snapshot(con):
        return {p: v for p, v in con.fs.items() if p.startswith(SW) and p.count("/") == 2 and p != STATUS
                and p != COMPARE_DIR}

    def same_as(con, snap, allow=()):
        now = snapshot(con)
        diff = sorted(p for p in set(now) | set(snap) if now.get(p) != snap.get(p) and p not in allow)
        assert not diff, f"not back as before: {diff}"

    # 1. the ordinary set: 17 modes + bookend, 11 excluded, every shot valid, everything back
    con = FakeConsole(testpad_boot=True, owner_dirs=["upscaler-taa", "upscaler-helixsr-k", "render-1080",
                                                     "upscale-keep", "trainer", "testpad"])
    con.boot()
    con.sleep(10)
    snap = snapshot(con)
    run = runner(con, "ordinary").capture(ORDINARY)
    assert not run["errors"], run["errors"]
    assert len(run["shots"]) == len(ORDINARY) + 1 and all(s["ok"] and s["valid"] for s in run["shots"])
    assert not any(s["key"].startswith("11") for s in run["shots"])
    assert run["restored"]["ok"] and not run["restored"]["delta"], run["restored"]
    same_as(con, snap)
    report.append(f"{len(run['shots'])} valid shots, 11 excluded")
    # 2. the full v1.4.5 options: spawn as a FILE, settled height, freeze applied, clean shots, F4k after a menu re-read
    con = FakeConsole(owner_dirs=["upscaler-taa", "upscaler-helixsr-k", "render-1080", "upscale-keep", "trainer",
                                  "testpad", "f4-fg", "lsfg"])
    con.boot()
    con.sleep(10)
    con.transport()().rmd(SW + "f4-fg")  # Frame gen OFF over FTP: the menu's row still says ON
    con.sleep(10)
    assert con.rows["f4fg"], "the fake must keep the menu's stale Frame gen row"
    snap = snapshot(con)
    run = runner(con, "v145", burrito=True, freeze=True, clean=True, test_f4k=True).capture(ORDINARY[:6])
    assert not run["errors"], run["errors"]
    assert run["burrito"]["settled"] and "height" in run["burrito"]["line"]
    assert run["freeze"]["line"] == "freeze: byte 0 -> 1"
    assert run["test_f4k"]["ok"] and run["test_f4k"]["real"] == 5, run["test_f4k"]
    assert all(s["clean"] == "1" for s in run["shots"])
    assert not con.fg and SW + "f4-fg" not in con.fs, "F4k turned FG back on: the menu was not re-read"
    assert not any(e[0] == "cross on main row" for e in con.side_effects), con.side_effects
    same_as(con, snap)
    assert con.fs[TR_VEHICLE] == ("file", b"banshee\n")
    report.append("burrito file trigger + height, freeze applied, F4k after re-read (FG stayed off), restored")
    # 3. without the re-read F4k would turn FG on: the fake enforces it
    con2 = FakeConsole(owner_dirs=["upscaler-taa", "upscaler-helixsr-k", "render-1080", "trainer", "testpad", "f4-fg"])
    con2.boot()
    con2.sleep(10)
    con2.transport()().rmd(SW + "f4-fg")
    con2.sleep(5)
    con2.transport()().mkd(COMPARE_GO)
    con2.sleep(80)
    assert con2.exists("f4-fg"), "fake: a stale menu row must turn FG back on during F4k"
    # 4. refusals before any write: pending triggers, a tr-spawn FOLDER, FG asked, /data unlistable
    for name, setup, word in (
            ("shot", lambda c: c.transport()().mkd(SW_SHOT), "shot-real"),
            ("spawnfile", lambda c: c.transport()().stor(SW_SPAWN, b"1\n"), "tr-spawn"),
            ("spawndir", lambda c: c.transport()().mkd(SW_SPAWN), "a FOLDER"),
            ("compare", lambda c: c.transport()().mkd(COMPARE_GO), "compare-go"),
            ("pad", lambda c: c.fs.__setitem__(PAD_FILE, ("file", b"stop\n")), "pad"),
            ("fg", lambda c: c.transport()().mkd(SW + "f4-fg"), "Frame gen"),
            ("list", lambda c: c.ftp_faults.append({"op": "list", "path": "/data", "n": 99}), "cannot be listed")):
        con = FakeConsole(testpad_boot=False, owner_dirs=["upscaler-taa", "render-1080", "trainer"])
        setup(con)
        con.pad_on = False
        snap = snapshot(con)
        run = runner(con, "refuse_" + name, burrito=True).capture(ORDINARY[:3])
        assert run.get("refused") and word in run["refused"], (name, run.get("refused"), run["errors"])
        assert not Journal.load(None, out / ("refuse_" + name) / "journal.json").entries, name
        con.ftp_faults.clear()
        same_as(con, snap, allow={"shot": (SW_SHOT,), "spawnfile": (SW_SPAWN,)}.get(name, ()))  # the module takes those
    report.append("7 refusals with nothing written")
    # 5. Trainer not ready / spawn not seen / dropped trigger: fail with the reason, all back (trigger never replayed)
    for name, kw, word in (("nostory", dict(story=False), "not in story mode"),
                           ("notrainer", dict(trainer=False), "script tick is off"),
                           ("notseen", dict(spawn="notseen"), "not seen within")):
        con = FakeConsole(owner_dirs=["upscaler-taa", "render-1080", "trainer"], **kw)
        con.sleep(10)
        snap = snapshot(con)
        run = runner(con, "spawn_" + name, burrito=True, trainer_timeout=40.0).capture(ORDINARY[:2])
        assert any(word in e for e in run["errors"]) and not run["shots"], (name, run["errors"])
        same_as(con, snap)
        assert con.fs[TR_VEHICLE] == ("file", b"banshee\n")
    report.append("Trainer refusals explained")
    # 6. freeze silent = failure; freeze 'not now'
    con = FakeConsole(owner_dirs=["upscaler-taa", "render-1080", "trainer"], story=False)
    con.sleep(10)
    con.tr_state = "ON LIVE"
    con.tr("trainer: mode cur=1 req=1 -> story\ntrainer: state ON LIVE\n")  # the log says live; the byte says not now
    run = runner(con, "freeze_notnow", freeze=True).capture(ORDINARY[:2])
    assert any("not now" in e for e in run["errors"]), run["errors"]
    # 7. invalid shots: overlay / banner / short write / menu open: kept, never ok
    con = FakeConsole(owner_dirs=["upscaler-taa", "render-1080", "trainer"], banner=True, short_shot_ups="taa")
    con.sleep(10)
    run = runner(con, "invalid").capture(ORDINARY[:3])
    by = {s["key"]: s for s in run["shots"]}
    assert not by["01_game_taa_720"]["ok"] and "short-write" in by["01_game_taa_720"]["error"]
    assert all(not s["ok"] and "banner=1" in s["error"] for k, s in by.items() if k != "01_game_taa_720"), by
    assert not any(s.get("valid") for s in run["shots"])
    report.append("invalid shots rejected")
    # 8. F4k: a failed step, and a hang (no race: the restore waits, then reports)
    for name, f, word in (("stepfail", "stepfail", "failed=timeout"), ("hang", "hang", "no done= line")):
        con = FakeConsole(owner_dirs=["upscaler-taa", "render-1080", "trainer", "testpad"], f4k=f)
        con.boot()
        con.sleep(10)
        snap = snapshot(con)
        run = runner(con, "f4k_" + name, test_f4k=True, f4k_timeout=120.0, f4k_grace=30.0).capture(ORDINARY[:2])
        assert any(word in e for e in run["errors"]) and not run["shots"], (name, run["errors"])
        same_as(con, snap)
    report.append("F4k failed step / hang")
    # 9. missing packs: modes skipped with the reason; the Native K 4K path refused without its launch
    con = FakeConsole(owner_dirs=["upscaler-taa", "render-1080", "trainer"], e_pack=False, ls1_pack=False,
                      fsr4_packs=False, k1080_pack=False)
    con.sleep(10)
    run = runner(con, "packs").capture(ORDINARY)
    sk = {s["key"] for s in run["skipped"]}
    assert {"02_fsr4_lite_720", "03_fsr4_full_720", "04_helixsr_e_720", "10_k_hybrid_720_ls1",
            "17_helixsr_k_1080", "12_k_hybrid_1080_easu"} <= sk, sk
    assert not any(s["key"] in sk for s in run["shots"])
    con = FakeConsole(owner_dirs=["upscaler-taa", "render-720", "trainer"])
    con.sleep(5)
    run = runner(con, "native_refused", native_launch=True).capture(NATIVE_SET)
    assert run.get("refused") and "launch" in run["refused"], run.get("refused")
    con = FakeConsole(owner_dirs=["upscaler-taa", "render-720", "trainer", "hxk-native-4k", "upscale-keep"],
                      native_pack=True)
    con.sleep(10)
    run = runner(con, "native_ok", native_launch=True).capture(NATIVE_SET, bookend=False)
    k11 = next(s for s in run["shots"] if s["key"].startswith("11"))
    assert k11["ok"] and k11["chain"] == "HXK_720_2160", k11
    try:
        select_modes("11")
        raise AssertionError("11 must be refused for ordinary runs")
    except ValueError:
        pass
    assert [m["key"][:2] for m in select_modes("05,17")] == ["05", "17"]
    report.append("packs skipped, Native K 4K launch-only")
    # 9b. E FAST: both outputs, every finish by its own switches; K HYBRID's finish pick and the owner's are left as they were
    fast = [m for m in ALL_MODES if m["ups"] == "helixsr_fast"]
    assert len(fast) == 16 and not any(s.startswith("hxk") for m in fast for s in m["on"])
    assert not any(s.startswith("hx-fast") for m in ALL_MODES if m["ups"] != "helixsr_fast" for s in m["on"])
    con = FakeConsole(owner_dirs=["upscaler-taa", "upscaler-helixsr-fast", "hx-fast-finish-jinc", "hxk-finish-easu",
                                  "render-1080", "trainer"])
    con.sleep(10)
    snap = snapshot(con)
    run = runner(con, "e_fast").capture(fast)
    assert not run["errors"] and all(s["ok"] for s in run["shots"]), run["errors"]
    assert {s["chain"] for s in run["shots"]} >= {"HXF_1440p", "HXF_1440q", "HXF_4k720", "HXF_4k1080"}
    same_as(con, snap)
    report.append("E FAST: 16 modes")
    # 9c. Bilinear left on by the owner in both rows: it outranks EASU and E FAST's no-switch Catmull-Rom, so every mode
    # must clear it, name its own finish, and put it back; then Bilinear's own modes
    keys = [m["key"][:2] for m in ALL_MODES]
    assert len(set(keys)) == len(keys) == 45 and [m["key"][:2] for m in ORDINARY] == [
        f"{i:02d}" for i in range(18) if i != 11], keys
    assert set(FINISH) == set(FAST_FINISH) == set(FIN_LOG)
    assert set(filter(None, FINISH.values())) == set(FIN) and set(filter(None, FAST_FINISH.values())) == set(FAST_FIN)
    con = FakeConsole(owner_dirs=["upscaler-taa", "upscaler-helixsr-k-hybrid", "hxk-finish-bilinear",
                                  "hx-fast-finish-bilinear", "render-1080", "output-4k"], trainer=False)
    con.sleep(10)
    assert con.finish() == "Bilinear", con.finish()
    snap = snapshot(con)
    assert {SW + "hxk-finish-bilinear", SW + "hx-fast-finish-bilinear"} <= set(menu_snapshot(CheckedFtp(con.transport())))
    ran = []
    r = runner(con, "bilinear")
    orig_shot = r.shot

    def shot_and_finish(m):
        if m["finish"]:
            ran.append((m["key"][:2], con.finish() == FIN_LOG[m["finish"]]))
        return orig_shot(m)
    r.shot = shot_and_finish
    want = "06,07,12,27,30,32,37,38,39,40"
    run = r.capture(select_modes(want), bookend=False)
    assert not run["errors"] and all(s["ok"] and s["valid"] for s in run["shots"]), run["errors"]
    assert sorted(k for k, ok in ran if ok) == want.split(","), ran
    same_as(con, snap)
    # --burrito on a Slim build: refused with the reason, no shot, everything back
    con = FakeConsole(owner_dirs=["upscaler-taa", "render-1080"], trainer=False)
    con.sleep(10)
    con.fs.pop(TRAINER_LOG, None)
    snap = snapshot(con)
    run = runner(con, "slim_burrito", burrito=True, trainer_timeout=40.0).capture(ORDINARY[:2])
    assert any("Slim build has none" in e for e in run["errors"]) and not run["shots"], run["errors"]
    same_as(con, snap)
    report.append("Bilinear left on: cleared, captured (37-40), put back; Trainer options explained on Slim")
    # 9d. CR-SHARP: its own keys, the owner's switch cleared for the other finishes and put back, and a filter that did
    # not compile fails its own mode only - also when it is picked live in a chain that was built for another one
    keys = [m["key"] for m in ALL_MODES]
    assert [k[:2] for k in keys] == [f"{i:02d}" for i in range(45)], keys
    sharp = select_modes("41,42,43,44")
    assert [m["on"] for m in sharp] == [
        sorted(["upscaler-taa", "output-4k", "render-" + r, u, s]) for u, s in (
            ("upscaler-helixsr-k-hybrid", "hxk-finish-cr-sharp"), ("upscaler-helixsr-fast", "hx-fast-finish-cr-sharp"))
        for r in ("720", "1080")]
    assert not any(m["finish"] == "crsharp" for m in ORDINARY)
    src = (REPO / "native/m3b3/fsr4/hx_finish.inc").read_text(encoding="utf-8")
    line = re.search(r'F4L\("(1440p to 4K finish: %s did not compile[^"]*)\\n"', src).group(1)
    for name in FIN_LOG.values():
        for base in ("EASU", "Catmull-Rom"):
            assert FIN_FALLBACK.fullmatch(line % (name, base)).group("filter") == name
    con = FakeConsole(owner_dirs=["upscaler-taa", "upscaler-helixsr-fast", "hxk-finish-cr-sharp", "hx-fast-finish-cr-sharp",
                                  "render-1080", "trainer"])
    con.sleep(10)
    snap = snapshot(con)
    assert {SW + "hxk-finish-cr-sharp", SW + "hx-fast-finish-cr-sharp"} <= set(menu_snapshot(CheckedFtp(con.transport())))
    run = runner(con, "cr_sharp").capture(sharp + select_modes("07,14,28,32"))
    assert not run["errors"] and all(s["ok"] for s in run["shots"]) and len(run["shots"]) == 9, run["errors"]
    same_as(con, snap)
    for bad, want in (("CR-SHARP", {"41", "43"}), ("Jinc2-AR", {"09", "29"})):
        con = FakeConsole(owner_dirs=["upscaler-taa", "render-1080", "trainer"], bad_finish=bad)
        con.sleep(10)
        run = runner(con, "no_" + bad.lower()).capture(select_modes("07,09,28,29,41,43"))
        failed = {s["key"][:2]: s.get("finish_fallback", "") for s in run["shots"] if not s["ok"]}
        assert set(failed) == want and all(f"{bad} did not compile" in v for v in failed.values()), (failed, run["errors"])
    con = FakeConsole(owner_dirs=["upscaler-taa", "render-1080", "trainer"], bad_finish="Catmull-Rom")
    con.sleep(10)
    run = runner(con, "no_catmull").capture(select_modes("07,08,37,41"), bookend=False)
    failed = {s["key"][:2] for s in run["shots"] if not s["ok"]}
    assert failed == {"08", "37"}, (failed, run["errors"])
    report.append("CR-SHARP: modes 41-44, owner's switches kept, compile fallback not scored")
    # 10. Ctrl-C mid-set; FTP link dropped during the restore; a concurrent owner edit is left alone
    con = FakeConsole(owner_dirs=["upscaler-taa", "upscaler-helixsr-k", "render-1080", "trainer"], interrupt_at=120.0)
    con.sleep(10)
    snap = snapshot(con)
    r = runner(con, "ctrlc")
    try:
        r.capture(ORDINARY)
        raise AssertionError("Ctrl-C must propagate")
    except KeyboardInterrupt:
        pass
    assert r.run["interrupted"] and r.run["restored"]["ok"], r.run["restored"]
    same_as(con, snap)
    con = FakeConsole(owner_dirs=["upscaler-taa", "upscaler-helixsr-k", "render-1080", "trainer"])
    con.sleep(10)
    snap = snapshot(con)
    r = runner(con, "drop")
    orig = r.cleanup

    def cleanup_with_drop():
        con.ftp_faults.append({"op": "list", "path": "/data", "n": 1, "kill_link": True})
        con.dead_links.pop("parent", None)
        orig()
    r.cleanup = cleanup_with_drop
    run = r.capture(ORDINARY[:3])
    assert run["restored"]["ok"], run["restored"]
    same_as(con, snap)
    con = FakeConsole(owner_dirs=["upscaler-taa", "render-1080", "trainer"])
    con.sleep(10)
    r = runner(con, "concurrent", burrito=True)
    orig_shot = r.shot

    def shot_then_owner_edit(m):
        rec = orig_shot(m)
        if m["key"].startswith("01"):
            con.fs[TR_VEHICLE] = ("file", b"carbonrs\n")  # the owner picks another car over FTP meanwhile
        return rec
    r.shot = shot_then_owner_edit
    run = r.capture(ORDINARY[:3], bookend=False)
    assert any(c.startswith(TR_VEHICLE) for c in run["restored"]["report"]["kept_concurrent"]), run["restored"]
    assert con.fs[TR_VEHICLE] == ("file", b"carbonrs\n") and run["restored"]["ok"], run["restored"]
    report.append("Ctrl-C, FTP drop at restore, concurrent edit kept")
    print("SELF-TEST OK: " + "; ".join(report))
    return 0


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--out", type=Path)
    ap.add_argument("--host")
    ap.add_argument("--modes", default="all", help="all, or comma-separated two-digit keys (00,05,17) or full keys")
    ap.add_argument("--settle", type=float, default=6.0)
    ap.add_argument("--no-bookend", action="store_true")
    ap.add_argument("--dry-run", action="store_true")
    ap.add_argument("--self-test", action="store_true")
    ap.add_argument("--burrito", action="store_true", help="needs the Trainer: not on a v1.4.9 Slim build")
    ap.add_argument("--freeze-time", action="store_true", help="needs the Trainer: not on a v1.4.9 Slim build")
    ap.add_argument("--clean-shot", action="store_true")
    ap.add_argument("--test-f4k", action="store_true")
    ap.add_argument("--native-4k-launch", action="store_true")
    ap.add_argument("--fsr4-builtin", action="store_true", help="the ELF carries FSR4 itself (no external .f4bin)")
    ap.add_argument("--trainer-timeout", type=float, default=45.0)
    ap.add_argument("--f4k-timeout", type=float, default=600.0)
    a = ap.parse_args()
    if a.self_test:
        return self_test(Path(__file__).resolve().parent / "out")
    try:
        modes = select_modes(a.modes, a.native_4k_launch)
    except ValueError as e:
        ap.error(str(e))
    if not modes:
        ap.error("no mode matches --modes")
    if a.dry_run or not a.out:
        opts = [n for n, v in (("burrito", a.burrito), ("freeze-time", a.freeze_time), ("clean-shot", a.clean_shot),
                               ("test-f4k", a.test_f4k), ("native-4k-launch", a.native_4k_launch)) if v]
        print(f"plan: {len(modes)} modes + bookend; options: {', '.join(opts) or 'none'}")
        if a.freeze_time:
            print("  setup: Trainer live?  mkdir /data/ps5-fg-tr-freeze, require 'freeze: byte N -> 1'")
        if a.burrito:
            print("  setup: Trainer live?  file tr-vehicle = burrito, FILE tr-spawn = 1 (absent before), require "
                  "'spawn: BURRITO by', 'done', 'N ms after the call: height'")
        if a.clean_shot:
            print("  setup: mkdir /data/ps5-fg-shot-clean (manifests: clean=1)")
        if a.test_f4k:
            print("  check: menu re-read (testpad: open, Circle), compare-go at FG OFF, set=upscalers done=1 failed=0")
        for m in modes:
            print(f"{m['key']:28s} {m['label']:47s} rout {m['rout']} needs {','.join(m['needs']) or '-'}")
        return 0
    if hasattr(signal, "SIGBREAK"):  # the stress harness cancels with Ctrl-Break: the finally: block still runs
        signal.signal(signal.SIGBREAK, lambda *x: (_ for _ in ()).throw(KeyboardInterrupt()))
    sys.path.insert(0, str(REPO / "tools" / "helixsr"))
    sys.path.insert(0, str(REPO / "native" / "tools"))
    import localcfg
    from ps5_harness_common import RealTransport
    host = localcfg.require_host(a.host)
    r = Runner(lambda: RealTransport(host), a.out, settle=a.settle, burrito=a.burrito, freeze=a.freeze_time,
               clean=a.clean_shot, test_f4k=a.test_f4k, trainer_timeout=a.trainer_timeout, f4k_timeout=a.f4k_timeout,
               fsr4_builtin=a.fsr4_builtin, native_launch=a.native_4k_launch)
    try:
        run = r.capture(modes, bookend=not a.no_bookend)
    except KeyboardInterrupt:
        print(f"interrupted; restore ok: {r.run.get('restored', {}).get('ok')}")
        return 130
    ok = sum(1 for s in run["shots"] if s.get("ok"))
    print(f"\n{ok}/{len(run['shots'])} valid shots, {len(run['skipped'])} skipped; errors: {run['errors'] or 'none'}")
    print(f"next: python analyze_upscalers.py \"{a.out}\" --out \"{a.out / 'analysis'}\" --roi badge:X,Y,W,H")
    return 0 if not run["errors"] and run.get("restored", {}).get("ok") else 1


if __name__ == "__main__":
    sys.exit(main() or 0)
