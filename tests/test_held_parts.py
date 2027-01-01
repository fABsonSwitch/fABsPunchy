"""Model-part coordinate and validation checks with synthetic faces."""
from pathlib import Path
import math
import struct
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from held_parts import FACES, display, key_for, physics, quads, relative


class ModelParts(unittest.TestCase):
    @staticmethod
    def cube():
        return dict(origin=[-7., 3., 2.], size=[3., 2., 1.],
                    uv={k: dict(uv=[4., 8.], uv_size=[3., 2.]) for k in FACES})

    def test_relative_pivots_and_uv(self):
        self.assertEqual(relative([-3., 7., 9.], [-7., 2., 3.]), (-4., 5., 6.))
        mesh = list(quads(self.cube(), (-7., 3., 2.), 16, 32))
        self.assertEqual(len(mesh), 6)
        west = struct.unpack("<20f", mesh[0])
        self.assertEqual(west[:5], (-3., 2., 1., 7./16, 8./32))
        self.assertEqual(west[5:10], (-3., 2., 0., 4./16, 8./32))
        self.assertEqual(west[10:15], (-3., 0., 0., 4./16, 10./32))

    def test_baked_rotation_and_plane(self):
        cube = self.cube()
        cube.update(pivot=[-7., 3., 2.], rotation=[0., 0., 90.])
        west = struct.unpack("<20f", next(quads(cube, cube["pivot"], 16, 32)))
        self.assertEqual(west[:3], (-2., -3., 1.))
        cube["size"][0] = 0
        self.assertEqual(len(list(quads(cube, cube["pivot"], 16, 32))), 2)
        cube["size"][1] = 0
        with self.assertRaises(ValueError):
            list(quads(cube, cube["pivot"], 16, 32))

    def test_pattern_pole_stays_on_static_grip(self):
        from held_models import idle_model, transform, third_transform
        item = "minecraft:creeper_banner_pattern"
        for hand in ("right", "left"):
            view = idle_model({}, item, hand)
            profile = {"scale": .68}
            mat = display({}, profile, hand, item)
            for pole in ((8,9.25,8.5),(3,7.75,7),(13,10.75,10)):
                actual = [mat[12+j]+sum(mat[4*i+j]*pole[i] for i in range(3)) for j in range(3)]
                if hand == "left":
                    x,y,z = third_transform(view,hand)(pole)
                    expected = (-x,y,z)
                else:
                    expected = transform(view,profile)(pole)
                for a,b in zip(actual,expected):
                    self.assertAlmostEqual(a,b)

    def test_hand_display(self):
        src = {"display": {"firstperson_righthand": {"translation": [8., 16., -4.]}}}
        left = display(src, {"scale": 2.}, "left")
        right = display(src, {"scale": .5}, "right")
        self.assertEqual(left[0], -1.)
        self.assertEqual(left[12:], [1.+8./256, -.5+16./256, -4./256, 1])
        self.assertEqual(right[0], .5)
        self.assertAlmostEqual(right[12], (8./256-.04*16)*.5)
        self.assertAlmostEqual(right[13], (-.5+16./256-.03*16)*.5)

    def test_key_and_invalid_input(self):
        self.assertEqual(key_for("minecraft:black_banner", False), "minecraft:banner")
        self.assertEqual(key_for("minecraft:blue_banner", False), "minecraft:banner#blue_banner_3d")
        self.assertEqual(key_for("minecraft:fishing_rod", True), "minecraft:fishing_rod#fishing_rod_cast_3d")
        for key, cast in (("minecraft:../item", False), ("minecraft:paper", True)):
            with self.assertRaises(ValueError):
                key_for(key, cast)
        with self.assertRaises(ValueError):
            physics({"bone_physics": [{"unknown": [{"pendulum_mode": "other"}]}]})
        cube = self.cube()
        cube["size"][0] = math.inf
        with self.assertRaises(ValueError):
            list(quads(cube, (0, 0, 0), 16, 32))


if __name__ == "__main__":
    unittest.main()
