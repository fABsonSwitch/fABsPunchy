"""Set J3DS_SOURCE and PUNCHED_J3DS_SOURCE to run checks against local author ZIPs."""
from io import BytesIO
import json
import os
from pathlib import Path
import sys
import unittest
from zipfile import ZipFile

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import j3ds_rules as rules


def model(name):
    return {"type": "model", "model": "item/" + name}


def inventory(entries, context=rules.THIRD_PERSON):
    with ZipFile(BytesIO(), "w") as z:
        for key, graph in entries.items():
            z.writestr(f"assets/minecraft/items/{key}.json", json.dumps({"model": graph}))
        return rules.inspect_items(z, context)


class ItemsTest(unittest.TestCase):
    def test_display_context_and_unqualified_id(self):
        graph = {"type": "select", "property": "display_context", "cases": [
            {"when": ["gui", "ground"], "model": model("icon")},
            {"when": rules.FIRST_PERSON, "model": model("hand")},
        ], "fallback": model("held")}
        self.assertEqual(inventory({"widget": graph}).variants["minecraft:widget"], ("minecraft:item/held",))
        self.assertEqual(inventory({"widget": graph}, rules.FIRST_PERSON).models["minecraft:widget"],
                         "minecraft:item/hand")

    def test_first_frame_and_optional_overlay(self):
        graph = {"type": "composite", "models": [
            {"type": "range_dispatch", "property": "compass", "entries": [
                {"threshold": 1, "model": model("second")}, {"threshold": 0, "model": model("first")}]},
            {"type": "condition", "property": "using_item", "on_true": model("overlay"),
             "on_false": {"type": "empty"}},
        ]}
        report = inventory({"widget": graph})
        self.assertEqual(report.models["minecraft:widget"], "minecraft:item/first")
        self.assertEqual(report.variants["minecraft:widget"],
                         ("minecraft:item/first", "minecraft:item/second", "minecraft:item/overlay"))
        self.assertEqual(len(report.missing), 3)

    def test_unsupported_no_silent_fallback(self):
        report = inventory({
            "unknown": {"type": "condition", "property": "demonstration", "on_false": model("bad")},
            "traversal": model("../outside"),
            "two": {"type": "composite", "models": [model("base"), model("extra")]},
            "good": model("valid"),
        })
        self.assertEqual(report.models, {"minecraft:good": "minecraft:item/valid"})
        self.assertEqual(len(report.unhandled), 3)

    def test_alternate_hand_and_unmapped_display(self):
        graph = {"type": "select", "property": "display_context", "cases": [
            {"when": ["thirdperson_lefthand", "firstperson_lefthand"], "model": model("left")},
            {"when": "gui", "model": model("icon")},
        ]}
        report = inventory({"widget": graph}, "thirdperson_lefthand")
        self.assertEqual(report.variants["minecraft:widget"], ("minecraft:item/left",))
        right = inventory({"widget": graph})
        self.assertEqual(right.models, {})
        self.assertIn("minecraft:widget", right.unhandled[0])
        self.assertEqual(rules.bedrock_id("custom:powered_rail"), "custom:powered_rail")
        self.assertEqual(rules.bedrock_id("custom:knowledge_book"), "custom:knowledge_book")

    def test_bedrock_names(self):
        expected = {"nether_brick": "netherbrick", "powered_rail": "golden_rail",
                    "lily_pad": "waterlily", "oak_door": "wooden_door", "map": "empty_map",
                    "dead_bush": "deadbush", "cobweb": "web", "item_frame": "frame",
                    "glow_item_frame": "glow_frame", "zombified_piglin_spawn_egg": "zombie_pigman_spawn_egg",
                    "red_bed": "bed", "white_banner": "banner", "straw_bed": "straw_bed"}
        for key, name in expected.items():
            self.assertEqual(rules.bedrock_id(key), "minecraft:" + name)
        self.assertIsNone(rules.bedrock_id("minecraft:knowledge_book"))
        self.assertEqual(rules.bedrock_id("example:map"), "example:map")


