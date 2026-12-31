# SPDX-License-Identifier: GPL-3.0-only
"""ps5_fake_console.py - a simulated console for the --self-test of capture_all_upscalers.py and stress_v145_ps5.py.

It keeps the v1.4.5 contracts the harness depends on (v145-reset-safety, read 2026-12-28), so a harness that breaks one
fails its self-test:
  * /data/ps5-fg-tr-spawn is a FILE the Trainer unlinks (trainer.inc tr_spawn_edge); a folder there is never taken
    and never dropped. The spawn's events end with the timed height line, or "not seen within"; an unread trigger is
    "dropped after 30 s". The vehicle pick is the file /data/ps5-fg-tr-vehicle.
  * freeze: "held by", then "byte N -> 1" only in story mode ("not now (...)" else).
  * shot-real / compare-go are rising edges; a shot's switch is removed by the module after the shot, a left-over one
    is removed unread at the module's start; compare-go is never removed by the module.
  * the F4v manifest: header, img= (menu stats banner clean), capture, post_write_status, done=1 images=1 failed=N.
  * the F4k set reads the MENU's rows (g_ival) and writes every menu switch at each step: a stale Frame gen row turns
    FG back on - only a menu open re-reads the rows from the switches (when no press is pending).
  * pad: ps5-fg-pad.txt read and unlinked every 500 ms only with testpad at the module's start; ack lines as padhook.
  * the menu: a true open starts at page 0 row 0; MAIN has 10 rows, Upscaling is row 8; Cross on another row changes
    it (Color at row 6); page 4: Upscaler, Hybrid finish, Output, Render (720, 1080); Circle page 4 -> main -> closed.
  * R1 on page 4: "Upscaler OFF for R1's comparison" going; coming back on the second R1 logs NOTHING (only expiry
    after 120 s logs "comparison over").
  * F4i takes the generator from the menu's row (pending snapshot or g_ival), not from the switch folders:
    "F4i: switching generator A -> B after F4e retirement", READY live; LSFG 4.0 without lsfg4.pack is rejected;
    MOTION needs Mode LOCK 60 FG (else the row reads FSR3).
  * Native K 4K: hxk-native-4k and the 720 -> 2160 pack are read at the launch only.
  * Output 4K: "F4q: 4K step 2/3 (Output 4K): asked" (staged) or "4K gate open" (direct), or nothing (deadlock).
  * render / output changes: worker "fsr4 pool: released" then "upscale: game reset requested #n".
  * klog: the game's crash as "Sending signal(pid: <its pid>"; other pids and normal closes are noise.
"""

from ps5_harness_common import (FtpError, RenameUnsupported, SHORTCUTS, Missing, F4_LOG, WORKER_LOG, TRAINER_LOG, LOADER_LOG, STATUS, PAD_FILE, PAD,
                                FILE_PACKS)

SW = "/data/ps5-fg-"
SHOT_LAST = "/data/ps5-framegen-logs/ps5-shot-last.txt"
COMPARE_DIR = "/data/ps5-fg-compare"
RAW_BYTES = 3840 * 2176 * 4
RAW_ZERO = bytes(RAW_BYTES)  # one shared object: shots do not cost memory
UPS_ROW = ["off", "taa", "fsr4", "fsr4full", "helixsr", "helixsr_fast", "helixsr_k", "helixsr_k_hybrid"]
UPS_SW = {"taa": None, "fsr4": "upscaler-fsr4", "fsr4full": "upscaler-fsr4full", "helixsr": "upscaler-helixsr",
          "helixsr_fast": "upscaler-helixsr-fast",
          "helixsr_k": "upscaler-helixsr-k", "helixsr_k_hybrid": "upscaler-helixsr-k-hybrid"}
GEN_ROW = {0: "motion", 1: "fsr3", 2: "lsfg", 3: "lsfg4"}
VEH = {"burrito": "BURRITO", "banshee": "BANSHEE"}
FIN_SW = [("hxk-ls1", "LS1"), ("hxk-finish-bilinear", "Bilinear"), ("hxk-finish-cr-sharp", "CR-SHARP"), ("hxk-cr-sharp", "CR-SHARP"), ("hxk-finish-lanczos", "Lanczos2-AR"),
          ("hxk-finish-catmull", "Catmull-Rom"), ("hxk-finish-jinc", "Jinc2-AR"), ("hxk-finish-easu", "EASU")]
FAST_FIN_SW = [("hx-fast-ls1", "LS1"), ("hx-fast-finish-bilinear", "Bilinear"), ("hx-fast-finish-cr-sharp", "CR-SHARP"), ("hx-fast-finish-lanczos", "Lanczos2-AR"),
               ("hx-fast-finish-jinc", "Jinc2-AR"), ("hx-fast-finish-easu", "EASU")]


class ChildKilled(BaseException):
    """the watchdog killed the child: nothing of it runs any more (its finally: blocks find a dead link)"""


