#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Opt-in C1 profiles. Edit only an isolated stage_tree snapshot."""
from pathlib import Path
import argparse

# f4_image is the internal allocator. Never apply this to imported game
# textures, transfer staging buffers, or the 8x8 dummy descriptor images.
TILES = """
    if (storage && sampled && w > 8 && h > 8 &&
        (fmt == VK_FORMAT_R16G16_SFLOAT || fmt == VK_FORMAT_R16G16B16A16_SFLOAT))
        ici.usage |= VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
"""
EXTENT = """
#include <string.h>
extern "C" __attribute__((used, visibility("hidden"))) char *hx_diag_extent(const char *name)
{
    static char extent[] = "8192";
    return name && strcmp(name, "PS5VK_MAX_EXTENT_2D") == 0 ? extent : nullptr;
}
"""
# Only the vendored physical-device object. Keep process environment and
# shader-cache lookup unchanged. Require the expected undefined reference.
ARCHIVE = """
mkdir -p "$O/driver/extent"
(
  cd "$O/driver/extent"
  "$AR" x ../libps5vk.ps5.a ps5vk_physical_device.o
  grep -aqF PS5VK_MAX_EXTENT_2D ps5vk_physical_device.o
  "$OBJCOPY" --redefine-sym getenv=hx_diag_extent ps5vk_physical_device.o
  grep -aqF hx_diag_extent ps5vk_physical_device.o
  "$AR" r ../libps5vk.ps5.a ps5vk_physical_device.o
)
"""


def stage(root, mode):
    root = Path(root).resolve()
    if mode not in ("base", "tiles", "extent", "both") or (root / ".git").exists():
        raise ValueError("expected a diagnostic profile and private staging root")
    changes = {}

    def insert(rel, anchor, snippet):
        path = (root / "native/m3b3" / rel).resolve()
        path.relative_to(root)
        src = path.read_text(encoding="utf8")
        if src.count(anchor) != 1 or snippet in src:
            raise ValueError(f"unexpected or already modified {path}")
        changes[path] = src.replace(anchor, anchor + snippet)

    if mode in ("tiles", "both"):
        insert("fsr4/fsr4_f4.inc",
               "(storage ? VK_IMAGE_USAGE_STORAGE_BIT : 0) | (sampled ? VK_IMAGE_USAGE_SAMPLED_BIT : 0);", TILES)
    if mode in ("extent", "both"):
        insert("build-lsfg.sh", 'cp "$VK/lib/libps5vk.ps5.a" "$O/driver/libps5vk.ps5.a"', ARCHIVE)
        source = (root / "native/m3b3/lsfg_test.cpp").resolve()
        source.relative_to(root)
        src = source.read_text(encoding="utf8")
        if "hx_diag_extent" in src:
            raise ValueError("already staged")
        changes[source] = src + EXTENT
    for path, source in changes.items():
        path.write_bytes(source.encode())


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("root", type=Path)
    parser.add_argument("mode", choices=("base", "tiles", "extent", "both"))
    args = parser.parse_args()
    if args.root.resolve() != Path("/tmp/tree").resolve():
        parser.error("run in build_wave32 private stage only")
    stage(args.root, args.mode)
