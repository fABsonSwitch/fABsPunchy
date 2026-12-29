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

    def test_rod_parts_origin(self):
        import io, json, zipfile
        from held_models import rod_parts_display, transform
        root = "punchy/model_parts_items/"
        path = root+"geo/canas/fishing_rod"
        model = {"display":{"fixed":{"translation":[2,3,0]}},
                 "elements":[{"from":[1,2,7],"to":[3,3,9]}]}
        cube = {"origin":[-5,5,7],"size":[2,1,2]}
        data = {"minecraft:geometry":[{"bones":[{"name":"rod","cubes":[cube]}]}]}
        ref = "minecraft:item/fishing_rod_3d"
        with zipfile.ZipFile(io.BytesIO(),"w") as z:
            self.assertIs(rod_parts_display(model,z,ref),model)
            z.writestr("assets/minecraft/"+root+"definitions/canas/fishing_rod.json",
                       json.dumps({"items":["minecraft:fishing_rod"],"geo":"minecraft:"+path+".geo.json"}))
            z.writestr("assets/minecraft/"+path+".geo.json",json.dumps(data))
            adjusted = rod_parts_display(model,z,ref)
            self.assertEqual(transform(adjusted,{})([1,2,7]),transform({},{})([11,13,15]))
            self.assertIs(rod_parts_display(model,z,"minecraft:item/fishing_rod_cast_3d"),model)
            model["elements"][0]["from"][0] += 1
            self.assertIs(rod_parts_display(model,z,ref),model)

    def test_third_hand_display(self):
        from held_models import third_transform
        r = {"rotation":[0,90,0], "translation":[3,4,5], "scale":[2,1,1]}
        model = {"display":{"thirdperson_righthand":r, "gui":{"translation":[80,80,80]}}}
        for hand, expected in [("right",[3,4,3]), ("left",[-3,4,7])]:
            got = third_transform(model,hand)([9,8,8])
            for a,b in zip(got,expected):
                self.assertAlmostEqual(a,b)
        model["display"]["thirdperson_lefthand"] = {"translation":[-1,3,5]}
        self.assertEqual(third_transform(model,"left")([9,8,8]),[2,3,5])
        self.assertEqual(third_transform({},"right")([8,8,8]),[0,0,0])
        with self.assertRaises(ValueError):
            third_transform(model,"gui")

    def test_third_display_clamps_and_order(self):
        from held_models import third_transform
        model = {"display":{"thirdperson_righthand":{
            "rotation":[90,90,0], "translation":[81,-81,0], "scale":[5,1,1]}}}
        for got,want in zip(third_transform(model,"right")([9,8,8]),[80,-76,0]):
            self.assertAlmostEqual(got,want)

    def test_alias_cycle(self):
        item={"textures":{"0":"#1","1":"#0"},"elements":[{"from":[0]*3,"to":[1]*3,
              "faces":{"north":{"texture":"#0","uv":[0,0,16,16]}}}]}
        with self.assertRaisesRegex(ValueError,"Circular"):
            mesh(item,{})


if __name__=="__main__":
    unittest.main()
