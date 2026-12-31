# SPDX-License-Identifier: GPL-3.0-only
"""ps5_harness_common.py - what capture_all_upscalers.py and stress_v145_ps5.py share (v1.4.5 contracts).

  CheckedFtp   every LIST, read and change is checked: a failed LIST raises (never an empty list), a change is read
               back (folder made / gone, file bytes equal), an unexpected kind (a file where a folder is wanted)
               raises before anything is written. Unlike tools/helixsr/ps5ctl.py's Ftp, nothing is swallowed.
  Journal      every verified change with the exact state before and after (folder, absent, or the file's bytes),
               saved as JSON after each change (a parent can finish a killed child's restore). restore() undoes the
               owner-purpose changes newest first and only where the console still holds what was written (someone
               else's later edit is left alone and reported); edge triggers are never made again; intentional
               cleanup is reported, not undone.
  Pad          testpad commands (padhook.inc): the pad file must be absent, it is published (rename when the server
               supports it), consumed within 3 s and acknowledged by a fresh worker line `pad: command "<cmd>" ->
               active`; the next press waits max(1.0, ms / 1000 + 0.7) s. Menu open / closed is followed from the
               worker's `menu: opened|closed (opens N` lines; an open re-reads the rows from the switches
               (menu.inc F6e) - menu_resync() makes FTP changes visible to the menu and to F4i / F4k.
  LogTail      the new text of a log since the last poll (a rewritten file starts over).
"""
import uuid
import base64
import contextlib
import ftplib
import hashlib
import io
import json
import re
import time
from pathlib import Path

LOGDIR = "/data/ps5-framegen-logs"
F4_LOG = LOGDIR + "/ps5-fsr4-f4.txt"
WORKER_LOG = LOGDIR + "/ps5-worker.txt"
TRAINER_LOG = LOGDIR + "/ps5-trainer.txt"
LOADER_LOG = LOGDIR + "/ps5-fg-loader.txt"
STATUS = "/data/ps5-fg-status.txt"
PAD_FILE = LOGDIR + "/ps5-fg-pad.txt"
SW = "/data/ps5-fg-"

# what the module needs on the console for each kind of mode (helixsr_k_f4.inc 350, lsfg_byof.inc 189 / 328,
# helixsr_k_f4.inc 43, helixsr_byof.inc 3, f4_external.h 14-15)
K_PACK = "/data/helixsr/model-k-{lw}x{lh}-{ow}x{oh}.hxbin"
K_PACK_W32 = "/data/helixsr/model-k-w32-{lw}x{lh}-{ow}x{oh}.hxbin"
PACKS = {
    "k720": ("720p -> 1440p K", (1280, 720, 2560, 1440)),
    "k1080": ("1080p -> 1440p K", (1920, 1080, 2560, 1440)),
    "k720_2160": ("720p -> 2160p K (Native K 4K, launch-only)", (1280, 720, 3840, 2160)),
}
FILE_PACKS = {
    "lsfg": "/data/ps5-lsfg/lsfg.pack",
    "lsfg4": "/data/ps5-lsfg/lsfg4.pack",
    "ls1": "/data/ps5-lsfg/ls1.pack",
    "e720": "/data/helixsr/model-e-1280x720-2560x1440.hxbin",
    "e1080": "/data/helixsr/model-e-1920x1080-2560x1440.hxbin",
    "e4k1080": "/data/helixsr/model-e-1920x1080-3840x2160.hxbin",
    "e4k720": "/data/helixsr/model-e-1280x720-3840x2160.hxbin",
    "fsr4_lite": "/data/helixsr/fsr4-f8-lite.f4bin",
    "fsr4_full": "/data/helixsr/fsr4-f8-full.f4bin",
}

