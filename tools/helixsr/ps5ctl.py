# SPDX-License-Identifier: GPL-3.0-only
"""ps5ctl - one command line for driving the PS5 test loop (made for agents and people alike).

Everything goes through what the console already runs: the ELF loader (9021), ftpsrv (2121) and the klog server
(3232). Nothing is read from the screen: logs, switches, snapshots and captures are files on the console.

  status                         ports, game running?, the module's status line, switches that are on
  close | launch                 close / start the game (gameclose.elf / gamelaunch.elf through the ELF loader)
  send ELF [--wait S]            send a payload, print what it says
  cycle ELF [--until RE]         close the game, send the payload, start the game, wait for the module's log
  upscaler NAME [--render R] [--out O]
                                 NAME: helixsr fsr4 fsr4full taa off; R: 720 1080 native; O: 4k 1440
  on NAME... | off NAME...       switches. NAME with a dot -> /data/helixsr/NAME (file), a bare word -> /data/ps5-fg-NAME
                                 (folder, as the menu makes them), a path starting with / -> as is
  pulse NAME                     off, wait, on (the .request switches fire on the rising edge)
  log NAME [--tail N] [--grep RE] [--new]
                                 NAME: f4 worker loader events helixsr lsfg or a remote path; --new: only what was
                                 added since the last `log --new` of that file (kept in artifacts/ps5ctl/state.json)
  wait NAME --until RE [--timeout S]
                                 wait for a NEW line (written after the command started) matching RE
  snapshot [--out DIR]           HDR probe: pulse hdr.request, wait for the new /data/helixsr/hdr-*.hxp, download it
  compare [--out DIR]            the menu's "Capture comparison" set: start it, wait for done=1, download the folder
  pad enable | pad CMD...        controller through the module (padhook.inc): `pad enable` (then restart the game),
                                 `pad press 4000 200` (cross), `pad set 200 128 1500` (turn right), `pad stop`...
  klog [--seconds S] [--grep RE] the kernel log for S seconds
  ls PATH | get REMOTE [LOCAL] | put LOCAL REMOTE | rm REMOTE

The console's address: --host, PS5_HOST or native/tools/local.json ("host"). Exit code 0 = done, 1 = failed or timed
out, so a script can chain steps.
"""
import argparse, ftplib, io, json, re, socket, sys, time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
STATE_DIR = ROOT / "artifacts" / "ps5ctl"
sys.path.insert(0, str(ROOT / "native" / "tools"))
import localcfg  # noqa: E402

FTP_PORT, ELF_PORT, KLOG_PORT = 2121, 9021, 3232
LOGS = {
    "f4": "/data/ps5-framegen-logs/ps5-fsr4-f4.txt",
    "worker": "/data/ps5-framegen-logs/ps5-worker.txt",
    "loader": "/data/ps5-framegen-logs/ps5-fg-loader.txt",
    "events": "/data/ps5-framegen-logs/ps5-fg-events.txt",
    "helixsr": "/data/ps5-framegen-logs/helixsr.txt",
    "lsfg": "/data/ps5-framegen-logs/ps5-lsfg-run.txt",
    "status": "/data/ps5-fg-status.txt",
}
PAD_FILE = "/data/ps5-framegen-logs/ps5-fg-pad.txt"
PAD_FLAG = "/data/ps5-fg-testpad"
HX_DIR = "/data/helixsr"
COMPARE_GO = "/data/ps5-fg-compare-go"
COMPARE_DIR = "/data/ps5-fg-compare"
UPSCALERS = ["taa", "fsr4", "fsr4full", "helixsr"]
HOST = None


def say(*a):
    print(*a, flush=True)


def fail(msg):
    say("FAILED: " + msg)
    raise SystemExit(1)


