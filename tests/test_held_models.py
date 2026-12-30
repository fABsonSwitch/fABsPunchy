"""Geometry and UV checks independent of local resource packs."""
from pathlib import Path
import os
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

    def test_idle_bucket_context(self):
        from held_models import idle_model, transform, third_transform
        third = {"rotation":[90,0,0], "translation":[.75,2.5,1.75], "scale":[.65,.7,.65]}
        first = {"rotation":[0,129,0], "translation":[.25,3.5,1], "scale":[.5]*3}
        model = {"display":{"thirdperson_righthand":third,"firstperson_righthand":first}}
        idle = idle_model(model,"minecraft:axolotl_bucket")
        self.assertIs(idle["display"]["thirdperson_righthand"],first)
        for a,b in zip(transform(idle,{})([8,10,8]),(-.39,4.02,.68)):
            self.assertAlmostEqual(a,b)
        self.assertIs(model["display"]["thirdperson_righthand"],third)
        self.assertEqual(third_transform(model,"right")([8,8,8]),third["translation"])
        for item in ("minecraft:milk_bucket","minecraft:bowl","minecraft:diamond_spear","other:bucket"):
            self.assertIs(idle_model(model,item),model)
        missing = {"display":{"thirdperson_righthand":third}}
        for item in ("bucket","water_bucket","lava_bucket","powder_snow_bucket"):
            self.assertEqual(idle_model(missing,"minecraft:"+item)["display"]["thirdperson_righthand"],{})
        for angle, alternate in ((53,False),(54,True)):
            m = {"display":{"thirdperson_righthand":{"rotation":[angle,90,0]},
                            "firstperson_righthand":first}}
            self.assertEqual(idle_model(m,"minecraft:cod_bucket") is not m,alternate)

    def test_left_idle_display(self):
        from held_models import third_transform, offhand_correction, idle_model
        model = {"display":{
            "thirdperson_righthand":{"rotation":[90,0,0],"translation":[1,3,2],"scale":[.65,.7,.65]},
            "firstperson_righthand":{"rotation":[0,-48,0]},
            "firstperson_lefthand":{"rotation":[0,129,0],"translation":[.25,3.5,1],"scale":[.5]*3}}}
        adjust=offhand_correction(model,"minecraft:sulfur_cube_bucket")
        source=third_transform(model,"left")
        target=third_transform(idle_model(model,"minecraft:sulfur_cube_bucket","left"),"left")
        self.assertEqual(target((8,8,8)),[-.25,3.5,1.])
        for p in ((8,8,8),(0,0,0),(16,16,16),(10,3,2)):
            v=source(p)
            for i,expected in enumerate(target(p)):
                self.assertAlmostEqual(expected,adjust[9+i]+sum(adjust[3*j+i]*x for j,x in enumerate(v)))
        self.assertIsNone(offhand_correction(model,"minecraft:milk_bucket"))
        model["display"]["thirdperson_lefthand"]={"rotation":[90,0,0],"scale":[1,0,1]}
        with self.assertRaises(ValueError):
            offhand_correction(model,"minecraft:axolotl_bucket")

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

    def test_tint_needs_both_source_and_face(self):
        from held_models import mesh_batches
        face = {"texture":"#0", "uv":[0,0,16,16]}
        item = {"textures":{"0":"item/liquid"}, "elements":[{"from":[0]*3,"to":[1]*3,
                "faces":{"south":face,"north":dict(face,tintindex=0)}}]}
        name = "assets/minecraft/textures/item/liquid.png"
        self.assertEqual(len(mesh_batches(item,{})[name,False]),160)
        tinted = mesh_batches(item,{},potion_tint=True)
        self.assertEqual(len(tinted[name,False]),80)
        self.assertEqual(len(tinted[name,True]),80)

    @unittest.skipUnless(os.environ.get("J3DP_SOURCE"), "local Just 3D Potions ZIP not supplied")
    def test_potion_pack(self):
        import json
        from zipfile import ZipFile
        from held_models import potion_rules, mesh_batches, asset
        from j3ds_animation import animation
        with ZipFile(os.environ["J3DP_SOURCE"]) as pack:
            hands = [potion_rules(pack,"thirdperson_"+side+"hand") for side in ("right","left")]
            self.assertEqual(hands[0].variants,hands[1].variants)
            self.assertEqual(sum(map(len,hands[0].variants.values())),68)
            for item,refs in hands[0].variants.items():
                for ref in refs:
                    model = json.loads(pack.read(asset(ref,"models","json")))
                    tint = ref in hands[0].tint_defaults
                    self.assertEqual(tint, "potion" in item)
                    right, left = (mesh_batches(model,{},third_hand=hand,potion_tint=tint)
                                   for hand in ("right","left"))
                    self.assertEqual(right.keys(),left.keys())
                    self.assertNotEqual(right,left)
                    self.assertEqual(any(t for _,t in right),tint)
            smoke = animation(pack,"assets/minecraft/textures/item/smoke.png")
            self.assertEqual(smoke.frames,tuple((i,1) for i in range(41)))
            for item in ("honey_bottle","potion","ominous_bottle"):
                tree = json.loads(pack.read(asset(item,"items","json")))["model"]
                if item == "honey_bottle":
                    rule = tree["fallback"]["on_true"]
                    self.assertTrue(rule["fallback"]["model"].endswith("/drink_honey_19"))
                    expected = [15,17,20,23,25,28,33,35,37,38,39,40]
                else:
                    rule = tree["cases"][0]["model"]
                    expected = [12,13.5,15,16.5,18,19.5,21,23,25,27,29,32]
                self.assertFalse(rule["remaining"])
                self.assertEqual(rule["scale"],1)
                self.assertEqual([e["threshold"] for e in rule["entries"]],
                                 [.5,.8,1.2,3,4,4.5,5,9]+expected)


if __name__=="__main__":
    unittest.main()