# the kernel log: the game's own crash (pid 163's "Sending signal", the crash reporter) - scoped to the game's pid
RE_PID_SIGNAL = re.compile(r"Sending signal\(pid: (\d+)")
RE_CRS = re.compile(r"APPLICATION_CRASH|\[CRS\]\[coredump|eboot\.bin-crash", re.I)
RE_NORMAL_CLOSE = re.compile(r"the game closed|closed after \d+ ms|nothing to close", re.I)
RE_HOOKED = re.compile(r"launch hooked: pid (\d+)")


def kv(line):
    return dict(t.split("=", 1) for t in line.split() if "=" in t)


SHORTCUTS = {"menukey-hold", "menukey-l3r3", "menukey-l3r3-hold"}
# menu_write_switches and menu_render_write, plus indexed choices below.
MENU_SW = SHORTCUTS | set("""
antilag color-cinema color-subtle color-vivid f4-fg f4-x3 f4-x4 f5-nodyn f5-pin3 f5-pin4 flow100 flow50
flow75 fsr3 fsr4-exp-f7c fsr4-exp-hold fsr4-exp-step fsr4-jit-game fsr4-jit-x fsr4-jit-y fsr4-run-taa
fsr4-skip-taa gens0 gens1 gfx-up-armed.txt gfx-up-tripped.txt hudalways huddetect hxk-finish-bilinear hxk-finish-catmull
hxk-finish-easu hxk-finish-jinc hxk-finish-lanczos hxk-ls1 hx-fast-finish-bilinear hx-fast-finish-easu
hxk-cr-sharp hxk-finish-cr-sharp hx-fast-finish-cr-sharp
hx-fast-finish-jinc hx-fast-finish-lanczos hx-fast-ls1 hybrid launch-upscale lock60-fg lodbias-auto lsfg lsfg-hdr
lsfg4 mvfg noauto nocut noguard nohudmask nostale nouimask output-4k patch-120hz patch-fps-40
patch-fps-full patch-fps-unlock patch-fpscounter patch-gamegfx patch-gfxtab patch-noblur
patch-noblur-off patch-ps5-preset-taa patch-seriess patch-seriess-low patch-seriesx patch-skipintro
patch-weather patch-weather-story profile-1080 profile-720 profile-balanced profile-fast profile-perf
rcas-high rcas-low rcas-med render-1080 render-720 statbar-auto statbar-bottom statbar-old statbar-top
stats uimaskdebug upscale-keep upscaler-fsr4 upscaler-fsr4full upscaler-helixsr upscaler-helixsr-fast upscaler-helixsr-k
upscaler-helixsr-k-hybrid upscaler-taa xrs
""".split())


def menu_snapshot(ftp):
    dirs, files = ftp.switches()
    return {SW + n: ("dir",) if n in dirs else ("file", ftp.read(SW + n))
            for n in dirs | files if n in MENU_SW or n.startswith(("xml-", "vp-", "fan-", "patch-fov-"))}


class FtpError(Exception):
    """an FTP operation failed or left an unexpected state: nothing after it may assume the console's state"""


class RenameUnsupported(FtpError):
    pass


class Missing(FtpError):
    """the path (or its folder) is not there"""


class PendingTrigger(FtpError):
    """an edge trigger (shot / compare / spawn / pad) is already there: someone's request is still unread"""


