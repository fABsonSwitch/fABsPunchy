"""Set J3DS_SOURCE to additionally check the original Just 3D Stuffs ZIP."""
from io import BytesIO
import json
import os
from pathlib import Path
import struct
import sys
import unittest
from zipfile import ZipFile

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import j3ds_animation as frames


def schedule(spec):
    with ZipFile(BytesIO(), "w") as z:
        z.writestr("sample.png", frames._MAGIC + b"\0\0\0\rIHDR" + struct.pack(">II", 16, 32) + bytes(5))
        z.writestr("sample.png.mcmeta", json.dumps({"animation": spec}))
        return frames.pack_frames(z, "sample.png")


class AnimationTests(unittest.TestCase):
    def test_sequence(self):
        data = schedule({"frametime": 2, "frames": [0, {"index": 1, "time": 90}]})
        self.assertEqual(struct.unpack("<8H", data), (2, 1, 2, 0, 0, 2, 1, 90))

    def test_bounded(self):
        for spec in ({"frametime": 0}, {"frametime": .9}, {"frametime": True},
                     {"height": 7}, {"frames": [0]*257}, {"frames": [2]},
                     {"frames": [{"index": 0, "time": 65536}]}, {"width": 1, "height": 1}):
            with self.subTest(spec=spec), self.assertRaises(ValueError):
                schedule(spec)

    def test_smoke_frametime(self):
        self.assertEqual(schedule({"frametime": 1.2}), schedule({"frametime": 1}))

    @unittest.skipUnless(os.environ.get("J3DS_SOURCE"), "local pack not supplied")
    def test_source(self):
        with ZipFile(os.environ["J3DS_SOURCE"]) as z:
            prefix = "assets/minecraft/textures/item/"
            for path, period in (("bucket/pufferfish_3d", 0), ("bucket/axolotl_bucket_wild_3d", 92),
                                 ("bucket/water_3d", 96), ("bucket/lava_3d", 200),
                                 ("items/totem_of_undying_3d", 98), ("items/wind_charge_3d", 32),
                                 ("items/torch_flame", 64)):
                plan = frames.animation(z, prefix + path + ".png")
                self.assertEqual(sum(ticks for _, ticks in plan.frames), period)
            for path in ("glass_water_3d", "dead_glass_water_3d"):
                name = prefix + "sea_flower/" + path + ".png"
                png, data = frames.bake_texture(z, name)
                self.assertEqual(struct.unpack_from("<4H", data), (186, 1, 186, 0))
                self.assertEqual(frames._size(png), (16, 16*186))
                raw = list(frames._rgba_rows(z.read(name), 16, 512))
                rows = list(frames._rgba_rows(png, 16, 16*186))
                self.assertEqual(rows[:16], raw[:16])
                self.assertEqual(rows[16], bytes((2*a+b+1)//3 for a,b in zip(raw[0], raw[16])))
                self.assertEqual(rows[-16], bytes((a+2*b+1)//3 for a,b in zip(raw[16], raw[0])))
                self.assertEqual(set(b"".join(rows)[3::4]), {200})


if __name__ == "__main__":
    unittest.main()