# ---------------------------------------------------------------- FTP (ftpsrv quirks: DELE/RMD may answer 226)
class Ftp:
    def __init__(self):
        self.f = ftplib.FTP()
        self.f.connect(HOST, FTP_PORT, timeout=20)
        self.f.login()
        self.f.set_pasv(True)

    def close(self):
        try:
            self.f.quit()
        except ftplib.all_errors + (OSError, EOFError):
            pass

    def __enter__(self):
        return self

    def __exit__(self, *a):
        self.close()

    def ls(self, path):
        """[(name, is_dir, size, 'Mon DD HH:MM')] - '.' and '..' left out; [] when the folder is missing"""
        lines = []
        try:
            self.f.retrlines("LIST " + path, lines.append)
        except ftplib.all_errors:
            return []
        out = []
        for l in lines:
            p = l.split(None, 8)
            if len(p) < 9 or p[8] in (".", ".."):
                continue
            out.append((p[8], l.startswith("d"), int(p[4]) if p[4].isdigit() else 0, " ".join(p[5:8])))
        return out

    def exists(self, path):
        d, n = path.rsplit("/", 1)
        return any(e[0] == n for e in self.ls(d or "/"))

    def size(self, path):
        d, n = path.rsplit("/", 1)
        for e in self.ls(d or "/"):
            if e[0] == n:
                return e[2]
        return None

    def read(self, path, offset=0):
        b = io.BytesIO()
        try:
            self.f.retrbinary("RETR " + path, b.write, rest=offset or None)
        except ftplib.error_perm:
            if not offset:
                raise
            b = io.BytesIO()  # no REST support: read all, cut here
            self.f.retrbinary("RETR " + path, b.write)
            return b.getvalue()[offset:]
        return b.getvalue()

    def write(self, path, data):
        self.rm(path)  # STOR does not truncate on this server
        self.f.storbinary("STOR " + path, io.BytesIO(data))

    def rm(self, path):
        for cmd in ("DELE ", "RMD "):
            try:
                self.f.sendcmd(cmd + path)
            except ftplib.all_errors:
                pass

    def mkdir(self, path):
        try:
            self.f.sendcmd("MKD " + path)
        except ftplib.all_errors:
            pass

    def get_tree(self, remote, local):
        local.mkdir(parents=True, exist_ok=True)
        n = 0
        for name, is_dir, size, _ in self.ls(remote):
            if is_dir:
                n += self.get_tree(remote + "/" + name, local / name)
            else:
                (local / name).write_bytes(self.read(remote + "/" + name))
                n += 1
        return n


def switch_path(name):
    if name.startswith("/"):
        return name, name.startswith("/data/ps5-fg-") and "." not in name.rsplit("/", 1)[1]
    if "." in name:
        return HX_DIR + "/" + name, False
    return "/data/ps5-fg-" + name, True


def set_switch(ftp, name, on):
    path, folder = switch_path(name)
    if on:
        ftp.mkdir(path) if folder else ftp.write(path, b"1")
    else:
        ftp.rm(path)
    return path


def log_path(name):
    return LOGS.get(name, name)


def state_load():
    try:
        return json.loads((STATE_DIR / "state.json").read_text())
    except (OSError, ValueError):
        return {}


def state_save(s):
    STATE_DIR.mkdir(parents=True, exist_ok=True)
    (STATE_DIR / "state.json").write_text(json.dumps(s, indent=1))


def port_open(port, timeout=3):
    try:
        socket.create_connection((HOST, port), timeout=timeout).close()
        return True
    except OSError:
        return False


# ---------------------------------------------------------------- ELF loader
def send_elf(path, wait=20.0, quiet=False):
    data = Path(path).read_bytes()
    try:
        s = socket.create_connection((HOST, ELF_PORT), timeout=10)
    except OSError as e:
        fail(f"the ELF loader on port {ELF_PORT} does not answer ({e}) - start it on the console")
    s.sendall(data)
    try:
        s.shutdown(socket.SHUT_WR)
    except OSError:
        pass
    s.settimeout(wait)
    out = b""
    try:
        while True:
            c = s.recv(65536)
            if not c:
                break
            out += c
            if not quiet:
                sys.stdout.write(c.decode("utf-8", "replace"))
                sys.stdout.flush()
    except (socket.timeout, OSError):
        pass
    s.close()
    say(f"sent {Path(path).name} ({len(data)} bytes)")
    return out.decode("utf-8", "replace")


def gamectl_elf(which):
    p = STATE_DIR / f"game{which}.elf"
    if not p.exists():
        fail(f"{p} missing - build it from native/patch/gamectl.c (see docs/helixsr/README.md, ps5ctl)")
    return p