# ====================================================================== transports
class RealTransport:
    """plain ftplib to the console's ftpsrv; raises instead of swallowing (ps5ctl.Ftp's quirks handled here)"""

    def __init__(self, host, port=2121, timeout=20):
        self.f = ftplib.FTP()
        self.f.connect(host, port, timeout=timeout)
        self.f.login()
        self.f.set_pasv(True)

    def list(self, path):
        lines = []
        try:
            self.f.retrlines("LIST " + path, lines.append)
        except ftplib.error_perm as e:
            if str(e)[:3] == "550":
                raise Missing(f"LIST {path}: {e}")
            raise FtpError(f"LIST {path}: {e}")
        except (ftplib.Error, OSError, EOFError) as e:
            raise FtpError(f"LIST {path}: {type(e).__name__}: {e}")
        out = []
        for l in lines:
            p = l.split(None, 8)
            if len(p) < 9:
                raise FtpError(f"LIST {path}: a line not understood: {l!r}")
            if p[8] in (".", ".."):
                continue
            out.append((p[8], l.startswith("d"), int(p[4]) if p[4].isdigit() else 0))
        return out

    def _cmd(self, c):
        try:
            self.f.sendcmd(c)
        except ftplib.error_reply:
            pass  # ftpsrv answers DELE / RMD with 226 at times: the caller checks the result by LIST
        except ftplib.error_perm as e:
            raise FtpError(f"{c}: {e}")
        except (ftplib.Error, OSError, EOFError) as e:
            raise FtpError(f"{c}: {type(e).__name__}: {e}")

    def mkd(self, p):
        self._cmd("MKD " + p)

    def rmd(self, p):
        self._cmd("RMD " + p)

    def dele(self, p):
        self._cmd("DELE " + p)

    def rename(self, a, b):
        try:
            self.f.rename(a, b)
        except (ftplib.Error, OSError, EOFError) as e:
            if isinstance(e, ftplib.error_perm) and str(e)[:3] in ("500", "502", "504"):
                raise RenameUnsupported(str(e)) from e
            raise FtpError(f"RNFR/RNTO {a} -> {b}: {e}")

    def stor(self, p, data):
        try:
            self.f.storbinary("STOR " + p, io.BytesIO(data))
        except (ftplib.Error, OSError, EOFError) as e:
            raise FtpError(f"STOR {p}: {e}")

    def retr(self, p, offset=0):
        b = io.BytesIO()
        try:
            self.f.retrbinary("RETR " + p, b.write, rest=offset or None)
            return b.getvalue()
        except ftplib.error_perm as e:
            if str(e)[:3] == "550" and not offset:
                raise Missing(f"RETR {p}: {e}")
            if not offset:
                raise FtpError(f"RETR {p}: {e}")
        except (ftplib.Error, OSError, EOFError) as e:
            raise FtpError(f"RETR {p}: {e}")
        b = io.BytesIO()  # no REST: read it all, cut here
        try:
            self.f.retrbinary("RETR " + p, b.write)
        except (ftplib.Error, OSError, EOFError) as e:
            raise FtpError(f"RETR {p}: {e}")
        return b.getvalue()[offset:]

    def close(self):
        with contextlib.suppress(Exception):
            self.f.quit()


# ====================================================================== checked operations
def _split(path):
    d, n = path.rsplit("/", 1)
    return d or "/", n


def state_repr(st):
    if st is None:
        return "absent"
    if st[0] == "dir":
        return "folder"
    return f"file {len(st[1])} B sha {hashlib.sha256(st[1]).hexdigest()[:12]}"


def state_json(st):
    if st is None:
        return None
    if st[0] == "dir":
        return ["dir"]
    return ["file", base64.b64encode(st[1]).decode()]


def state_unjson(j):
    if j is None:
        return None
    if j[0] == "dir":
        return ("dir",)
    return ("file", base64.b64decode(j[1]))


