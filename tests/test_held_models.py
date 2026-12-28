"""Geometry and UV checks independent of local resource packs."""
from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from held_models import FACES, corners, mesh, rotate, uv


class HeldGeometry(unittest.TestCase):
    def test_normals_and_inside_out_outlines(self):
        for reverse in (False, True):
            low, high = ([1]*3, [0]*3) if reverse else ([0]*3, [1]*3)
            points = list(corners({"from":low, "to":high}))
            for face, order in FACES.items():
                a,b,c,_ = [points[i] for i in order]
                u = [v-w for v,w in zip(b,a)]
                v = [v-w for v,w in zip(c,a)]
                n = [u[i-2]*v[i-1]-u[i-1]*v[i-2] for i in range(3)]
                sign = sum((x-.5)*y for x,y in zip(a,n))
                self.assertEqual(sign,-.5 if reverse else .5,face)

    def test_quarter_turn(self):
        self.assertEqual(uv({"uv":[0,0,16,16],"rotation":90}),[(0,1),(1,1),(1,0),(0,0)])
        for a,b in zip(rotate([1,0,0],[0,0,90]),[0,1,0]):
            self.assertAlmostEqual(a,b)
        with self.assertRaises(ValueError):
            uv({"uv":[0,0,16,16],"rotation":23})

    def test_alias_cycle(self):
        item={"textures":{"0":"#1","1":"#0"},"elements":[{"from":[0]*3,"to":[1]*3,
              "faces":{"north":{"texture":"#0","uv":[0,0,16,16]}}}]}
        with self.assertRaisesRegex(ValueError,"Circular"):
            mesh(item,{})


if __name__=="__main__":
    unittest.main()
