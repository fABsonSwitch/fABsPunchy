"""A separately exported lantern mesh owns both hands' script attachment points."""
from pathlib import Path
from tempfile import TemporaryDirectory
import hashlib
import json
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import held_glow


class LampLights(unittest.TestCase):
    def setUp(self):
        temp = TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.path = self.root/"config/lantern_glow.json"
        self.path.parent.mkdir()
        profile = dict(texture="a"*24, radius=.4, alpha=.5, additive=False, bright=True,
                       dark=False, menu=False, right=[0,0,0], left=[0,0,0])
        self.orig = {"minecraft:lantern": profile, "minecraft:diamond": profile}
        self.files = {"config/lanterns.bin": b"first", "config/lanterns_third_left.bin": b"left",
                      held_glow.NAME: json.dumps(self.orig).encode()}
        self.points = {"right": [1,2,3], "left": [4,5,6]}

    def write(self, key="minecraft:lantern"):
        value = dict(sha256=hashlib.sha256(b"firstleft").hexdigest(), points={key:self.points})
        self.path.write_text(json.dumps(value))

    def test_both_hands(self):
        self.assertEqual(held_glow.local_point(dict(offset=[-.125,.25,0])), [6,12,8])
        self.write()
        held_glow.apply_lanterns(self.files,self.root)
        expected = dict(self.orig)
        expected["minecraft:lantern"] = dict(expected["minecraft:lantern"], **self.points)
        self.assertEqual(json.loads(self.files[held_glow.NAME]), expected)

    def test_no_lamp_metadata_or_no_light_rules(self):
        before = self.files.copy()
        held_glow.apply_lanterns(self.files,self.root)
        self.assertEqual(before,self.files)
        self.write()
        del self.files[held_glow.NAME]
        held_glow.apply_lanterns(self.files,self.root)
        self.assertNotIn(held_glow.NAME,self.files)

    def test_stale_bank_or_invalid_binding(self):
        self.write("minecraft:diamond")
        with self.assertRaises(ValueError):
            held_glow.apply_lanterns(self.files,self.root)
        self.write()
        self.files["config/lanterns.bin"] = b"another"
        with self.assertRaises(ValueError):
            held_glow.apply_lanterns(self.files,self.root)
        self.files["config/lanterns.bin"] = b"first"
        self.points["left"][1] = float("nan")
        self.write()
        with self.assertRaises(ValueError):
            held_glow.apply_lanterns(self.files,self.root)


if __name__ == "__main__":
    unittest.main()