class CheckedFtp:
    def __init__(self, factory, say=print, retries=2, sleep=time.sleep):
        self.factory, self.say, self.retries, self.sleep = factory, say, retries, sleep
        self.t = None
        self.rename_ok = None  # learned on the first publish

    def _t(self):
        if self.t is None:
            self.t = self.factory()
        return self.t

    def reconnect(self):
        with contextlib.suppress(Exception):
            if self.t is not None:
                self.t.close()
        self.t = None
        return self._t()

    def _read_op(self, fn, operation):
        """reads may be retried on a fresh link; changes are never retried blindly (they are verified instead)"""
        last = None
        for attempt in range(self.retries + 1):
            try:
                return fn(self._t())
            except Missing:
                raise
            except OSError as e:
                self.say(f"FTP {operation}: {type(e).__name__}: {e}")
                raise FtpError(f"{operation}: {type(e).__name__}: {e}") from e
            except FtpError as e:
                last = FtpError(f"{operation}: {e}")
                if attempt < self.retries:
                    self.sleep(1.0)
                    with contextlib.suppress(Exception):
                        self.reconnect()
        raise last

    def close(self):
        with contextlib.suppress(Exception):
            if self.t is not None:
                self.t.close()
        self.t = None

    # ---- reads
    def entries(self, folder, missing_ok=False):
        try:
            rows = self._read_op(lambda t: t.list(folder), f"LIST {folder}")
        except Missing:
            if missing_ok:
                return {}
            raise
        return {n: (d, s) for n, d, s in rows}

    def kind(self, path):
        """None | 'dir' | 'file' - from a checked listing of its folder"""
        d, n = _split(path)
        e = self.entries(d, missing_ok=(d != "/data"))
        if n not in e:
            return None
        return "dir" if e[n][0] else "file"

    def size(self, path):
        d, n = _split(path)
        e = self.entries(d, missing_ok=(d != "/data"))
        return None if n not in e or e[n][0] else e[n][1]

    def read(self, path, offset=0):
        return self._read_op(lambda t: t.retr(path, offset), f"RETR {path}")

    def read_state(self, path):
        k = self.kind(path)
        if k is None:
            return None
        if k == "dir":
            return ("dir",)
        return ("file", self.read(path))

    def switches(self):
        """the /data/ps5-fg-* names, folders and files apart; raises when /data cannot be listed"""
        e = self.entries("/data")
        dirs = {n[len("ps5-fg-"):] for n, (d, _) in e.items() if d and n.startswith("ps5-fg-")}
        files = {n[len("ps5-fg-"):] for n, (d, _) in e.items() if not d and n.startswith("ps5-fg-")}
        return dirs, files

    # ---- verified changes
    def mkdir(self, path):
        k = self.kind(path)
        if k == "dir":
            return False
        if k == "file":
            raise FtpError(f"{path} is a file where a folder switch is wanted - left alone")
        self._t().mkd(path)
        if self.kind(path) != "dir":
            raise FtpError(f"MKD {path}: not there afterwards")
        return True

    def rmdir(self, path):
        k = self.kind(path)
        if k is None:
            return False
        if k == "file":
            raise FtpError(f"{path} is a file where a folder switch is expected - left alone")
        self._t().rmd(path)
        if self.kind(path) is not None:
            raise FtpError(f"RMD {path}: still there afterwards")
        return True

    def unlink(self, path):
        k = self.kind(path)
        if k is None:
            return False
        if k == "dir":
            raise FtpError(f"{path} is a folder where a file is expected - left alone")
        self._t().dele(path)
        if self.kind(path) is not None:
            raise FtpError(f"DELE {path}: still there afterwards")
        return True

    def _stor_checked(self, path, data):
        self._t().stor(path, data)
        got = self.read(path)
        if got != data:
            raise FtpError(f"STOR {path}: read back {len(got)} B, wrote {len(data)} B (content differs)")

    def write_new(self, path, data):
        """a file that must not be there yet (a trigger): PendingTrigger when it is"""
        k = self.kind(path)
        if k is not None:
            raise PendingTrigger(f"{path} is already there ({k}): an unread request - not replaced, not removed")
        self._stor_checked(path, data)

    def replace_file(self, path, data):
        k = self.kind(path)
        if k == "dir":
            raise FtpError(f"{path} is a folder where a file is wanted - left alone")
        if k == "file":
            self.unlink(path)  # STOR does not truncate on ftpsrv
        self._stor_checked(path, data)

    def make_trigger(self, path, st):
        """an edge: must be absent; made; the module may take it within its poll, so absent afterwards is 'taken'
        (the protocol's own evidence - shot-last, the spawn line, the pad ack - proves it)"""
        k = self.kind(path)
        if k is not None:
            raise PendingTrigger(f"{path} is already there ({k}): an unread request - not replaced, not removed")
        if st[0] == "dir":
            self._t().mkd(path)
        else:
            self._t().stor(path, st[1])
        k2 = self.kind(path)
        if k2 is None:
            return "taken"
        if k2 != st[0]:
            raise FtpError(f"{path}: a {k2} after making a {st[0]}")
        if st[0] == "file":
            try:
                got = self.read(path)
            except Missing:
                return "taken"
            if got != st[1] and self.kind(path) is not None:
                raise FtpError(f"{path}: read back {len(got)} B, wrote {len(st[1])} B")
        return "made"

    def publish(self, path, data):
        """an atomic hand-over when the server can rename (a reader never sees half a command)"""
        if self.kind(path) is not None:
            raise PendingTrigger(f"{path} is already there: the last command is still unread")
        if self.rename_ok is not False:
            tmp = f"{path}.{uuid.uuid4().hex}.tmp"
            self.write_new(tmp, data)
            try:
                if self.kind(path) is not None:
                    raise PendingTrigger(f"{path} appeared before rename")
                self._t().rename(tmp, path)
                self.rename_ok = True
                return "renamed"
            except RenameUnsupported:
                self.rename_ok = False
            finally:
                if self.read_state(tmp) == ("file", data):
                    self.unlink(tmp)
        self.make_trigger(path, ("file", data))
        return "stored"

    def set_state(self, path, st):
        """make the path hold st exactly (None, ('dir',), ('file', bytes)); verified"""
        cur = self.read_state(path)
        if cur == st:
            return False
        if cur is not None and (st is None or cur[0] != st[0]):
            (self.rmdir if cur[0] == "dir" else self.unlink)(path)
        if st is None:
            return True
        if st[0] == "dir":
            self.mkdir(path)
        else:
            self.replace_file(path, st[1])
        if self.read_state(path) != st:
            raise FtpError(f"{path}: not {state_repr(st)} after the change")
        return True


