# SPDX-License-Identifier: GPL-3.0-only
from contextlib import redirect_stdout
from io import StringIO
from pathlib import Path
from tempfile import TemporaryDirectory
from types import SimpleNamespace
import unittest
from unittest.mock import patch

import pack_hxkbin as pack


class Publication(unittest.TestCase):
    def test_interrupt_and_retry(self):
        with TemporaryDirectory() as tmp:
            dest = Path(tmp) / "k.hxbin"
            with patch.object(pack.os, "fsync", side_effect=OSError):
                with self.assertRaises(OSError):
                    pack.publish(dest, b"test")
            with patch.object(Path, "read_bytes", return_value=b"short"):
                with self.assertRaises(OSError):
                    pack.publish(dest, b"test")
            self.assertEqual(list(dest.parent.iterdir()), [])
            pack.publish(dest, b"test")
            with self.assertRaises(FileExistsError):
                pack.publish(dest, b"other")
            self.assertEqual(dest.read_bytes(), b"test")
            self.assertEqual(list(dest.parent.iterdir()), [dest])

    def test_supported_only(self):
        with TemporaryDirectory() as tmp:
            root = Path(tmp)
            args = SimpleNamespace(folder=root, out=root/"out", wave32=True, nt=False,
                                   ro_weights=True, validator=None, kernels=None)
            for _, lh, _, oh in [*pack.PINS, (1920, 1080, 3840, 2160)]:
                folder = root / f"frame-{lh}-{oh}"
                folder.mkdir()
                (folder / "frames.bin").touch()
            with patch.object(pack, "build", return_value=b"test") as build, redirect_stdout(StringIO()) as log:
                self.assertEqual(pack.batch(args), len(pack.PINS))
                self.assertEqual([call.args[5] for call in build.call_args_list], list(pack.PINS))
                self.assertIn("frame-1080-2160: unsupported", log.getvalue())
                self.assertEqual(pack.batch(args), len(pack.PINS))
                self.assertEqual(len(list(args.out.iterdir())), len(pack.PINS))

    def test_caps(self):
        pack.check_size(pack.PART_CAP, pack.CAP - pack.PART_CAP)
        for size, pos in ((0, 0), (21, 0), (pack.PART_CAP+4, 0), (20, pack.CAP-16)):
            with self.assertRaises(ValueError):
                pack.check_size(size, pos)

    def test_no_links(self):
        if pack.os.name == "nt":
            return
        with TemporaryDirectory() as tmp, patch.object(pack, "rename_exclusive", return_value=False), \
                patch.object(pack.os, "link", side_effect=OSError), patch.object(pack.os, "umask", side_effect=AssertionError):
            dest = Path(tmp) / "k.hxbin"
            pack.publish(dest, b"test")
            with self.assertRaises(FileExistsError):
                pack.publish(dest, b"new")
            self.assertEqual(dest.read_bytes(), b"test")