@unittest.skipUnless(os.environ.get("J3DS_SOURCE"), "local Just 3D Stuffs ZIP not supplied")
class PackTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        with ZipFile(os.environ["J3DS_SOURCE"]) as z:
            cls.report = rules.inspect_items(z)
            cls.vanilla = rules.resolve_items(z, rules.FIRST_PERSON)

    def test_inventory(self):
        r = self.report
        self.assertEqual(len(r.models), 671)
        skipped = {"cave_vines", "copper_horn", "fishing_rod_cast", "frostbite_spawn_egg",
                   "furnace_minecart", "knowledge_book", "music_disc_flurry"}
        self.assertEqual(set(r.skipped), {"minecraft:" + name for name in skipped})
        self.assertNotIn("minecraft:oak_shelf", r.models)
        self.assertIn("minecraft:glow_berries", r.models)
        self.assertIn("minecraft:goat_horn", r.models)
        self.assertEqual(len(r.unhandled), 1)
        self.assertIn("shelf - in progress", r.unhandled[0])
        self.assertFalse(r.missing)
        self.assertEqual(sum(map(len, r.variants.values())), 796)
        for key, path in r.models.items():
            self.assertEqual(path, r.variants[key][0])
            self.assertNotIn(".json", path)
            self.assertIn(":", path)

    def test_context(self):
        r = self.report
        self.assertEqual(r.models.keys(), self.vanilla.keys())
        self.assertEqual([k for k in r.models if r.models[k] != self.vanilla[k]], ["minecraft:torch"])
        self.assertEqual(r.models["minecraft:torch"], "minecraft:item/torch_3d")
        self.assertEqual(self.vanilla["minecraft:torch"], "minecraft:item/torch_firstperson_3d")

    def test_variants(self):
        r = self.report
        defaults = {"mace": ("mace_3d", 5), "axolotl_bucket": ("axolotl_bucket_lucy_3d", 5),
                    "compass": ("compass_00", 32), "recovery_compass": ("recovery_compass_00", 32),
                    "suspicious_stew": ("blindness_stew_3d", 10), "potion": ("potion_3d", 6),
                    "honey_bottle": ("honey_bottle_3d", 6), "ominous_bottle": ("ominous_bottle_3d", 6),
                    "fishing_rod": ("fishing_rod_3d", 2), "bed": ("white_bed_3d", 16),
                    "banner": ("black_banner_3d", 16)}
        self.assertEqual(set(r.dynamic), {"minecraft:" + k for k in defaults})
        for key, (name, count) in defaults.items():
            self.assertEqual(r.models["minecraft:" + key], "minecraft:item/" + name)
            self.assertEqual(len(r.variants["minecraft:" + key]), count)
        self.assertIn("minecraft:item/fishing_rod_cast_3d", r.variants["minecraft:fishing_rod"])
        self.assertEqual(r.tint_defaults["minecraft:item/potion_3d"], (0x385DC6,))

    def test_nontrivial_names(self):
        self.assertEqual(self.report.models["minecraft:chicken"], "minecraft:item/raw_chicken_3d")
        self.assertEqual(self.report.models["minecraft:diamond_sword"], "minecraft:item/diamond_sword_3d")
        self.assertEqual(self.report.java_ids["minecraft:web"], "minecraft:cobweb")


class CompanionTest(unittest.TestCase):
    @unittest.skipUnless(os.environ.get("PUNCHED_J3DS_SOURCE"), "local Punched J3DS ZIP not supplied")
    def test_companion(self):
        with ZipFile(os.environ["PUNCHED_J3DS_SOURCE"]) as z:
            r = rules.inspect_items(z)
        self.assertEqual(set(r.models), {"interactivestuff:torch_off", "interactivestuff:redstone_torch_off"})
        self.assertFalse(r.unhandled or r.missing)


if __name__ == "__main__":
    unittest.main()