# ====================================================================== the journal
class Journal:
    """purposes: owner (undo at the end), trigger (an edge: never made again, removed only while still ours),
    cleanup (intentional, reported, not undone)"""

    def __init__(self, ftp, path=None, say=print):
        self.ftp, self.path, self.say = ftp, Path(path) if path else None, say
        self.entries = []

    def _save(self):
        if self.path:
            self.path.parent.mkdir(parents=True, exist_ok=True)
            tmp = self.path.with_suffix(".tmp")
            tmp.write_text(json.dumps([dict(e, before=state_json(e["before"]), after=state_json(e["after"]))
                                       for e in self.entries], indent=1), encoding="utf-8")
            tmp.replace(self.path)

    @classmethod
    def load(cls, ftp, path, say=print):
        j = cls(ftp, path, say)
        with contextlib.suppress(FileNotFoundError):
            for e in json.loads(Path(path).read_text(encoding="utf-8")):
                e["before"], e["after"] = state_unjson(e["before"]), state_unjson(e["after"])
                j.entries.append(e)
        return j

    def begin_menu(self):
        # Persist the narrow action window so a watchdog kill cannot lose the baseline.
        snap = {p: state_json(v) for p, v in menu_snapshot(self.ftp).items()}
        self.entries.append(dict(path="@menu", purpose="menu", before=None, after=None,
                                 snapshot=snap, done=False))
        self._save()

    def record_menu(self):
        marker = next((e for e in reversed(self.entries) if e["purpose"] == "menu" and not e.get("reverted")), None)
        if marker is None:
            return
        before = {p: state_unjson(v) for p, v in marker["snapshot"].items()}
        after = menu_snapshot(self.ftp)
        for path in sorted(before.keys() | after.keys()):
            old, new = before.get(path), after.get(path)
            if old != new:
                self.entries.append(dict(path=path, before=old, after=new, purpose="owner", why="menu",
                                         done=True, excluded=new is not None and new[0] == "file"))
        marker["reverted"] = True
        self._save()

    def exclusions(self):
        return {e["path"] for e in self.entries if e.get("excluded")}

    def change(self, path, after, purpose="owner", why=""):
        if path in self.exclusions():
            raise FtpError(f"{path}: concurrent edit preserved")
        before = self.ftp.read_state(path)
        previous = next((e for e in reversed(self.entries) if e["path"] == path
                         and not e.get("reverted") and e["purpose"] == "owner"), None)
        if previous and previous["after"] != before:
            previous["excluded"] = True
            self._save()
            raise FtpError(f"{path}: changed since last write, left alone")
        if before == after and purpose != "trigger":
            return False
        if purpose == "trigger" and before is not None:
            raise PendingTrigger(f"{path} is already there ({state_repr(before)}): an unread request - not replayed")
        e = {"path": path, "before": before, "after": after, "purpose": purpose, "why": why, "done": False,
             "t": time.strftime("%H:%M:%S")}
        self.entries.append(e)
        self._save()  # written down before the change: a kill in the middle still leaves the record
        try:
            if purpose == "trigger" and after is not None:
                e["made"] = (self.ftp.publish(path, after[1]) if path == PAD_FILE
                             else self.ftp.make_trigger(path, after))
            else:
                self.ftp.set_state(path, after)
        except Exception as exc:
            if isinstance(exc, PendingTrigger):
                e["excluded"] = True
            e["failed"] = True
            self._save()
            raise
        e["done"] = True
        self._save()
        return True

    def switch(self, name, on, purpose="owner", why=""):
        return self.change(SW + name, ("dir",) if on else None, purpose, why)

    def restore(self, exclude=(), start=0):
        """newest first; returns {'restored', 'consumed', 'kept_concurrent', 'cleanup', 'failed'} lists"""
        rep = {"restored": [], "consumed": [], "kept_concurrent": [], "cleanup": [], "failed": []}
        self.record_menu()
        blocked = set(exclude) | self.exclusions()
        retry = set()
        for e in reversed(self.entries[start:]):
            if e["path"] in retry:
                continue
            if e["path"] in blocked:
                e["excluded"] = True
                rep["kept_concurrent"].append(f"{e['path']}: excluded")
                continue
            if e.get("reverted"):
                continue
            if e["purpose"] == "cleanup":
                rep["cleanup"].append(f"{e['path']}: {state_repr(e['before'])} -> {state_repr(e['after'])}")
                continue
            try:
                cur = self.ftp.read_state(e["path"])
                if e["purpose"] == "trigger":
                    if cur is None:
                        e["reverted"] = True
                        rep["consumed"].append(f"{e['path']}: taken by the module")
                    elif cur == e["after"]:
                        self.ftp.set_state(e["path"], None)  # still ours and unread: taken back, never made again
                        e["reverted"] = True
                        rep["restored"].append(f"{e['path']}: unread trigger removed")
                    else:
                        e["excluded"] = True
                        blocked.add(e["path"])
                        rep["kept_concurrent"].append(f"{e['path']}: now {state_repr(cur)} - not ours")
                    continue
                if cur == e["before"]:
                    e["reverted"] = True
                    rep["restored"].append(f"{e['path']}: already {state_repr(cur)}")
                elif cur == e["after"]:
                    self.ftp.set_state(e["path"], e["before"])
                    e["reverted"] = True
                    rep["restored"].append(f"{e['path']}: {state_repr(cur)} -> {state_repr(e['before'])}"
                                           + ("" if e["done"] else " (after a failed change)"))
                else:
                    e["excluded"] = True
                    blocked.add(e["path"])
                    rep["kept_concurrent"].append(
                        f"{e['path']}: now {state_repr(cur)}, wrote {state_repr(e['after'])} - someone else changed it")
            except Exception as ex:
                retry.add(e["path"])
                rep["failed"].append(f"{e['path']}: {type(ex).__name__}: {ex}")
        self._save()
        return rep

    def pending(self):
        return [e for e in self.entries if e["purpose"] != "cleanup" and not e.get("reverted") and not e.get("excluded")]