class FakeTransport:
    def __init__(self, con, who):
        self.c, self.who, self.closed = con, who, False

    def _chk(self, op, path):
        c = self.c
        if self.closed or c.dead_links.get(self.who):
            raise FtpError(f"{op} {path}: connection reset")
        c.ops += 1
        for f in list(c.ftp_faults):
            if f["op"] == op and (f.get("path") is None or f["path"] == path) and f.get("who", self.who) == self.who:
                if f.get("after", 0) > 0:
                    f["after"] -= 1
                    continue
                f["n"] -= 1
                if f["n"] <= 0:
                    c.ftp_faults.remove(f)
                if f.get("kill_link"):
                    self.closed = True  # this link only: a reconnect gets a new one
                raise FtpError(f"{op} {path}: injected failure")

    def list(self, path):
        self._chk("list", path)
        c = self.c
        if path != "/data" and c.fs.get(path) != ("dir",):
            raise Missing(f"LIST {path}: 550")
        pre = path.rstrip("/") + "/"
        out = []
        for p, v in c.fs.items():
            if p.startswith(pre) and "/" not in p[len(pre):]:
                out.append((p[len(pre):], v[0] == "dir", 0 if v[0] == "dir" else len(v[1])))
        return out

    def mkd(self, p):
        self._chk("mkd", p)
        if p in self.c.fs:
            raise FtpError(f"MKD {p}: 550 exists")
        self.c.fs[p] = ("dir",)

    def rmd(self, p):
        self._chk("rmd", p)
        if self.c.fs.get(p) != ("dir",) or any(k.startswith(p + "/") for k in self.c.fs):
            raise FtpError(f"RMD {p}: 550")
        del self.c.fs[p]

    def dele(self, p):
        self._chk("dele", p)
        v = self.c.fs.get(p)
        if v is None or v[0] != "file":
            raise FtpError(f"DELE {p}: 550")
        del self.c.fs[p]

    def rename(self, a, b):
        self._chk("rename", a)
        if not self.c.rename_ok:
            raise RenameUnsupported("RNFR: 502 not implemented")
        if a not in self.c.fs or b in self.c.fs:
            raise FtpError("RNTO: 550")
        self.c.fs[b] = self.c.fs.pop(a)

    def stor(self, p, data):
        self._chk("stor", p)
        old = self.c.fs.get(p)
        if old is not None and old[0] == "dir":
            raise FtpError(f"STOR {p}: 550 a folder")
        if old is not None and len(old[1]) > len(data):  # ftpsrv: STOR does not truncate
            data = bytes(data) + old[1][len(data):]
        self.c.fs[p] = ("file", bytes(data))

    def retr(self, p, offset=0):
        self._chk("retr", p)
        v = self.c.fs.get(p)
        if v is None or v[0] != "file":
            raise Missing(f"RETR {p}: 550")
        return v[1][offset:]

    def close(self):
        self.closed = True


