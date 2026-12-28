#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""analyze_upscalers.py - lossless IQ analysis of PS5 F4v scanouts (64KB_R_X .raw, 3840x2176x4 bytes).

Decodes every .raw under the input folder(s) to a lossless RGB PNG with the proven detiler of
artifacts/ps5ctl/showcase-capture-01/detile_all.py, then:

  * A vs A' drift    bookend pairs (capture_all_upscalers.py run.json, or --pair a,b) prove the scene stood still
  * overview sheet   every mode, downscaled, labelled
  * ROI sheets       3x and 4x nearest-neighbour crops of every ROI, one row per mode (fine lettering: --roi)
  * metrics          per mode, full frame and per ROI: Laplacian variance (sharpness), Sobel edge energy,
                     halo / ringing overshoot past the reference's local 5x5 range, PSNR-Y and SSIM-Y vs the
                     reference (ROCKSTAR NATIVE when present)
  * flags            the manifest's menu= stats= banner= layers (drawn INTO an F4v shot), kind, bytes, ups

Only valid frames are scored: run.json shots with ok and valid (a finish fallback, an invalid or failed shot is
listed under "excluded" with its reason); in a loose folder every manifest is checked (header w=3840 h=2160
tile=64KB_R_X bytes=33423360, img kind=real bytes=33423360 without FAILED=, done=1 images=1 failed=0, no menu /
stats / banner layer) and the raw's length before it is decoded. The frame identity comes from the manifest's
"capture" line (render / post / family / variant), the status after the write from "post_write_status". Native K 4K
(11_ / native_k_4k) is a launch-only diagnostic: never the ROCKSTAR NATIVE reference.

usage:
  python analyze_upscalers.py IN_DIR [IN_DIR...] --out OUT_DIR [--ref KEY] [--pair A,B] [--roi name:x,y,w,h ...]
  python analyze_upscalers.py --self-test            (synthetic tiled frames: detiler round trip + metric sanity)