# ====================================================================== logs
class LogTail:
    def __init__(self, ftp, path, start_at_end=True):
        self.ftp, self.path, self.off, self.text = ftp, path, 0, ""
        if start_at_end:
            self.off = self.ftp.size(path) or 0

    def poll(self):
        size = self.ftp.size(self.path)
        if size is None:
            return ""
        if size < self.off:
            self.off = 0  # a new session rewrote it
        if size == self.off:
            return ""
        raw = self.ftp.read(self.path, self.off)
        self.off += len(raw)
        new = raw.decode("utf-8", "replace")
        self.text += new
        return new

    def mark(self):
        self.poll()
        self.text = ""


# ====================================================================== the pad and the menu
PAD = {"open": (0x400 | 0x800 | 0x100000, 300), "down": (0x40, 120), "up": (0x10, 120), "left": (0x80, 120),
       "right": (0x20, 120), "cross": (0x4000, 120), "circle": (0x2000, 120), "r1": (0x800, 150)}
# menu_draw.h md_build_pages (F4): MAIN = Preset, Mode, Frame gen, Multiplier, Generator, RCAS, Color, Tuning,
# Upscaling (8), Patches - a true open starts at page 0 row 0, Up wraps to the last rows
ROUTE_UPSCALING = "open,wait:1000,up*2,cross,wait:800"
# page 4 on a Base with both K inputs: 0 Upscaler, 1 Hybrid finish, 2 Output, 3 Render (K inputs 720 then 1080)
ROUTE_RENDER_720_TO_1080 = "down*3,right,wait:1800,circle,wait:300,circle"
ROUTE_RENDER_1080_TO_720 = "down*3,left,wait:1800,circle,wait:300,circle"
ROUTE_HYBRID_TO_DIRECT = "left,wait:1800,circle,wait:300,circle"
ROUTE_LEAVE_UPSCALING = "circle,wait:300,circle"  # page 4 -> main row 8 -> closed (a third Circle reaches the game)
RE_MENU = re.compile(r"^menu: (opened|closed) \(opens (\d+)", re.M)