# ---------------------------------------------------------------- waiting on logs
def wait_line(name, pattern, timeout, ftp=None, start=None):
    path, pat = log_path(name), re.compile(pattern)
    own = ftp is None
    ftp = ftp or Ftp()
    try:
        base = ftp.size(path) if start is None else start
        base = base or 0
        t0 = time.time()
        while time.time() - t0 < timeout:
            size = ftp.size(path)
            if size is not None:
                if size < base:
                    base = 0  # a new session rewrote the file
                if size > base:
                    text = ftp.read(path, base).decode("utf-8", "replace")
                    for l in text.splitlines():
                        if pat.search(l):
                            return l
            time.sleep(2)
        return None
    finally:
        if own:
            ftp.close()


# ---------------------------------------------------------------- commands
def cmd_status(a):
    ports = {p: port_open(p) for p in (FTP_PORT, ELF_PORT, KLOG_PORT)}
    say(f"host {HOST}: ftp {'up' if ports[FTP_PORT] else 'DOWN'}, elf loader {'up' if ports[ELF_PORT] else 'DOWN'},"
        f" klog {'up' if ports[KLOG_PORT] else 'DOWN'}")
    if not ports[FTP_PORT]:
        return 1
    with Ftp() as f:
        data = f.ls("/data")
        hx = f.ls(HX_DIR)
        st = f.read(LOGS["status"]).decode("utf-8", "replace").strip() if f.exists(LOGS["status"]) else "(none)"
        lo = f.read(LOGS["loader"]).decode("utf-8", "replace").splitlines()[-3:] if f.exists(LOGS["loader"]) else []
        logs = {k: e for k in ("f4", "worker") for e in f.ls(LOGS[k].rsplit("/", 1)[0]) if e[0] == LOGS[k].rsplit("/", 1)[1]}
    say("status line: " + st)
    if lo:
        say("loader log ends: " + " | ".join(l.strip()[:160] for l in lo))
    for k, e in logs.items():
        say(f"log {k}: {e[2]} bytes, {e[3]}")
    say("switches: " + (" ".join(n[len("ps5-fg-"):] for n, d, _, _ in data if d and n.startswith("ps5-fg-")) or "(none)"))
    say("helixsr: " + (" ".join(n for n, d, _, _ in hx if n.endswith((".on", ".request"))) or "(no .on/.request)"))
    snaps = sorted((n for n, _, _, _ in hx if n.startswith("hdr-")), key=lambda n: int(re.sub(r"\D", "", n) or 0))
    say(f"snapshots: {len(snaps)}" + (f", newest {snaps[-1]}" if snaps else ""))
    return 0


def cmd_send(a):
    send_elf(a.elf, a.wait)
    return 0


def cmd_close(a):
    for attempt in range(3):  # the loader sometimes drops the payload's last lines: ask again, it says if it is gone
        out = send_elf(gamectl_elf("close"), 30)
        if "closed after" in out or "nothing to close" in out:
            return 0
        time.sleep(3)
    return 1


def cmd_launch(a):
    out = send_elf(gamectl_elf("launch"), 15)
    return 0 if ("= 0" in out or "already running" in out) else 1


class Payload:
    """A payload sent to the ELF loader whose output is read in the background. The socket stays open until the
    payload ends: the loader hands it the socket as stdout, and a closed socket could end it on its next print."""

    def __init__(self, path):
        import threading
        data = Path(path).read_bytes()
        try:
            self.s = socket.create_connection((HOST, ELF_PORT), timeout=10)
        except OSError as e:
            fail(f"the ELF loader on port {ELF_PORT} does not answer ({e}) - start it on the console")
        self.s.sendall(data)
        try:
            self.s.shutdown(socket.SHUT_WR)
        except OSError:
            pass
        self.s.settimeout(None)
        self.text, self.ended = "", False
        say(f"sent {Path(path).name} ({len(data)} bytes)")
        threading.Thread(target=self._read, daemon=True).start()

    def _read(self):
        buf = b""
        try:
            while True:
                c = self.s.recv(65536)
                if not c:
                    break
                buf += c
                *lines, buf = buf.split(b"\n")
                for l in lines:
                    t = l.decode("utf-8", "replace")
                    self.text += t + "\n"
                    say("  | " + t[:220])
        except OSError:
            pass
        self.ended = True

    def wait_for(self, words, timeout):
        t0 = time.time()
        while time.time() - t0 < timeout:
            for w in words:
                if w in self.text:
                    return w
            if self.ended:
                return None
            time.sleep(0.3)
        return None