class FakeConsole:
    def __init__(self, running=True, story=True, trainer=True, testpad_boot=True, spawn="settled", f4k="ok",
                 stats_overlay=False, banner=False, shot_fail_ups=None, short_shot_ups=None, native_pack=False,
                 lsfg4_pack=True, ls1_pack=True, lock60=False, rename_ok=True, crash_at_1080=None, reset_first=False,
                 gate="staged", leak_mib=0.0, other_pid_crash=False, klog_gap=False, interrupt_at=None,
                 owner_dirs=None, vehicle=b"banshee\n", e_pack=True, fsr4_packs=True, k1080_pack=True,
                 bad_finish=None):
        self.t, self.seq, self.ops = 0.0, 0, 0
        self.bad_finish = bad_finish  # a filter that does not compile, as FIN_SW names it
        self.fs = {"/data/ps5-framegen-logs": ("dir",), "/data/helixsr": ("dir",), "/data/ps5-lsfg": ("dir",)}
        for p in ("/data/helixsr/model-k-1280x720-2560x1440.hxbin",):
            self.fs[p] = ("file", b"K" * 64)
        if k1080_pack:
            self.fs["/data/helixsr/model-k-w32-1920x1080-2560x1440.hxbin"] = ("file", b"K" * 64)
        if native_pack:
            self.fs["/data/helixsr/model-k-1280x720-3840x2160.hxbin"] = ("file", b"K" * 64)
        for k, p in FILE_PACKS.items():
            if (k == "lsfg4" and not lsfg4_pack) or (k == "ls1" and not ls1_pack) or (k == "e720" and not e_pack) \
                    or (k.startswith("fsr4") and not fsr4_packs):
                continue
            self.fs[p] = ("file", b"P" * 64)
        owner = owner_dirs if owner_dirs is not None else [
            "upscaler-taa", "upscaler-helixsr-k", "render-1080", "upscale-keep", "patch-fps-unlock", "lsfg", "trainer"]
        if lock60:
            owner = list(owner) + ["lock60-fg"]
        for n in owner:
            self.fs[SW + n] = ("dir",)
        if vehicle is not None:
            self.fs[SW + "tr-vehicle"] = ("file", vehicle)
        for p in (F4_LOG, WORKER_LOG, TRAINER_LOG, LOADER_LOG):
            self.fs[p] = ("file", b"")
        self.story, self.trainer_want, self.testpad_boot, self.spawn_mode, self.f4k_mode = (story, trainer,
                                                                                            testpad_boot, spawn, f4k)
        self.stats_overlay, self.banner, self.shot_fail_ups, self.short_shot_ups = (stats_overlay, banner,
                                                                                   shot_fail_ups, short_shot_ups)
        self.rename_ok, self.crash_at_1080, self.reset_first, self.gate, self.leak = (rename_ok, crash_at_1080,
                                                                                      reset_first, gate, leak_mib)
        self.other_pid_crash, self.klog_gap, self.interrupt_at = other_pid_crash, klog_gap, interrupt_at
        self.dead_links, self.ftp_faults = {}, []
        self.klog, self.running, self.pid, self.pids = ["#klog connected"], False, None, 160
        self.events, self.side_effects, self.runs, self.closed_count = [], [], [], 0
        self.child_deadline, self.child_who = None, None
        self.next_poll = 0.0
        if running:
            self.boot()
            for _ in range(40):
                self.sleep(0.25)

    # ------------------------------------------------------------------ access
    def transport(self, who="parent"):
        return lambda: FakeTransport(self, who)

    def exists(self, name):
        return self.fs.get(SW + name) == ("dir",)

    def file(self, p):
        v = self.fs.get(p)
        return v[1] if v and v[0] == "file" else None

    def _log(self, path, s):
        v = self.fs.get(path)
        self.fs[path] = ("file", (v[1] if v and v[0] == "file" else b"") + s.encode())

    def f4(self, s):
        self._log(F4_LOG, s)

    def w(self, s):
        self._log(WORKER_LOG, s)

    def tr(self, s):
        if self.trainer_on:
            self._log(TRAINER_LOG, s)

    def sleep(self, s):
        end = self.t + s
        while self.t < end - 1e-9:
            self.t = min(end, self.t + 0.25)
            if self.interrupt_at is not None and self.t >= self.interrupt_at:
                self.interrupt_at = None
                raise KeyboardInterrupt
            if self.child_deadline is not None and self.t >= self.child_deadline:
                self.child_deadline = None
                self.dead_links[self.child_who] = True  # SIGKILL: the child's own cleanup cannot reach the console
                raise ChildKilled()
            self.tick()

    def clock(self):
        return self.t

    def klog_lines(self):
        return list(self.klog)

    # ------------------------------------------------------------------ launch
    def boot(self):
        self.running = True
        self.pids += 3
        self.pid = self.pids
        self._log(LOADER_LOG, f"launch hooked: pid {self.pid}, 4 display buffers\n")
        self.f4(f"module start (v1.4.5 reset-safety), pid {self.pid}\n")
        self.pad_on = self.exists("testpad") and self.testpad_boot
        if self.pad_on:
            self.w("pad: test commands on (/data/ps5-fg-testpad); commands in " + PAD_FILE + "\n")
        self.native4k = self.exists("hxk-native-4k") and "/data/helixsr/model-k-1280x720-3840x2160.hxbin" in self.fs
        self.trainer_on = self.exists("trainer") and self.trainer_want
        self.tr_ready_t = self.t + 5.0
        self.tr_state = None
        if self.trainer_on:
            self.tr("trainer (test) for 1.0: script tick switched on (/data/ps5-fg-trainer)\n")
            self.w("trainer: script tick switched on; its log is ps5-trainer.txt\n")
        # F4v: a left-over shot switch is removed unread
        if self.exists("shot-real"):
            del self.fs[SW + "shot-real"]
        self.shot_seen = False
        self.go_seen = self.exists("compare-go")
        self.busy = False
        self.menu = {"open": False, "page": 0, "sel": 0, "opens": 0, "pending": False}
        self.r1, self.r1_t = False, None
        self.read_rows()
        self.applied = self.want()
        self.chain_now = None
        self._ready(self.applied, boot=True)
        self.fg = self.exists("f4-fg")
        self.gen_active = self.gen_target() if self.fg else None
        self.fg_t, self.switch_t, self.rejected = None, None, None
        if self.fg:
            self.f4("F4i: Frame gen READY - LSFG's store beside FSR4 (no MOTION this session): pool 70.0 MiB\n")
        self.pending_since, self.resets, self.to1080, self.kfree = None, 0, 0, 650.0
        self.r1, self.r1_t, self.gate_logged = False, None, False
        self.freeze_seen, self.freeze_on = self.exists("tr-freeze"), False
        self.spawn_seen_t, self.spawn_ev = None, []
        self.f4k = None
        self.last15 = self.t
        self.cur_finish = self.finish()

    def close_game(self):
        self.sleep(5)
        was = self.running
        if was:
            self.klog.append(f"<118>[ps5-mvfg.elf] ps5-fg: stats overlay: the game closed - the sensor readings stop "
                             f"(first miss: pid {self.pid} start time: errno 3)")
        self.running, self.fg = False, False
        self.closed_count += 1
        self.sleep(5)
        return True, "closed after 812 ms" if was else "nothing to close"

    def cycle(self, elf):
        self.sleep(20)
        self.fs[F4_LOG] = ("file", b"")
        self.boot()
        self.sleep(10)
        return True, f"  | launch hooked: pid {self.pid}, 4 display buffers\nready: module start (v1.4.5)"

    # ------------------------------------------------------------------ the menu's rows (menu_read_values)
    def read_rows(self):
        d = self.exists
        ups = "off"
        if d("upscaler-taa"):
            ups = "taa"
            for k in ("fsr4", "fsr4full", "helixsr", "helixsr_fast", "helixsr_k", "helixsr_k_hybrid"):
                if d(UPS_SW[k]):
                    ups = k
        gen = 1 if d("fsr3") else 3 if d("lsfg4") else 2 if d("lsfg") else 0
        if gen == 0 and not d("lock60-fg"):
            gen = 1  # MOTION needs LOCK 60 FG: the row reads FSR3
        self.rows = {"mult": 4 if d("f4-x4") else 3 if d("f4-x3") else 2,
                     "ups": ups, "render": "720" if d("render-720") else "1080" if d("render-1080") else "native",
                     "out4k": d("output-4k"), "gen": gen, "f4fg": d("f4-fg"), "color": 0}

    def write_rows(self):
        """menu_poll after a value change: every row's switches from the rows"""
        r = self.rows
        self._set("f4-fg", r["f4fg"])
        for mult in (3, 4):
            self._set(f"f4-x{mult}", r["f4fg"] and r["mult"] == mult)
        self._set("hybrid", False)
        for g, n in ((1, "fsr3"), (3, "lsfg4"), (2, "lsfg")):
            self._set(n, r["gen"] == g)
        self._set("mvfg", r["gen"] == 0)
        self._set("upscaler-taa", r["ups"] != "off")
        for k, n in UPS_SW.items():
            if n:
                self._set(n, r["ups"] == k)
        self._set("render-720", r["render"] == "720")
        self._set("render-1080", r["render"] == "1080")
        self._set("output-4k", r["out4k"])
        self.events.append(("menu-write", self.t, dict(r)))

    def _set(self, n, on):
        if on:
            if self.fs.get(SW + n) is None:
                self.fs[SW + n] = ("dir",)
        elif self.fs.get(SW + n) == ("dir",):
            del self.fs[SW + n]

    def press(self, mask, ms=150):
        m = self.menu
        keys = [k for k in SHORTCUTS if self.exists(k)]
        key = keys[0] if len(keys) == 1 else ""
        if mask == (6 if "l3r3" in key else PAD["open"][0]) and ("hold" not in key or ms >= 1000):
            if not m["open"]:
                m.update(open=True, page=0, sel=0)
                m["opens"] += 1
                if not m["pending"]:
                    self.read_rows()
                self.w(f"menu: opened (opens {m['opens']}, pad reads 1, masked 0, pictures 0, frames 0; handle:reads)\n")
            else:
                m["open"] = False
                self.w(f"menu: closed (opens {m['opens']}, pad reads 1)\n")
            return
        if not m["open"]:
            return
        if m["page"] == 0:
            if mask == PAD["up"][0]:
                m["sel"] = (m["sel"] - 1) % 10
            elif mask == PAD["down"][0]:
                m["sel"] = (m["sel"] + 1) % 10
            elif mask == PAD["cross"][0]:
                if m["sel"] == 8:
                    m.update(page=4, sel=0)
                else:
                    self.side_effects.append(("cross on main row", m["sel"]))
                    if m["sel"] == 6:
                        self.rows["color"] = (self.rows["color"] + 1) % 4
                        self.value_changed()
            elif mask == PAD["circle"][0]:
                m["open"] = False
                self.w(f"menu: closed (opens {m['opens']}, pad reads 1)\n")
            elif mask in (PAD["left"][0], PAD["right"][0]):
                self.side_effects.append(("left/right on main row", m["sel"]))
            return
        if m["page"] == 4:
            if mask == PAD["up"][0]:
                m["sel"] = (m["sel"] - 1) % 10
            elif mask == PAD["down"][0]:
                m["sel"] = (m["sel"] + 1) % 10
            elif mask == PAD["circle"][0]:
                m.update(page=0, sel=8)
            elif mask == PAD["r1"][0]:
                if (self.busy or self.f4k or m["pending"] or self.pending_since is not None
                        or self.rows["ups"] == "off"):
                    self.w("menu: comparison refused (busy or inactive)\n")
                    return
                self.r1 = not self.r1
                self.r1_t = self.t
                if self.r1:
                    self.w("upscale: Upscaler OFF for R1's comparison: back to the launch render / output first, then "
                           "the hook out\n")
            elif mask in (PAD["left"][0], PAD["right"][0], PAD["cross"][0]):  # Cross is Right on a value row
                step = -1 if mask == PAD["left"][0] else 1
                r = self.rows
                if m["sel"] == 0:
                    i = UPS_ROW.index(r["ups"])
                    r["ups"] = UPS_ROW[max(0, min(len(UPS_ROW) - 1, i + step))]
                    if r["ups"] in ("helixsr_k", "helixsr_k_hybrid"):
                        r["out4k"] = r["ups"] == "helixsr_k_hybrid"  # menu_k_sizes: Direct K 1440P, Hybrid 4K
                elif m["sel"] == 3:
                    vals = ["720", "1080"]
                    i = vals.index(r["render"]) if r["render"] in vals else 1
                    r["render"] = vals[max(0, min(1, i + step))]
                elif m["sel"] == 2:
                    r["out4k"] = step > 0
                else:
                    self.side_effects.append(("finish row changed", step))
                self.value_changed()

    def value_changed(self):
        self.menu["pending"] = True

    # ------------------------------------------------------------------ what the switches ask
    def want(self):
        d = self.exists
        if self.r1 or not d("upscaler-taa"):
            return ("off", "2560x1440", "2560x1440")
        u = "taa"
        for k in ("fsr4", "fsr4full", "helixsr", "helixsr_fast", "helixsr_k"):
            if d(UPS_SW[k]):
                u = k
        if d(UPS_SW["helixsr_k_hybrid"]):
            u = "helixsr_k_hybrid"  # Hybrid wins
        rin = "1280x720" if d("render-720") else "1920x1080" if d("render-1080") else "2560x1440"
        return (u, rin, "3840x2160" if d("output-4k") else "2560x1440")

    def chain(self, w):
        u, rin, rout = w
        if u == "helixsr_k":
            if rout == "3840x2160":
                return "HXK_720_2160" if self.native4k and rin == "1280x720" else None
            return "HXK_1080_1440" if rin == "1920x1080" else "HXK_1440p" if rin == "1280x720" else None
        if u == "helixsr_k_hybrid":
            return "HXK_HYBRID_1080" if rin == "1920x1080" else "HXK_HYBRID"
        if u == "helixsr_fast":
            four_k = rout == "3840x2160"
            return {"1280x720": "HXF_4k720" if four_k else "HXF_1440p", "1920x1080": "HXF_4k1080" if four_k else "HXF_1440q",
                    "2560x1440": "HXF_4k1440" if four_k else "HXF_1440aa"}[rin]
        return {"fsr4": "S3_stu33", "fsr4full": "P5h_33", "helixsr": "HX_1440p"}.get(u)

    def finish(self):
        if (self.chain_now or "").startswith("HXF_"):  # E FAST: its own switches, Catmull-Rom without one
            for n, name in FAST_FIN_SW:
                if self.exists(n):
                    return name
            return "Catmull-Rom"
        for n, name in FIN_SW:
            if self.exists(n):
                return name
        return "CR-SHARP"

    def _ready(self, w, boot=False):
        c = self.chain(w)
        self.chain_now = c
        if c:
            finish = c.startswith(("HXK_HYBRID", "HXF_4k"))
            if finish and self.bad_finish:  # hx_finish.inc hx_finish_compile: before READY, whatever is picked
                self.f4(f"1440p to 4K finish: {self.bad_finish} did not compile - "
                        f"{'Catmull-Rom' if c.startswith('HXF_') else 'EASU'} in its place\n")
            self.f4(f"chain {c} (HELIXSR K, BYOF): READY, build 1 - 208.0 MiB of its own\n"
                    f"memory (after a chain became READY): kernel: largest free block (2 MiB aligned) 336.0 MiB at 0x2\n")
            if finish:
                fast, fin = c.startswith("HXF_"), self.finish()
                head, base = ("E FAST finish: ", "Catmull-Rom") if fast else ("K Hybrid finish: ", "EASU")
                if fin == "LS1" and "/data/ps5-lsfg/ls1.pack" not in self.fs:
                    self.f4(f"{head}LS1 picked, no /data/ps5-lsfg/ls1.pack - {base}\n")
                    fin = base
                pipeline = "Catmull-Rom" if fin == "Bilinear" else fin
                fin = base if pipeline == self.bad_finish else fin
                self.f4(head + ("LS1 Performance (3 dispatches)" if fin == "LS1" else fin) + "\n")
        elif w[0] == "helixsr_k" and w[2] == "3840x2160":
            self.f4("HelixSR K BYOF: no model-k-*.hxbin ready in /data/helixsr (720p -> 2160p not probed at launch)\n")

    def gen_target(self):
        return self.rows["gen"]

    # ------------------------------------------------------------------ the module's ticks
    def tick(self):
        if not self.running:
            return
        self.seq += 1
        if self.t >= self.next_poll:
            self.next_poll = self.t + 0.5
            self.poll()
        self.tick_fg()
        self.tick_mode()
        self.tick_spawn()
        self.tick_f4k()
        if self.other_pid_crash and 50 <= self.t < 50.25:
            self.klog.append("mDBG: Sending signal(pid: 999, tid: 4, signo: 0xa002830f)")
        if self.klog_gap and 60 <= self.t < 60.25:
            self.klog.append("#klog down (connection reset)")
        a = self.applied
        ul = 0 if self.want() == a else 1
        eng = {0: "mvfg", 1: "fsr3", 2: "lsfg", 3: "lsfg"}.get(self.gen_active, "-") if self.fg else "-"
        self.fs[STATUS] = ("file", (f"v=1 seq={self.seq} fg={1 if self.fg else 0} eng={eng} gens={1 if self.fg else 0} "
                                    f"base=4292 out=8584 hz=- hdr=0 ul={ul} ups={a[0]} rin={a[1]} rout={a[2]} gpu=2310 "
                                    f"gb=100 dyn=off\n").encode())

    def poll(self):
        # pad (padhook_poll)
        if self.pad_on and PAD_FILE in self.fs:
            raw = self.file(PAD_FILE) or b""
            del self.fs[PAD_FILE]
            cmd = raw.decode().strip()
            words = cmd.split()
            ok = len(words) == 3 and words[0] == "press"
            self.w(f'pad: command "{cmd[:40]}" -> {"active" if ok else "stopped"} (overridden 0)\n')
            if ok:
                self.press(int(words[1], 16), int(words[2]))
        # menu_poll: a value change writes every row's switches
        if self.menu["pending"]:
            self.menu["pending"] = False
            self.write_rows()
        # R1 expiry
        if self.r1 and self.t - self.r1_t > 120:
            self.r1 = False
            self.w("menu: comparison over (120 s): the picked upscaler again\n")
        # freeze level
        fz = self.exists("tr-freeze")
        if fz != self.freeze_seen:
            self.tr(f"freeze: {'held' if fz else 'released'} by /data/ps5-fg-tr-freeze\n")
            if fz and self.trainer_on:
                if self.story:
                    self.tr("freeze: byte 0 -> 1\n")
                    self.freeze_on = True
                else:
                    self.tr("freeze: not now (not story mode)\n")
            elif not fz and self.freeze_on:
                self.tr("freeze: byte 1 -> 0\n")
                self.freeze_on = False
        self.freeze_seen = fz
        # F4v shot
        on = self.exists("shot-real")
        if on and not self.shot_seen:
            self.take_shot()
        self.shot_seen = self.exists("shot-real")
        # F4k
        go = self.exists("compare-go")
        if go and not self.go_seen and self.f4k is None:
            self.f4k = {"t": self.t, "dir": f"{COMPARE_DIR}/2026{self.seq:06d}", "step": 0, "n": 0, "fail": 0,
                        "saved": dict(self.rows)}
            self.fs[COMPARE_DIR] = ("dir",)
            self.fs[self.f4k["dir"]] = ("dir",)
            self._log(self.f4k["dir"] + "/manifest.txt",
                      "f4k=1 build=v1.4.5 stamp=x set=upscalers hdr=0 w=3840 h=2160 alloc_h=2176 bytes=33423360 "
                      "tile=64KB_R_X settle=120 sharp_forced=1 color_forced=1\n")
        self.go_seen = go

    def take_shot(self):
        d = f"{COMPARE_DIR}/2026{self.seq:06d}-shot"
        self.fs[COMPARE_DIR] = ("dir",)
        self.fs[d] = ("dir",)
        a = self.applied
        clean = self.exists("shot-clean")
        menu = 1 if self.menu["open"] else 0
        stats = 0 if clean else (1 if self.stats_overlay or self.exists("stats") else 0)
        banner = 0 if clean else (1 if self.banner else 0)
        short = self.short_shot_ups == a[0]
        raw = RAW_ZERO if not short else RAW_ZERO[:1000]
        if self.shot_fail_ups == a[0]:
            self.fs[SHOT_LAST] = ("file", f"n={self.seq} t=x ok=0 why=no-frame-of-that-kind-in-2s".encode())
            self._set("shot-real", False)
            return
        self.fs[d + "/00-shot-real.raw"] = ("file", raw)
        rw, rh = a[1].split("x")
        self.fs[d + "/manifest.txt"] = ("file", (
            f"f4k=1 build=v1.4.5 stamp=x set=shot hdr=0 w=3840 h=2160 alloc_h=2176 bytes=33423360 tile=64KB_R_X "
            f"regfmt=0 want=real\n"
            f"img=00 file=00-shot-real.raw kind=real gidx=0 gens=0 seq={self.seq} path=direct rsrc=game menu={menu} "
            f"stats={stats} banner={banner} clean={1 if clean else 0} ups_i=5 mode_i=0 gen_i=2 stage=fsr4pool "
            f"pin_ms=5 bytes={len(raw)}{' FAILED=written-1000' if short else ''}\n"
            f"capture n=1 applied=1 family=3 variant=2 render={rw}x{rh} post={a[2]}\n"
            f"post_write_status v=1 seq={self.seq + 3} fg={1 if self.fg else 0} ups={a[0]} rin={a[1]} rout={a[2]}\n"
            f"done=1 images={0 if short else 1} failed={1 if short else 0} total_ms=900\n").encode())
        self.fs[SHOT_LAST] = ("file", (f"n={self.seq} t=x ok=1 dir={d} file=00-shot-real.raw kind=real stage=fsr4pool "
                                       f"pin_ms=5 write_ms=40" if not short else
                                       f"n={self.seq} t=x ok=0 why=short-write dir={d} written=1000").encode())
        self._set("shot-real", False)  # f4v_clear_switches

    def tick_f4k(self):
        k = self.f4k
        if k is None:
            return
        steps = ["taa", "fsr4", "fsr4full", "helixsr", "helixsr_k"]
        if self.f4k_mode == "hang":
            return
        if self.t - k["t"] < 10.0 * (k["step"] + 1):
            return
        if k["step"] < len(steps):
            pick = steps[k["step"]]
            self.rows["ups"] = pick
            self.write_rows()  # f4k_set_step: the menu's rows, every switch (a stale Frame gen row turns FG on)
            mf = k["dir"] + "/manifest.txt"
            if self.f4k_mode == "stepfail" and pick == "fsr4":
                self._log(mf, f"step ups={pick} failed=timeout good=1\n")
                k["fail"] += 1
            else:
                self._log(mf, f"img={k['n']:02d} file={k['n']:02d}-{pick}.raw kind=real ups={pick} chain=- "
                              f"fg={1 if self.fg else 0} gens=0\n")
                k["n"] += 1
            k["step"] += 1
            return
        self.rows.update(k["saved"])
        self.write_rows()
        self._log(k["dir"] + "/manifest.txt", f"done=1 images={k['n']} failed={k['fail']} total_s=60\n")
        self.w(f"F4k: comparison done - {k['n']} images, {k['fail']} failed, 60 s: {k['dir']}\n")
        self.f4k = None

    def tick_spawn(self):
        p = SW + "tr-spawn"
        v = self.fs.get(p)
        if v is None:
            self.spawn_seen_t = None
        else:
            if self.spawn_seen_t is None:
                self.spawn_seen_t = self.t
            ready = self.trainer_on and self.story and self.t >= self.tr_ready_t
            if self.t - self.spawn_seen_t >= 30.0:
                if v[0] == "file":  # unlink() works on a file only: a folder stays for ever
                    del self.fs[p]
                    self.spawn_seen_t = None
                    self.tr(f"spawn: {p} dropped after 30 s (state {'ON LIVE' if ready else 'NOT STORY'})\n")
            elif ready and v[0] == "file" and not self.spawn_ev:
                pick = VEH.get((self.file(SW + "tr-vehicle") or b"").decode().strip().lower(), "BANSHEE")
                del self.fs[p]
                self.spawn_seen_t = None
                self.tr(f"spawn: {pick} by {p}\n")
                ev = [(0.5, f"spawn: {pick} requested\n"), (1.0, f"spawn: {pick} loaded in 412 ms\n"),
                      (1.3, f"spawn: {pick} done (the game's function took 3 ms)\n"),
                      (1.8, f"spawn: {pick} put on the ground and pushed down (the first time, 640 ms after the call; "
                            f"the game says placed; height 12.40 -> 12.31)\n")]
                if self.spawn_mode == "settled":
                    ev.append((4.0, f"spawn: {pick} 3000 ms after the call: height 12.31 (12.31 right after it was "
                                    f"put down, you at 12.00)\n"))
                elif self.spawn_mode == "notseen":
                    ev = ev[:3] + [(3.0, f"spawn: {pick} not seen within 30 m of the player (2000 ms after the call): "
                                         f"left as the game placed it\n")]
                self.spawn_ev = [(self.t + dt, s) for dt, s in ev]
        while self.spawn_ev and self.spawn_ev[0][0] <= self.t:
            self.tr(self.spawn_ev.pop(0)[1])
        if self.trainer_on and self.tr_state is None and self.t >= self.tr_ready_t:
            self.tr_state = "ON LIVE" if self.story else "NOT STORY"
            self.tr(f"trainer: mode cur=00000001 req=00000001 -> {'story' if self.story else 'wait'}\n")
            self.tr(f"trainer: state {self.tr_state}\n")

    def tick_fg(self):
        want = self.exists("f4-fg")
        if want != self.fg:
            if self.fg_t is None:
                self.fg_t = self.t
                self.f4("F4i live: Frame gen OFF requested live - drain CPU through seq 1 and wait for chain/ES markers\n"
                        if self.fg else "F4i live: Frame gen ON requested live (kernel free 550.0 MiB, largest 500.0 "
                                        "MiB) - building diet store\n")
            elif self.t - self.fg_t >= 3.0:
                if self.fg:
                    self.f4("F4i live: Frame gen OFF teardown complete (134 frames, 3069 ms): pool 70.0 MiB DESTROYED "
                            "(left=0); kernel free 382.6 -> 557.8 MiB (heap reclaimed 64.0 MiB)\n")
                    self.w("fsr4 F4i live: Frame gen OFF teardown complete: pool 70.0 MiB DESTROYED (left=0)\n")
                    self.gen_active = None
                else:
                    self.gen_active = self.gen_target()
                    self.f4("F4i live: Frame gen READY live (pool 70.0 MiB; kernel free 557.8 -> 487.8 MiB; heap "
                            "reclaimed 0.0 MiB)\n")
                self.fg, self.fg_t = want, None
            return
        if not self.fg:
            return
        target = self.gen_target()
        if self.switch_t is not None:
            if self.t - self.switch_t >= 4.0:
                self.gen_active, self.switch_t = self.switch_to, None
                if self.gen_active == 3:
                    self.f4("F4t: LSFG beside FSR4: lsfg4.pack (120 barriers across 40 dispatches) saved 900 words\n")
                self.f4("F4i live: Frame gen READY live (pool 70.0 MiB; kernel free 557.8 -> 487.8 MiB; heap "
                        "reclaimed 0.0 MiB)\n")
            return
        if target != self.gen_active and target != self.rejected:
            if target == 3 and "/data/ps5-lsfg/lsfg4.pack" not in self.fs:
                self.f4("F4i: LSFG pack unavailable, keeping the current generator\n")
                self.rejected = target
                return
            self.f4(f"F4i: switching generator {self.gen_active} -> {target} after F4e retirement\n")
            self.switch_t, self.switch_to, self.rejected = self.t, target, None

    def tick_mode(self):
        w = self.want()
        if w != self.applied:
            if self.pending_since is None:
                self.pending_since = self.t
                if self.chain(self.applied) and self.chain(self.applied) != self.chain(w):
                    self.kfree -= self.leak
                if w[1:] != self.applied[1:]:
                    self.resets += 1
                    pool = f"fsr4 pool: released 208.0 MiB (chain freed; kernel free {self.kfree:.1f} MiB)\n"
                    reset = (f"upscale: game reset requested #{self.resets} (render resolution changed; wanted {w[1]}, "
                             f"images made with {self.applied[1]})\n")
                    self.w(reset + pool if self.reset_first else pool + reset)
                    self.f4(f"pool: released 208.0 MiB (chain freed; heap reclaimed 0.0 MiB; kernel free "
                            f"{self.kfree:.1f} MiB, largest 600.0 MiB)\n")
                    if w[2] == "3840x2160" and self.applied[2] != "3840x2160":
                        if self.gate == "staged":
                            self.f4("F4q: 4K step 2/3 (Output 4K): asked; the kernel has 640 MiB free (300 wanted) - "
                                    "lower render into 4K\n")
                        elif self.gate == "direct":
                            self.f4("F4q: 4K gate open (the kernel has 640 MiB free): the game's reset to 3840x2160 "
                                    "is asked\n")
                    if w[1] == "1920x1080" and self.applied[1] == "1280x720":
                        self.to1080 += 1
                        if self.crash_at_1080 and self.to1080 == self.crash_at_1080:
                            self.klog += [f"mDBG: Sending signal(pid: {self.pid}, tid: 102125, signo: 0xa002830f)",
                                          "<118>[CRS][coredump_seq] minidump.stat : 0 % (in progress)"]
                            self.running = False
                            return
            blocked = self.gate == "deadlock" and w[2] == "3840x2160" and self.applied[2] != "3840x2160"
            if not blocked and self.t - self.pending_since >= 6.0:
                self.applied, self.pending_since = w, None
                self._ready(w)
                self.cur_finish = self.finish()
        elif self.chain_now and self.chain_now.startswith(("HXK_HYBRID", "HXF_4k")) and self.finish() != self.cur_finish:
            old, self.cur_finish = self.cur_finish, self.finish()
            if "LS1" in (old, self.cur_finish):
                self._ready(w)  # LS1 in or out: drained and rebuilt
            else:
                head = "E FAST" if self.chain_now.startswith("HXF_") else "K Hybrid"
                self.f4(f"{head} finish: {self.cur_finish} picked\n")
        if self.chain_now and self.t - self.last15 >= 15.0:
            self.last15 = self.t
            a = self.applied
            self.f4(f"15 s: chain {self.chain_now} (ready) render {a[1]} output {a[2]} | applies 900, inserted 900, "
                    f"skipped: not ready 0, other images 0, no room 0 | block 2154 words, GPU 5.04 ms min 5.25 ms avg "
                    f"(7 blocks), TAA 0.50 ms (7)\n")

    # ------------------------------------------------------------------ a child process (the stress harness's phase 3)
    def run_child(self, fn, who, timeout):
        """fn(transport_factory, sleep, clock) runs in-process; past the timeout it is killed (no cleanup of its own)"""
        self.child_who, self.child_deadline = who, self.t + timeout
        try:
            return fn(self.transport(who), self.sleep, self.clock)
        except ChildKilled:
            return -9
        finally:
            self.child_deadline = None