class PadError(Exception):
    pass


class Pad:
    def __init__(self, ftp, sleep, clock, say=print, journal=None):
        self.journal = journal or Journal(ftp)
        self.ftp, self.sleep, self.clock, self.say = ftp, sleep, clock, say
        self.worker = LogTail(ftp, WORKER_LOG, start_at_end=False)
        self.open, self.opens, self.cmds = False, 0, 0
        self._scan(self.worker.poll())
        self.on = bool(re.search(r"^pad: test commands on", self.worker.text, re.M))

    def _scan(self, text):
        for m in RE_MENU.finditer(text):
            self.open, self.opens = m.group(1) == "opened", int(m.group(2))

    def refresh(self):
        new = self.worker.poll()
        self._scan(new)
        if re.search(r"^pad: test commands on", new, re.M):
            self.on = True
        return new

    def press(self, name):
        if not self.on:
            raise PadError("no 'pad: test commands on' in this session's worker log: /data/ps5-fg-testpad was not "
                           "there at the module's start (pad commands are ignored)")
        mask, ms = PAD[name]
        cmd = f"press {mask:x} {ms}"
        self.refresh()
        t0 = self.clock()
        start = len(self.journal.entries)
        try:
            self.journal.change(PAD_FILE, ("file", (cmd + "\n").encode()), "trigger", cmd)
        except FtpError as exc:
            self.ftp.reconnect()
            log = self.refresh()
            raise PadError(f"{exc}: stopped without replay, ack observed={cmd in log}") from exc
        how = self.journal.entries[-1]["made"]
        seen, ack = False, None
        while self.clock() - t0 < 3.0:
            self.sleep(0.25)
            new = self.refresh()
            if not seen and self.ftp.kind(PAD_FILE) is None:
                seen = True
            m = re.search(r'^pad: command "' + re.escape(cmd) + r'[^"]*" -> (\w+)', new, re.M)
            if m:
                ack = m.group(1)
            if seen and ack:
                break
        if not seen:
            self.journal.restore(start=start)
            raise PadError(f"pad command {cmd!r} not taken in 3 s ({how}; the file is still there)")
        self.journal.entries[start]["reverted"] = True
        self.journal._save()
        if ack != "active":
            raise PadError(f"pad command {cmd!r} taken but not acknowledged as active (ack {ack!r})")
        self.cmds += 1
        rest = max(1.0, ms / 1000.0 + 0.7) - (self.clock() - t0)
        if rest > 0:
            self.sleep(rest)

    def route(self, route):
        for tok in [t.strip() for t in route.split(",") if t.strip()]:
            name, _, rep = tok.partition("*")
            for _ in range(int(rep or 1)):
                if name.startswith("wait:"):
                    self.sleep(int(name[5:]) / 1000.0)
                    continue
                if name not in PAD:
                    raise PadError(f"route token {name!r} not known")
                if name == "open":
                    self.refresh()
                    if self.open:
                        raise PadError("the menu is open already: a route starts from a closed menu")
                    before = self.opens
                    self.press("open")
                    self._wait_menu(True, before)
                else:
                    self.press(name)

    def _wait_menu(self, want_open, opens_before=None, timeout=4.0):
        t0 = self.clock()
        while self.clock() - t0 < timeout:
            self.refresh()
            if self.open == want_open and (not want_open or self.opens > (opens_before or 0)):
                return
            self.sleep(0.25)
        raise PadError(f"the menu did not {'open' if want_open else 'close'} (no fresh 'menu: "
                       f"{'opened' if want_open else 'closed'}' line)")

    def expect_closed(self):
        self._wait_menu(False)

    def resync(self):
        """closed -> open (the rows re-read from the switches) -> closed"""
        self.route("open,wait:800")
        self.press("circle")
        try:
            self.expect_closed()
        except PadError:
            self.refresh()
            if not self.open:
                return
            self.press("circle")
            self.expect_closed()