IN_DIR: a capture_all_upscalers.py run folder (run.json + <key>/00-shot-real.raw + manifest.txt), a folder of
<key>/00-shot-real.raw, or a folder of <key>.raw (+ <key>.manifest.txt). Keys sort as given in run.json, else by name.
numpy + Pillow: the system ones, else artifacts/klog/libs of the repo (found from --repo or the default path).
"""
import argparse
import hashlib
import json
import math
import re
import sys
import time
from pathlib import Path

DEFAULT_REPO = Path(__file__).resolve().parents[2]


def _import_libs(repo):
    try:
        import numpy
        import PIL
        del numpy, PIL  # only probing
    except ImportError:
        libs = Path(repo) / "artifacts" / "klog" / "libs"
        if libs.is_dir():
            sys.path.insert(0, str(libs))


W, H, H_ALLOC = 3840, 2160, 2176
RAW_BYTES = W * H_ALLOC * 4  # 33,423,360
np = Image = ImageDraw = None
_INDEX = None


def load_libs(repo):
    global np, Image, ImageDraw
    _import_libs(repo)
    import numpy as _np
    from PIL import Image as _Image, ImageDraw as _ImageDraw
    np, Image, ImageDraw = _np, _Image, _ImageDraw


# ------------------------------------------------------------------ the detiler (detile_all.py, verified on PS5 shots)
def _detile4_x(x):
    x &= 127
    return ((x << 2) & 0x0C) ^ ((x << 5) & 0x380) ^ ((x << 4) & 0x400) ^ ((x << 6) & 0x800) ^ ((x << 9) & 0xA000)


def _detile4_y(y):
    y &= 127
    return ((y << 4) & 0x70) ^ ((y << 5) & 0xF00) ^ ((y << 9) & 0x1000) ^ ((y << 8) & 0x4000)


def tile_index():
    """texel index in the raw for every (y, x) of the 3840x2160 picture (64 KiB tiles of 128x128 texels)"""
    global _INDEX
    if _INDEX is None:
        xs = np.arange(W, dtype=np.int64)
        ys = np.arange(H, dtype=np.int64)
        dx = np.array([_detile4_x(x) for x in range(128)], dtype=np.int64)[xs & 127]
        dy = np.array([_detile4_y(y) for y in range(128)], dtype=np.int64)[ys & 127]
        tile_x = (xs >> 7) * 65536
        tile_y = (ys >> 7) * (W // 128) * 65536
        _INDEX = (tile_y[:, None] + tile_x[None, :] + (dx[None, :] ^ dy[:, None])) >> 2
    return _INDEX


def detile(raw_bytes):
    if len(raw_bytes) != RAW_BYTES:
        raise ValueError(f"raw is {len(raw_bytes)} bytes, a 4K 64KB_R_X scanout is {RAW_BYTES}")
    tex = np.frombuffer(raw_bytes, dtype=np.uint32)
    rgba = tex[tile_index()].view(np.uint8).reshape(H, W, 4)
    return np.ascontiguousarray(rgba[:, :, :3])


def retile(rgb):
    """the inverse (self-test only): an RGB picture into a 64KB_R_X raw"""
    tex = np.zeros(W * H_ALLOC, dtype=np.uint32)
    rgba = np.zeros((H, W, 4), dtype=np.uint8)
    rgba[:, :, :3] = rgb
    rgba[:, :, 3] = 255
    tex[tile_index().ravel()] = rgba.reshape(-1, 4).view(np.uint32).ravel()
    return tex.tobytes()


# ------------------------------------------------------------------ inputs
def parse_kv(line):
    d = {}
    for tok in line.split():
        if "=" in tok:
            k, v = tok.split("=", 1)
            d.setdefault(k, v)
    return d


def parse_manifest(text):
    """F4v (fsr4_f4v.inc): header f4k=, img=, capture, post_write_status, done=; 'status ' is the v1.4.4 form"""
    out = {"img": {}, "imgs": [], "capture": {}, "post_status": {}, "status": {}, "done": {}, "head": {},
           "steps": []}
    for line in text.splitlines():
        if line.startswith("img="):
            out["imgs"].append(parse_kv(line))
            out["img"] = out["img"] or out["imgs"][-1]
        elif line.startswith("capture "):
            out["capture"] = parse_kv(line[8:])
        elif line.startswith("post_write_status "):
            out["post_status"] = parse_kv(line[len("post_write_status "):])
        elif line.startswith("status "):
            out["status"] = parse_kv(line[7:])
        elif line.startswith("done="):
            out["done"] = parse_kv(line)
        elif line.startswith("f4k="):
            out["head"] = parse_kv(line)
        elif line.startswith("step "):
            out["steps"].append(line.strip())
    if not out["status"]:
        out["status"] = out["post_status"]
    return out


def frame_problems(m, raw_name, raw_len, clean=False):
    """why a frame may not be scored ([] = valid); m: parse_manifest() or None (no manifest: the length only)"""
    probs = []
    if raw_len != RAW_BYTES:
        probs.append(f"raw is {raw_len} bytes, a 4K 64KB_R_X scanout is {RAW_BYTES}")
    if m is None:
        return probs
    h = m["head"]
    want = {"w": str(W), "h": str(H), "tile": "64KB_R_X", "bytes": str(RAW_BYTES)}
    if not h:
        probs.append("no f4k= header")
    for k, v in want.items():
        if h and h.get(k) != v:
            probs.append(f"header {k}={h.get(k)} (want {v})")
    if h.get("hdr") not in (None, "0"):
        probs.append(f"header hdr={h.get('hdr')} (an HDR scanout: not decoded as 8-bit RGB)")
    imgs = [i for i in m["imgs"] if i.get("file") == raw_name]
    im = imgs[0] if imgs else {}
    m["img"] = im
    if len(imgs) != 1:
        probs.append("expected one img= line matching filename")
    elif clean and im.get("clean") != "1":
        probs.append("expected clean=1")
    else:
        if im.get("kind") != "real":
            probs.append(f"kind={im.get('kind')}")
        if im.get("bytes") not in (None, str(RAW_BYTES)):
            probs.append(f"img bytes={im.get('bytes')}")
        if any(k.startswith("FAILED") for k in im) or "FAILED" in " ".join(f"{k}={v}" for k, v in im.items()):
            probs.append("img line says FAILED")
        for k in ("menu", "stats", "banner"):
            if im.get(k) != "0":
                probs.append(f"{k}={im.get(k)} drawn into the shot")
    d = m["done"]
    if not d:
        probs.append("no done= line")
    elif d.get("done") != "1" or d.get("failed") != "0" or d.get("images") in (None, "0"):
        probs.append(f"done={d.get('done')} images={d.get('images')} failed={d.get('failed')}")
    probs += [f"failed step: {s}" for s in m["steps"] if "failed=" in s]
    return probs


def is_native_k_4k(key):
    return bool(re.match(r"11(_|$)", key) or re.search(r"native_k_4k|native.k.4k", key, re.I))


def parse_roi(spec, taken=()):
    """name:x,y,w,h inside 3840x2160, w and h > 0; names unique and not auto<N> (reserved)"""
    name, sep, v = spec.partition(":")
    name = name.strip()
    if not sep or not re.fullmatch(r"[A-Za-z0-9_.-]+", name):
        raise ValueError(f"--roi {spec!r}: want name:x,y,w,h")
    if re.fullmatch(r"auto\d+", name):
        raise ValueError(f"--roi {spec!r}: auto<N> names are kept for the automatic ROIs")
    if name in taken or name == "full":
        raise ValueError(f"--roi {spec!r}: the name {name!r} is used twice (or is 'full')")
    try:
        x, y, w, h = (int(t) for t in v.split(","))
    except ValueError:
        raise ValueError(f"--roi {spec!r}: x,y,w,h must be 4 integers") from None
    if w <= 0 or h <= 0 or x < 0 or y < 0 or x + w > W or y + h > H:
        raise ValueError(f"--roi {spec!r}: not inside {W}x{H} with a positive size")
    return name, (x, y, w, h)


def find_frames(dirs, excluded=None):
    """([(key, raw_path, manifest_path|None)] in run order, meta, pairs, ref); excluded: {key: reason} filled in"""
    frames, meta, pairs, ref = [], {}, [], None
    excluded = {} if excluded is None else excluded
    for d in dirs:
        d = Path(d)
        run = d / "run.json"
        if run.exists():
            j = json.loads(run.read_text(encoding="utf-8"))
            for m in j.get("shots", []):
                if not (m.get("ok") and m.get("valid", True) and m.get("raw")):
                    why = m.get("error") or "; ".join(m.get("problems") or []) or "not ok"
                    if m.get("finish_fallback"):
                        why = f"finish fallback: {m['finish_fallback']}"
                    excluded[m["key"]] = {"why": why, "clean": m.get("clean"),
                                          "finish_fallback": m.get("finish_fallback")}
                    continue
                meta[m["key"]] = dict(m, require_clean=j.get("options", {}).get("clean", False))
                p = d / m["raw"]
                mf = d / m["manifest"] if m.get("manifest") else None
                if not mf or not mf.is_file():
                    excluded[m["key"]] = {"why": "missing run manifest"}
                    continue
                frames.append((m["key"], p, mf))
            pairs += [tuple(p) for p in j.get("bookends", [])]
            ref = ref or j.get("reference")
            continue
        found = []
        for p in sorted(d.rglob("*.raw")):
            if p.name.startswith("00-shot-"):
                key = p.parent.name
                mf = p.parent / "manifest.txt"
            else:
                key = p.stem
                mf = p.with_name(p.stem + ".manifest.txt")
            found.append((key, p, mf if mf.exists() else None))
        frames += found
    seen, out = set(), []
    for k, p, mf in frames:
        if k in seen:
            raise SystemExit(f"two frames are called {k!r}: give one folder per run")
        seen.add(k)
        out.append((k, p, mf))
    return out, meta, pairs, ref


# ------------------------------------------------------------------ metrics (Y = Rec.709 luma of the display values)
def luma(rgb):
    f = rgb.astype(np.float32) / 255.0
    return 0.2126 * f[..., 0] + 0.7152 * f[..., 1] + 0.0722 * f[..., 2]


def box(a, r):
    """mean over a (2r+1)^2 window, edges clamped (integral image)"""
    p = np.pad(a.astype(np.float64), r + 1, mode="edge")
    c = p.cumsum(0).cumsum(1)
    k = 2 * r + 1
    s = c[k:, k:] - c[:-k, k:] - c[k:, :-k] + c[:-k, :-k]
    return (s[: a.shape[0], : a.shape[1]] / (k * k)).astype(np.float32)


def minmax5(a):
    """local min and max over 5x5"""
    lo = a.copy()
    hi = a.copy()
    p = np.pad(a, 2, mode="edge")
    h, w = a.shape
    for dy in range(5):
        for dx in range(5):
            s = p[dy:dy + h, dx:dx + w]
            np.minimum(lo, s, out=lo)
            np.maximum(hi, s, out=hi)
    return lo, hi


def laplacian_var(y):
    l = -4 * y[1:-1, 1:-1] + y[:-2, 1:-1] + y[2:, 1:-1] + y[1:-1, :-2] + y[1:-1, 2:]
    return float(np.var(l)) * 1e4


def sobel_energy(y):
    gx = (y[:-2, 2:] + 2 * y[1:-1, 2:] + y[2:, 2:]) - (y[:-2, :-2] + 2 * y[1:-1, :-2] + y[2:, :-2])
    gy = (y[2:, :-2] + 2 * y[2:, 1:-1] + y[2:, 2:]) - (y[:-2, :-2] + 2 * y[:-2, 1:-1] + y[:-2, 2:])
    return float(np.mean(np.sqrt(gx * gx + gy * gy)))


def psnr(a, b):
    mse = float(np.mean((a.astype(np.float64) - b.astype(np.float64)) ** 2))
    return 99.0 if mse <= 1e-12 else 10.0 * math.log10(1.0 / mse)


def ssim(a, b, r=3):
    c1, c2 = 0.01 ** 2, 0.03 ** 2
    ma, mb = box(a, r), box(b, r)
    va = box(a * a, r) - ma * ma
    vb = box(b * b, r) - mb * mb
    cab = box(a * b, r) - ma * mb
    s = ((2 * ma * mb + c1) * (2 * cab + c2)) / ((ma * ma + mb * mb + c1) * (va + vb + c2))
    return float(np.mean(s))


def overshoot(y, ref_lo, ref_hi, edges):
    """how far y goes past the reference's local 5x5 range, on the reference's edge pixels (halo / ringing):
    mean and p99.9 in 1/255 units, and the share of edge pixels past it by more than 4/255"""
    e = np.maximum(0.0, np.maximum(y - ref_hi, ref_lo - y))[edges]
    if e.size == 0:
        return {"halo_mean": 0.0, "halo_p999": 0.0, "halo_px_pct": 0.0}
    return {"halo_mean": round(float(e.mean()) * 255, 3), "halo_p999": round(float(np.percentile(e, 99.9)) * 255, 2),
            "halo_px_pct": round(100.0 * float((e > 4 / 255).mean()), 3)}


def self_overshoot(y):
    """no reference: how far each pixel stands outside the range of its 8 neighbours' 5x5 min / max at 2 px (ringing
    proxy) - kept only as a relative number between modes of one scene"""
    lo, hi = minmax5(y)
    return float(np.mean(np.maximum(0.0, y - box(y, 2)) * (hi - lo))) * 1e4


def score(rgb, ref_rgb=None, rect=None):
    x0, y0, w, h = rect or (0, 0, rgb.shape[1], rgb.shape[0])
    yv = luma(rgb[y0:y0 + h, x0:x0 + w])
    m = {"lap_var": round(laplacian_var(yv), 3), "sobel": round(sobel_energy(yv), 5),
         "ring_self": round(self_overshoot(yv), 4)}
    if ref_rgb is not None:
        ry = luma(ref_rgb[y0:y0 + h, x0:x0 + w])
        lo, hi = minmax5(ry)
        edges = (hi - lo) > (24 / 255)
        m.update({"psnr_y": round(psnr(yv, ry), 3), "ssim_y": round(ssim(yv, ry), 5)})
        m.update(overshoot(yv, lo, hi, edges))
    return m


def drift(a, b):
    d = np.abs(a.astype(np.int16) - b.astype(np.int16))
    dm = d.max(axis=2)
    return {"max_abs": int(dm.max()), "mean_abs": round(float(d.mean()), 4),
            "px_gt2_pct": round(100.0 * float((dm > 2).mean()), 4), "px_gt8_pct": round(100.0 * float((dm > 8).mean()), 4),
            "psnr_y": round(psnr(luma(a), luma(b)), 2), "identical": bool(dm.max() == 0)}


def auto_rois(rgb, n=4, size=(240, 135)):
    """the n busiest non-overlapping windows of the reference (Sobel energy), away from the borders and the top-left
    corner where the stats overlay / HUD sit; a starting point - give --roi for the badge you mean"""
    yv = luma(rgb[::2, ::2])
    gx = np.abs(np.diff(yv, axis=1))[:-1, :]
    gy = np.abs(np.diff(yv, axis=0))[:, :-1]
    g = gx + gy
    bw, bh = size[0] // 2, size[1] // 2
    hh, ww = g.shape[0] // bh, g.shape[1] // bw
    blocks = g[: hh * bh, : ww * bw].reshape(hh, bh, ww, bw).mean(axis=(1, 3))
    blocks[:2, :] = blocks[-2:, :] = 0
    blocks[:, :2] = blocks[:, -2:] = 0
    blocks[: hh // 3, : ww // 3] = 0  # stats overlay / minimap corner
    out = []
    for _ in range(n):
        j, i = np.unravel_index(int(np.argmax(blocks)), blocks.shape)
        if blocks[j, i] <= 0:
            break
        out.append((f"auto{len(out) + 1}", (int(i * bw * 2), int(j * bh * 2), size[0], size[1])))
        blocks[max(0, j - 1):j + 2, max(0, i - 1):i + 2] = 0
    return out


# ------------------------------------------------------------------ sheets
def _font():
    from PIL import ImageFont
    for f in ("arial.ttf", "DejaVuSans.ttf"):
        try:
            return ImageFont.truetype(f, 22)
        except OSError:
            pass
    return ImageFont.load_default()


def overview_sheet(imgs, out, cols=3, scale=4):
    keys = list(imgs)
    tw, th = W // scale, H // scale
    rows = (len(keys) + cols - 1) // cols
    sheet = Image.new("RGB", (cols * tw, rows * (th + 30)), (16, 16, 16))
    dr, font = ImageDraw.Draw(sheet), _font()
    for n, k in enumerate(keys):
        x, y = (n % cols) * tw, (n // cols) * (th + 30)
        sheet.paste(Image.fromarray(imgs[k]).resize((tw, th), Image.LANCZOS), (x, y + 30))
        dr.text((x + 6, y + 4), k, fill=(255, 255, 255), font=font)
    sheet.save(out)


def roi_sheet(imgs, rois, zoom, out, flags):
    keys = list(imgs)
    font = _font()
    cw = [r[2] * zoom for _, r in rois]
    ch = max(r[3] for _, r in rois) * zoom
    lab = 260
    sheet = Image.new("RGB", (lab + sum(cw) + 8 * len(rois), 34 + len(keys) * (ch + 8)), (16, 16, 16))
    dr = ImageDraw.Draw(sheet)
    x = lab
    for (name, (rx, ry, rw, rh)), w in zip(rois, cw):
        dr.text((x + 4, 6), f"{name} {rx},{ry} {rw}x{rh} x{zoom}", fill=(255, 220, 90), font=font)
        x += w + 8
    for n, k in enumerate(keys):
        y = 34 + n * (ch + 8)
        dr.text((6, y + 4), k, fill=(255, 255, 255), font=font)
        if flags.get(k):
            dr.text((6, y + 32), flags[k], fill=(255, 90, 90), font=font)
        x = lab
        for (name, (rx, ry, rw, rh)), w in zip(rois, cw):
            crop = Image.fromarray(imgs[k][ry:ry + rh, rx:rx + rw]).resize((rw * zoom, rh * zoom), Image.NEAREST)
            sheet.paste(crop, (x, y))
            x += w + 8
    sheet.save(out)


# ------------------------------------------------------------------ main
def analyze(dirs, out, ref_key=None, pairs=(), rois=(), n_auto=4, write_png=True):
    t0 = time.time()
    out = Path(out)
    (out / "png").mkdir(parents=True, exist_ok=True)
    imgs, info, flags, errors = {}, {}, {}, []
    excluded = {}
    frames, meta, run_pairs, run_ref = find_frames(dirs, excluded)
    for key, raw, mf in frames:
        m = parse_manifest(mf.read_text(encoding="utf-8", errors="replace")) if mf else None
        raw_len = raw.stat().st_size if raw.exists() else -1
        probs = frame_problems(m, raw.name, raw_len, meta.get(key, {}).get("require_clean")) if raw_len >= 0 else [f"{raw} is missing"]
        if mf is None and raw_len == RAW_BYTES:
            errors.append(f"{key}: no manifest - decoded on its length alone (layers / kind not known)")
        if probs:  # checked BEFORE decoding: a wrong length / tiling / layer never reaches the metrics
            excluded[key] = {"why": "; ".join(probs), "clean": (m or {}).get("img", {}).get("clean"),
                             "finish_fallback": meta.get(key, {}).get("finish_fallback")}
            print(f"  EXCLUDED {key}: {excluded[key]['why']}", flush=True)
            continue
        m = m or {"img": {}, "status": {}, "capture": {}, "post_status": {}}
        b = raw.read_bytes()
        rgb = detile(b)
        imgs[key] = rgb
        im, cap, st = m["img"], m["capture"], m["status"]
        layers = {k: im.get(k) for k in ("menu", "stats", "banner")}
        render = cap.get("render") or st.get("rin")  # the capture line is the frame's identity; the status is later
        post = cap.get("post") or st.get("rout")
        info[key] = {"raw": str(raw), "raw_sha256": hashlib.sha256(b).hexdigest(), "bytes": len(b),
                     "manifest": str(mf) if mf else None, "layers": layers, "kind": im.get("kind"),
                     "clean": im.get("clean"), "path": im.get("path"), "rsrc": im.get("rsrc"), "stage": im.get("stage"),
                     "render": render, "post": post, "family": cap.get("family"), "variant": cap.get("variant"),
                     "capture_n": cap.get("n"), "applied": cap.get("applied"),
                     "ups_after": st.get("ups"), "rin_after": st.get("rin"), "rout_after": st.get("rout"),
                     "finish_fallback": meta.get(key, {}).get("finish_fallback"),
                     "mean_rgb": [round(float(v), 2) for v in rgb.reshape(-1, 3).mean(0)]}
        if cap and st and (st.get("rin"), st.get("rout")) != (cap.get("render"), cap.get("post")):
            flags[key] = f"status after the write {st.get('rin')}/{st.get('rout')} != captured {render}/{post}"
        if key in meta:
            info[key]["capture"] = {k: meta[key].get(k) for k in ("mode", "stats", "chain", "vram", "finish")
                                    if k in meta[key]}
        if write_png:
            p = out / "png" / f"{key}.png"
            Image.fromarray(rgb).save(p, compress_level=6)
            info[key]["png"] = str(p)
            info[key]["png_sha256"] = hashlib.sha256(p.read_bytes()).hexdigest()
        if float(rgb.std()) < 1.0:
            errors.append(f"{key}: the picture is flat (std {rgb.std():.2f}) - not a game frame?")
        print(f"  decoded {key}: mean {info[key]['mean_rgb']} layers {layers} {flags.get(key, '')}", flush=True)
    for k, e in excluded.items():
        errors.append(f"{k}: excluded - {e['why']}")
    if not imgs:
        raise SystemExit("no valid 4K scanout to score" + (f" ({len(excluded)} excluded)" if excluded else ""))
    ref_key = ref_key or run_ref
    if ref_key and is_native_k_4k(ref_key):
        errors.append(f"reference {ref_key!r} is Native K 4K (a launch-only diagnostic), not ROCKSTAR NATIVE")
        ref_key = None
    if ref_key and ref_key not in imgs:
        errors.append(f"reference {ref_key!r} is not among the valid frames; scoring without one")
        ref_key = None
    if not ref_key:
        cand = [k for k in imgs if not is_native_k_4k(k) and re.search(r"^00_|rockstar|ups_off|native", k, re.I)]
        ref_key = cand[0] if cand else None
    ref = imgs[ref_key] if ref_key else None
    checked, names = [], set()
    for n, r in rois:  # the same rules as --roi, for callers passing tuples
        n, r = parse_roi(f"{n}:{','.join(str(int(v)) for v in r)}", names)
        names.add(n)
        checked.append((n, r))
    rois = checked
    if n_auto:
        rois += auto_rois(ref if ref is not None else imgs[next(iter(imgs))], n_auto)
    if not rois:
        errors.append("no ROI: give --roi name:x,y,w,h (the automatic ones found nothing busy)")
    res = {"reference": ref_key, "rois": {n: r for n, r in rois}, "frames": info, "excluded": excluded,
           "drift": {}, "metrics": {}, "errors": errors}
    for a, b in list(run_pairs) + [tuple(p) for p in pairs]:
        if a in imgs and b in imgs:
            res["drift"][f"{a}|{b}"] = d = drift(imgs[a], imgs[b])
            print(f"  drift {a} vs {b}: {d}", flush=True)
        else:
            errors.append(f"bookend pair {a},{b}: a frame is missing or excluded")
    for key, rgb in imgs.items():
        r = ref if (ref is not None and key != ref_key) else None
        m = {"full": score(rgb, r)}
        for name, rect in rois:
            m[name] = score(rgb, r, rect)
        res["metrics"][key] = m
        print(f"  scored {key}: {m['full']}", flush=True)
    overview_sheet(imgs, out / "overview.png")
    if rois:
        roi_sheet(imgs, rois, 3, out / "roi_x3.png", flags)
        roi_sheet(imgs, rois, 4, out / "roi_x4.png", flags)
    (out / "metrics.json").write_text(json.dumps(res, indent=1), encoding="utf-8")
    write_md(res, out / "metrics.md")
    print(f"done in {time.time() - t0:.1f} s: {len(imgs)} frames, {len(errors)} errors -> {out}", flush=True)
    for e in errors:
        print("  ERROR " + e)
    return res


def write_md(res, path):
    L = [f"# Upscaler IQ - reference `{res['reference']}`", ""]
    if res["drift"]:
        L += ["## Scene stillness (A vs A')", "", "| pair | identical | max abs | mean abs | px >2 % | px >8 % | PSNR-Y |",
              "|---|---|---:|---:|---:|---:|---:|"]
        for k, d in res["drift"].items():
            L.append(f"| {k} | {d['identical']} | {d['max_abs']} | {d['mean_abs']} | {d['px_gt2_pct']} | "
                     f"{d['px_gt8_pct']} | {d['psnr_y']} |")
        L.append("")
    regions = ["full"] + list(res["rois"])
    for reg in regions:
        L += [f"## {reg}" + (f" {res['rois'][reg]}" if reg in res["rois"] else ""), "",
              "| mode | Laplacian var | Sobel | PSNR-Y | SSIM-Y | halo mean | halo p99.9 | halo px % | flags |",
              "|---|---:|---:|---:|---:|---:|---:|---:|---|"]
        for k, m in res["metrics"].items():
            v = m[reg]
            fl = res["frames"][k]["layers"]
            bad = ",".join(f"{a}={b}" for a, b in fl.items() if b not in (None, "0"))
            L.append(f"| {k} | {v['lap_var']} | {v['sobel']} | {v.get('psnr_y', '-')} | {v.get('ssim_y', '-')} | "
                     f"{v.get('halo_mean', '-')} | {v.get('halo_p999', '-')} | {v.get('halo_px_pct', '-')} | {bad} |")
        L.append("")
    if res.get("excluded"):
        L += ["## Excluded (not scored)", "", "| frame | why | clean | finish fallback |", "|---|---|---|---|"]
        for k, e in res["excluded"].items():
            L.append(f"| {k} | {str(e['why']).replace('|', '/')[:200]} | {e.get('clean')} | "
                     f"{e.get('finish_fallback') or ''} |")
        L.append("")
    if res["errors"]:
        L += ["## Errors", ""] + [f"- {e}" for e in res["errors"]]
    Path(path).write_text("\n".join(L) + "\n", encoding="utf-8")


def manifest(menu=0, stats=0, banner=0, img_bytes=RAW_BYTES, failed=0, tile="64KB_R_X"):
    """an F4v manifest as fsr4_f4v.inc writes it (self-test)"""
    return (f"f4k=1 build=v1.4.5 stamp=x set=shot hdr=0 w=3840 h=2160 alloc_h=2176 bytes={RAW_BYTES} tile={tile} "
            f"regfmt=0 want=real\n"
            f"img=00 file=00-shot-real.raw kind=real gidx=0 gens=0 seq=10 path=direct rsrc=game menu={menu} "
            f"stats={stats} banner={banner} clean=1 stage=fsr4pool pin_ms=5 bytes={img_bytes}"
            f"{' FAILED=written-1000' if img_bytes != RAW_BYTES else ''}\n"
            f"capture n=1 applied=1 family=3 variant=2 render=1280x720 post=2560x1440\n"
            f"post_write_status v=1 seq=13 fg=0 ups=helixsr_k rin=1280x720 rout=2560x1440\n"
            f"done=1 images={0 if failed else 1} failed={failed} total_ms=900\n")


def self_test(out):
    for bad in ("file=00-shot-real.raw", "menu=0", "stats=0", "banner=0", "clean=1"):
        assert frame_problems(parse_manifest(manifest().replace(bad, "")), "00-shot-real.raw", RAW_BYTES, True)
    """synthetic: a known picture through retile -> detile must come back byte for byte; a shifted copy must show
    drift; a blurred copy must lose sharpness and PSNR; a sharpened one must ring"""
    out = Path(out)
    rng = np.random.default_rng(7)
    base = (rng.random((H // 8, W // 8, 3)) * 255).astype(np.uint8).repeat(8, 0).repeat(8, 1)
    base[1000:1040, 1500:2300] = 250
    base[1010:1030, 1520:2280:6] = 10  # thin dark bars: "lettering"
    t = out / "selftest"
    for k, img in {"00_native": base, "01_same": base.copy(), "02_blur": None, "03_sharp": None, "04_shift": None}.items():
        if img is None:
            f = base.astype(np.float32)
            if k == "02_blur":
                img = np.stack([box(f[..., c], 1) for c in range(3)], -1)
            elif k == "03_sharp":
                img = f + 1.5 * (f - np.stack([box(f[..., c], 1) for c in range(3)], -1))
            else:
                img = np.roll(f, 1, axis=1)
            img = np.clip(img + 0.5, 0, 255).astype(np.uint8)
        (t / k).mkdir(parents=True, exist_ok=True)
        (t / k / "00-shot-real.raw").write_bytes(retile(img))
        (t / k / "manifest.txt").write_text(manifest())
    raw0 = (t / "00_native" / "00-shot-real.raw").read_bytes()
    assert np.array_equal(detile(raw0), base), "detiler round trip"
    # frames that must never be scored: an overlay, a short write, a wrong tiling, a failed trailer, Native K 4K ref
    bad = {"05_menu": manifest(menu=1), "06_short": manifest(img_bytes=1000, failed=1),
           "07_tile": manifest(tile="LINEAR"), "08_trailer": manifest(failed=1)}
    for k, mtxt in bad.items():
        (t / k).mkdir(parents=True, exist_ok=True)
        (t / k / "00-shot-real.raw").write_bytes(raw0 if k != "06_short" else raw0[:1000])
        (t / k / "manifest.txt").write_text(mtxt)
    t2 = out / "selftest-native4k"  # a folder of its own, read FIRST: its frame comes before 00_native
    (t2 / "11_native_k_4k_720").mkdir(parents=True, exist_ok=True)
    (t2 / "11_native_k_4k_720" / "00-shot-real.raw").write_bytes(raw0)
    (t2 / "11_native_k_4k_720" / "manifest.txt").write_text(manifest())
    for spec, word in (("a:0,0,0,10", "positive"), ("b:3800,0,100,10", "inside"), ("auto1:0,0,10,10", "auto"),
                       ("c:1,2,3", "integers"), ("nocolon", "name:")):
        try:
            parse_roi(spec)
            raise AssertionError(f"ROI {spec} accepted")
        except ValueError as e:
            assert word in str(e), (spec, e)
    try:
        parse_roi("bars:0,0,10,10", {"bars"})
        raise AssertionError("a duplicate ROI name accepted")
    except ValueError:
        pass
    # Native K 4K comes first and has "native" in its name, but it must never be chosen as the reference
    r0 = analyze([t2, t], out / "selftest-noref", n_auto=0, rois=[("bars", (1500, 990, 800, 60))], write_png=False)
    assert r0["reference"] == "00_native", r0["reference"]
    assert set(r0["excluded"]) == set(bad), r0["excluded"]
    assert "11_native_k_4k_720" in r0["metrics"] and "05_menu" not in r0["metrics"]
    assert r0["frames"]["00_native"]["render"] == "1280x720" and r0["frames"]["00_native"]["ups_after"] == "helixsr_k"
    r1 = analyze([t2, t], out / "selftest-ref11", ref_key="11_native_k_4k_720", n_auto=0,
                 rois=[("bars", (1500, 990, 800, 60))], write_png=False)
    assert r1["reference"] == "00_native" and any("launch-only" in e for e in r1["errors"])
    for k in bad:
        for f in (t / k).iterdir():
            f.unlink()
        (t / k).rmdir()
    # a run.json: shots not ok / not valid (a finish fallback) are excluded with their reason
    rj = {"shots": [{"key": "00_native", "ok": True, "valid": True, "raw": "00_native/00-shot-real.raw",
                     "manifest": "00_native/manifest.txt", "clean": "1"},
                    {"key": "02_blur", "ok": False, "error": "RuntimeError: x: finish fell back - LS1 not used",
                     "finish_fallback": "K Hybrid finish: LS1 not used (no pack) - EASU"},
                    {"key": "03_sharp", "ok": True, "valid": False, "problems": ["stats=1 drawn into the shot"],
                     "raw": "03_sharp/00-shot-real.raw", "manifest": "03_sharp/manifest.txt"}],
          "bookends": [], "reference": "00_native"}
    (t / "run.json").write_text(json.dumps(rj), encoding="utf-8")
    r2 = analyze([t], out / "selftest-run", n_auto=0, rois=[("bars", (1500, 990, 800, 60))], write_png=False)
    assert set(r2["metrics"]) == {"00_native"}, list(r2["metrics"])
    assert r2["excluded"]["02_blur"]["finish_fallback"].startswith("K Hybrid finish: LS1 not used")
    assert "stats=1" in r2["excluded"]["03_sharp"]["why"] and r2["frames"]["00_native"]["clean"] == "1"
    (t / "run.json").unlink()
    r = analyze([t], out / "selftest-out", ref_key="00_native", pairs=[("00_native", "01_same"), ("00_native", "04_shift")],
                rois=[("bars", (1500, 990, 800, 60))], n_auto=2)
    m = r["metrics"]
    assert r["drift"]["00_native|01_same"]["identical"], "identical pair"
    assert not r["drift"]["00_native|04_shift"]["identical"], "shift must drift"
    assert m["02_blur"]["full"]["lap_var"] < m["00_native"]["full"]["lap_var"] < m["03_sharp"]["full"]["lap_var"], "sharpness order"
    assert m["01_same"]["full"]["psnr_y"] == 99.0 and m["02_blur"]["full"]["psnr_y"] < 40, "psnr"
    assert m["03_sharp"]["bars"]["halo_p999"] > m["02_blur"]["bars"]["halo_p999"], "sharpening must ring more than blur"
    print("SELF-TEST OK")


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("inputs", nargs="*", type=Path)
    ap.add_argument("--out", type=Path)
    ap.add_argument("--ref", help="the reference key (default: run.json's, else a key with native/rockstar)")
    ap.add_argument("--pair", action="append", default=[], help="A,B bookend keys to check for drift")
    ap.add_argument("--roi", action="append", default=[], help="name:x,y,w,h in 3840x2160 pixels")
    ap.add_argument("--auto-rois", type=int, default=4)
    ap.add_argument("--no-png", action="store_true")
    ap.add_argument("--repo", type=Path, default=DEFAULT_REPO)
    ap.add_argument("--self-test", action="store_true")
    a = ap.parse_args()
    load_libs(a.repo)
    if a.self_test:
        return self_test(a.out or Path(__file__).resolve().parent / "out")
    if not a.inputs or not a.out:
        ap.error("IN_DIR and --out are needed")
    rois = []
    for r in a.roi:
        try:
            rois.append(parse_roi(r, {n for n, _ in rois}))
        except ValueError as e:
            ap.error(str(e))
    r = analyze(a.inputs, a.out, a.ref, [tuple(p.split(",", 1)) for p in a.pair], rois, a.auto_rois, not a.no_png)
    return 1 if r["errors"] else 0


if __name__ == "__main__":
    sys.exit(main() or 0)