def confirm_closed(seconds=40):
    """The shell can report the app gone before its process has ended (\"closed after 0 ms\"); a launch on top of
    that rebooted the console once (2026-12-18). Wait, then ask gameclose again until it says there is nothing."""
    t0 = time.time()
    time.sleep(8)
    while time.time() - t0 < seconds:
        out = send_elf(gamectl_elf("close"), 30, quiet=True)
        if "nothing to close" in out:
            return True
        time.sleep(5)
    return False


def cmd_cycle(a):
    if cmd_close(a) != 0:
        fail("the game did not close")
    if not confirm_closed():
        fail("the game still shows as running - not launching on top of it")
    say("game confirmed closed")
    with Ftp() as f:
        f.rm(log_path(a.log))  # this run's log starts empty: an old session's lines cannot match
    pl = Payload(a.elf)
    w = pl.wait_for(["launch it now", "Waiting up to", "ps5-fg: done"], 90)
    if w != "launch it now" and w != "Waiting up to":
        fail("the payload did not get to its launch wait (see the lines above)")
    time.sleep(1)
    if cmd_launch(a) != 0:
        fail("the game did not start")
    w = pl.wait_for(["ps5-fg: done", "did not complete", "no game process became hookable"], 180)
    if w != "ps5-fg: done" or "did not complete" in pl.text or "no game process" in pl.text:
        fail("the launch hook did not take (see the payload's lines above)")
    say(f"payload hooked the game; waiting up to {a.timeout:.0f} s for /{a.until}/ in {a.log} ...")
    line = wait_line(a.log, a.until, a.timeout, start=0)
    if not line:
        fail("timed out - the module's log never showed it (the game may wait on its title screen: try `pad`)")
    say("ready: " + line.strip()[:200])
    return 0


def cmd_upscaler(a):
    with Ftp() as f:
        for u in UPSCALERS:
            set_switch(f, "upscaler-" + u, False)
        if a.name != "off":
            set_switch(f, "upscaler-taa", True)  # FSR4 / FSR4 FULL / HelixSR ride on GAME TAA
            if a.name != "taa":
                set_switch(f, "upscaler-" + a.name, True)
        if a.render:
            set_switch(f, "render-720", a.render == "720")
            set_switch(f, "render-1080", a.render == "1080")
        if a.out:
            set_switch(f, "output-4k", a.out == "4k")
        set_switch(f, "upscale-keep", True)  # else the module clears them at the next launch
    say(f"upscaler {a.name}" + (f", render {a.render}" if a.render else "") + (f", output {a.out}" if a.out else "")
        + " (live in a few seconds; a render/output change goes through the game's reset)")
    return 0


def cmd_onoff(a, on):
    with Ftp() as f:
        for n in a.names:
            say(("on  " if on else "off ") + set_switch(f, n, on))
    return 0


def cmd_pulse(a):
    with Ftp() as f:
        set_switch(f, a.name, False)
        time.sleep(a.gap)
        say("pulsed " + set_switch(f, a.name, True))
    return 0


def cmd_log(a):
    path = log_path(a.name)
    st = state_load()
    with Ftp() as f:
        size = f.size(path)
        if size is None:
            fail(f"{path} does not exist")
        off = 0
        if a.new:
            off = st.get(path, 0)
            if off > size:
                off = 0
        text = f.read(path, off).decode("utf-8", "replace")
    if a.new:
        st[path] = size
        state_save(st)
    lines = text.splitlines()
    if a.grep:
        r = re.compile(a.grep)
        lines = [l for l in lines if r.search(l)]
    if a.tail:
        lines = lines[-a.tail:]
    say("\n".join(lines) if lines else "(nothing)")
    return 0