# ====================================================================== packs
def pack_inventory(ftp):
    """{key: path or None} - a K pair may also come as its w32 bundle"""
    inv = {}
    hx = ftp.entries("/data/helixsr", missing_ok=True)
    ls = ftp.entries("/data/ps5-lsfg", missing_ok=True)
    for key, (_, (lw, lh, ow, oh)) in PACKS.items():
        got = None
        for pat in (K_PACK, K_PACK_W32):
            p = pat.format(lw=lw, lh=lh, ow=ow, oh=oh)
            e = hx.get(p.rsplit("/", 1)[1])
            if e and not e[0] and e[1] > 0:
                got = p
                break
        inv[key] = got
    for key, p in FILE_PACKS.items():
        d = hx if p.startswith("/data/helixsr/") else ls
        e = d.get(p.rsplit("/", 1)[1])
        inv[key] = p if e and not e[0] and e[1] > 0 else None
    return inv


def crash_lines(lines, pid, start=0, end=None):
    """Only attributed signals, exits or reporter events are conclusive."""
    out = []
    for line in lines[start:end]:
        if "the game closed" in line.lower() and "pid" not in line.lower():
            out.append(line)
            continue
        if not (RE_PID_SIGNAL.search(line) or RE_CRS.search(line) or RE_NORMAL_CLOSE.search(line)
                or re.search(r"\b(?:exited|terminated)\b", line, re.I)):
            continue
        ids = re.findall(r"\bpid\s*[:= ]\s*(\d+)", line, re.I)
        if pid and ids == [str(pid)]:
            out.append(line)
    return out
