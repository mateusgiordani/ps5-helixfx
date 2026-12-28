# SPDX-License-Identifier: GPL-3.0-only
"""Host checks. Run with Python -B, and --packs for local BYOF fixtures."""
import os
import re
import struct
import subprocess
import sys
import unittest
from unittest.mock import patch as environment

import f8_tables
from patch_f4_nt import MASKS, POST_IDS, patch

PACKS = "--packs" in sys.argv
if PACKS:
    sys.argv.remove("--packs")


def sample(bindings=(34,38,33)):
    w = [0x07230203,0x10600,0,512,0]
    for slot in bindings:
        w += [4<<16|71,slot,33,slot,4<<16|71,slot,34,0,
              4<<16|61,1,slot+100,slot,4<<16|99,slot+100,44,45]
    return struct.pack(f"<{len(w)}I", *w)


class TestNT(unittest.TestCase):
    def test_masks(self):
        for key,slots in MASKS.items():
            raw = sample()
            result = patch(raw,key)
            for slot in (33,34,38):
                selected = slot in slots
                ins = struct.pack("<4I",(4+selected)<<16|99,slot+100,44,45)
                self.assertIn(ins+(struct.pack("<I",0x4000) if selected else b""),result)
            self.assertEqual(len(result),len(raw)+4*len(slots))
            with self.assertRaises(ValueError):
                patch(result,key)

    def test_reject(self):
        for raw in (sample((35,)),sample((33,33,38)),sample()[:-4],sample()[:-1],
                    sample()+bytes(4),sample().replace(b"\0\6\1\0",b"\0\5\1\0",1),
                    sample().replace(struct.pack("<3I",34,34,0),struct.pack("<3I",34,34,1))):
            with self.assertRaises(ValueError):
                patch(raw)

    def test_rcas(self):
        self.assertEqual(len(patch(sample((2,)),rcas=True)),len(sample((2,)))+4)
        with self.assertRaises(ValueError):
            patch(sample(),rcas=True)

    def test_guard(self):
        with environment.dict(os.environ,F4_NT="1"):
            with self.assertRaises(ValueError):
                f8_tables.generate_f8(external=True,comparison=f8_tables.root/"artifacts/external-f8-heap")

    @unittest.skipUnless(PACKS,"requires local private F8 assets")
    def test_packs(self):
        assets = f8_tables.root/"artifacts"
        ref = assets/"external-f8-heap"
        shaders = f8_tables.graphics_data()
        for key in ("control",*MASKS):
            dest = assets/"f4-nt-test"/("check-"+key)
            dest.mkdir(parents=True,exist_ok=True)
            for name in ("f4_exp.spv","f4_rcas.spv","f4_hist.spv"):
                (dest/name).write_bytes((ref/name).read_bytes())
            with environment.dict(os.environ,F4_NT=str(int(key!="control")),F4_NT_BINDINGS=key):
                f8_tables.generate_f8(comparison=dest,external=True)
            lite = "fsr4-f8-lite.f4bin"
            self.assertEqual((dest/lite).read_bytes(),(ref/lite).read_bytes())
            hdr = (dest/"fsr4_f4_data.h").read_text()
            full = (dest/"fsr4-f8-full.f4bin").read_bytes()
            if key=="control":
                self.assertEqual(hdr,(ref/"fsr4_f4_data.h").read_text())
                self.assertEqual(full,(ref/"fsr4-f8-full.f4bin").read_bytes())
            magic,version,family,size,h = struct.unpack_from("<8sIIQQ",full)
            self.assertEqual((magic,version,family,size),(b"F4PS5B01",1,1,len(full)-32))
            self.assertIn(f"#define F4_PACK_1_HASH {h}ull",hdr)
            self.assertIn(f"#define F4_PACK_1_SIZE {size}u",hdr)
            count = posts = 0
            for ident,offset in re.findall(r"static const uint32_t (f8_spv_\d+)\[2\]=\{\d+u,(\d+)u\}",hdr):
                start = int(offset)
                if not start:
                    continue
                count += 1
                data = shaders[int(ident.split("_")[-1])]
                if ident in POST_IDS and key!="control":
                    data = patch(data,key)
                    subprocess.run(["spirv-val","--target-env","vulkan1.3","-"],input=data,check=True)
                if full[start:start+len(data)]!=data or start%16:
                    self.fail(ident)
                words = re.findall(r","+ident+r",(\d+)u,",hdr)
                self.assertTrue(words and all(int(n)*4==len(data) for n in words))
                if ident in POST_IDS:
                    posts += len(words)
            self.assertEqual((count,posts),(42,12))


if __name__=="__main__":
    unittest.main()