def cmd_wait(a):
    line = wait_line(a.name, a.until, a.timeout)
    if not line:
        fail(f"no new line matching /{a.until}/ in {log_path(a.name)} after {a.timeout:.0f} s")
    say(line)
    return 0


def cmd_snapshot(a):
    with Ftp() as f:
        before = {n for n, _, _, _ in f.ls(HX_DIR) if n.startswith("hdr-")}
        set_switch(f, "hdr.request", False)
        time.sleep(1.5)
        set_switch(f, "hdr.request", True)
        t0, last = time.time(), None
        while time.time() - t0 < a.timeout:
            new = [(n, s) for n, _, s, _ in f.ls(HX_DIR) if n.startswith("hdr-") and n not in before]
            if new:
                n, s = new[0]
                if last == (n, s) and s > 0:
                    out = Path(a.out)
                    out.mkdir(parents=True, exist_ok=True)
                    (out / n).write_bytes(f.read(HX_DIR + "/" + n))
                    say(f"snapshot {n} ({s} bytes) -> {out / n}")
                    return 0
                last = (n, s)
            time.sleep(2)
    fail("no new snapshot - is HelixSR the live upscaler at 720p with the probe build?")


def cmd_compare(a):
    with Ftp() as f:
        before = {n for n, d, _, _ in f.ls(COMPARE_DIR) if d}
        f.mkdir(COMPARE_GO)
        say("comparison set started (camera still; each upscaler settles ~120 frames, 40 s a step at 4K) ...")
        t0, stamp = time.time(), None
        while time.time() - t0 < a.timeout:
            if stamp is None:
                new = sorted(n for n, d, _, _ in f.ls(COMPARE_DIR) if d and n not in before)
                stamp = new[-1] if new else None
            if stamp:
                m = COMPARE_DIR + "/" + stamp + "/manifest.txt"
                if f.exists(m):
                    text = f.read(m).decode("utf-8", "replace")
                    if "done=1" in text:
                        out = Path(a.out) / stamp
                        n = f.get_tree(COMPARE_DIR + "/" + stamp, out)
                        say(text.strip().splitlines()[-1])
                        say(f"{n} files -> {out}")
                        return 0
            time.sleep(5)
    fail("the comparison set did not finish")


def cmd_pad(a):
    if not a.words:
        fail("pad needs a command: enable | disable | press MASK MS | set RX RY MS | move LX LY MS | ...")
    with Ftp() as f:
        if a.words[0] == "enable":
            f.mkdir(PAD_FLAG)
            say(f"{PAD_FLAG} made - read at module start: restart the game (or `cycle`) for it to work")
        elif a.words[0] == "disable":
            f.rm(PAD_FLAG)
            say(f"{PAD_FLAG} removed (off from the next launch)")
        else:
            if not f.exists(PAD_FLAG):
                say(f"note: {PAD_FLAG} is missing - the module ignores pad commands (`pad enable`, then restart)")
            f.write(PAD_FILE, (" ".join(a.words) + "\n").encode())
            say("pad: " + " ".join(a.words) + " (taken at the next poll, every 500 ms)")
    return 0


def cmd_klog(a):
    r = re.compile(a.grep) if a.grep else None
    try:
        s = socket.create_connection((HOST, KLOG_PORT), timeout=5)
    except OSError as e:
        fail(f"klog {KLOG_PORT}: {e}")
    s.settimeout(1.0)
    buf, t0 = b"", time.time()
    while time.time() - t0 < a.seconds:
        try:
            c = s.recv(65536)
            if not c:
                break
            buf += c
            *lines, buf = buf.split(b"\n")
            for l in lines:
                t = l.decode("utf-8", "replace")
                if not r or r.search(t):
                    say(t)
        except socket.timeout:
            continue
    s.close()
    return 0


def cmd_ls(a):
    with Ftp() as f:
        for n, d, s, t in f.ls(a.path):
            say(f"{'d' if d else '-'} {s:>12} {t}  {n}")
    return 0


def cmd_get(a):
    with Ftp() as f:
        local = Path(a.local or Path(a.remote).name)
        if local.is_dir():
            local = local / Path(a.remote).name
        local.write_bytes(f.read(a.remote))
    say(f"{a.remote} -> {local} ({local.stat().st_size} bytes)")
    return 0


def cmd_put(a):
    with Ftp() as f:
        f.write(a.remote, Path(a.local).read_bytes())
        say(f"{a.local} -> {a.remote} ({f.size(a.remote)} bytes on the console)")
    return 0


def cmd_rm(a):
    with Ftp() as f:
        f.rm(a.remote)
    say("removed " + a.remote)
    return 0


def main():
    global HOST
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--host", default=None)
    sp = ap.add_subparsers(dest="cmd", required=True)
    sp.add_parser("status")
    p = sp.add_parser("send"); p.add_argument("elf"); p.add_argument("--wait", type=float, default=20.0)
    sp.add_parser("close"); sp.add_parser("launch")
    p = sp.add_parser("cycle"); p.add_argument("elf"); p.add_argument("--wait", type=float, default=15.0)
    p.add_argument("--log", default="f4"); p.add_argument("--until", default=r"module start")
    p.add_argument("--timeout", type=float, default=240.0)
    p = sp.add_parser("upscaler"); p.add_argument("name", choices=UPSCALERS + ["off"])
    p.add_argument("--render", choices=["720", "1080", "native"]); p.add_argument("--out", choices=["4k", "1440"])
    p = sp.add_parser("on"); p.add_argument("names", nargs="+")
    p = sp.add_parser("off"); p.add_argument("names", nargs="+")
    p = sp.add_parser("pulse"); p.add_argument("name"); p.add_argument("--gap", type=float, default=1.5)
    p = sp.add_parser("log"); p.add_argument("name"); p.add_argument("--tail", type=int, default=0)
    p.add_argument("--grep"); p.add_argument("--new", action="store_true")
    p = sp.add_parser("wait"); p.add_argument("name"); p.add_argument("--until", required=True)
    p.add_argument("--timeout", type=float, default=120.0)
    p = sp.add_parser("snapshot"); p.add_argument("--out", default=str(STATE_DIR / "snapshots"))
    p.add_argument("--timeout", type=float, default=60.0)
    p = sp.add_parser("compare"); p.add_argument("--out", default=str(STATE_DIR / "compare"))
    p.add_argument("--timeout", type=float, default=600.0)
    p = sp.add_parser("pad"); p.add_argument("words", nargs=argparse.REMAINDER)
    p = sp.add_parser("klog"); p.add_argument("--seconds", type=float, default=10.0); p.add_argument("--grep")
    p = sp.add_parser("ls"); p.add_argument("path")
    p = sp.add_parser("get"); p.add_argument("remote"); p.add_argument("local", nargs="?")
    p = sp.add_parser("put"); p.add_argument("local"); p.add_argument("remote")
    p = sp.add_parser("rm"); p.add_argument("remote")
    # Git Bash turns /data/... into C:/Program Files/Git/data/... - take it back (or set MSYS_NO_PATHCONV=1)
    argv = [re.sub(r"^[A-Za-z]:/.*?/Git(/data(/.*)?)$", r"\1", x.replace("\\", "/")) for x in sys.argv[1:]]
    a = ap.parse_args(argv)
    HOST = localcfg.require_host(a.host)
    fn = {"status": cmd_status, "send": cmd_send, "close": cmd_close, "launch": cmd_launch, "cycle": cmd_cycle,
          "upscaler": cmd_upscaler, "on": lambda a: cmd_onoff(a, True), "off": lambda a: cmd_onoff(a, False),
          "pulse": cmd_pulse, "log": cmd_log, "wait": cmd_wait, "snapshot": cmd_snapshot, "compare": cmd_compare,
          "pad": cmd_pad, "klog": cmd_klog, "ls": cmd_ls, "get": cmd_get, "put": cmd_put, "rm": cmd_rm}[a.cmd]
    try:
        return fn(a) or 0
    except re.error as e:
        fail(f"bad regular expression: {e}")
    except (OSError, EOFError, ftplib.Error) as e:
        fail(f"{type(e).__name__}: {e}")


if __name__ == "__main__":
    sys.exit(main())
