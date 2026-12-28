"""Run with Python 3. Set PUNCHY_SOURCE to the local 3.2d JAR for the source comparison."""
from collections import Counter
from hashlib import sha256
import json
import os
from pathlib import Path
import sys
import unittest
from zipfile import ZipFile

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import export_animations as exporter


class ExportTests(unittest.TestCase):
    def test_event_without_bones_keeps_start_and_later_cues(self):
        timeline = {"0": "use_keyframes_v2;anim_speed_1.5;", "0.8": "stop;"}
        event = {"animation_length": 1, "timeline": timeline}
        data, index = exporter.compile_group([("fixture", {"cue": event})], "first")
        self.assertEqual(data["animations"], {})
        meta, = index["clips"].values()
        self.assertEqual(meta["events_only"], {"animation_length": 1})
        self.assertEqual(meta["timeline"], timeline)
        self.assertTrue(meta["v2"])
        self.assertEqual(meta["initial_speed"], 1.5)

    def test_native_easing_and_baked_jump(self):
        track = {"0": [0, 0, 0], "1": {"pre": [2, 2, 2], "post": [4, 4, 4], "easing": "easeInOutSine"}}
        clip = {"animation_length": .9, "loop": "hold_on_last_frame", "bones": {"right_arm": {"scale": track}}}
        data, index = exporter.compile_group([("fixture", {"motion": clip})], "first")
        meta, = index["clips"].values()
        body, = data["animations"].values()
        self.assertEqual(meta["eased"]["right_arm"]["scale"], track)
        self.assertEqual(meta["last_key"], 1)
        self.assertEqual(body["animation_length"], .9)
        self.assertEqual(body["loop"], "hold_on_last_frame")
        baked = body["bones"]["right_arm"]["scale"]
        self.assertAlmostEqual(baked["0.5"][0], 1)
        self.assertEqual(baked["1.0"], {"pre": [2, 2, 2], "post": [4, 4, 4]})

    def test_bad_numeric_input(self):
        for channel in ({"1": [0, 1, 2], "1.0": [3, 4, 5]}, {"nan": [0, 1, 2]}, [0, float("inf"), 0]):
            with self.subTest(channel=channel), self.assertRaises(ValueError):
                exporter.frames(channel, "position")
        with self.assertRaises(ValueError):
            exporter.decode(b'{"0": 1, "0": 2}')

    @unittest.skipUnless(os.getenv("PUNCHY_SOURCE"), "set PUNCHY_SOURCE for the local 3.2d comparison")
    def test_first_person_source(self):
        archive = Path(os.environ["PUNCHY_SOURCE"])
        with ZipFile(archive) as jar:
            original = json.loads(jar.read(exporter.FIRST))["animations"]
            tuning = json.loads(jar.read(exporter.TUNING))
        data, index = dict(exporter.read_groups(archive))["first"]
        self.assertEqual(index["tuning"], tuning)
        self.assertEqual(index["tuning_sha256"], sha256(exporter.encode(tuning)).hexdigest())
        metadata = index["clips"]
        self.assertCountEqual(original.keys(), [m["name"] for m in metadata.values()])
        self.assertEqual([m["name"] for m in metadata.values() if "events_only" in m], ["new_inspect_spear"])
        self.assertEqual(Counter(c.get("loop") for c in original.values()),
                         {None: 144, True: 46, "hold_on_last_frame": 35})
        counts = index["counts"]
        self.assertEqual((counts["bone_clips"], counts["channels"], counts["keys"]), (224, 1338, 38029))
        self.assertEqual((counts["v2"], counts["eased_tracks"], counts["keys_beyond_duration"]), (46, 8, 8))
        self.assertEqual(sum(len(m.get("timeline", {})) for m in metadata.values()), 296)
        self.assertEqual(sum(len(m.get("sound_effects", {})) for m in metadata.values()), 60)

        # Reconstruct from the serialized outputs independently of the exporter's stored hashes.
        encoded = json.loads(exporter.encode(data))["animations"]
        outliers = []
        for identifier, meta in json.loads(exporter.encode(metadata)).items():
            name = meta["name"]
            start = original[name].get("timeline", {}).get("0.0", "").split(";")
            speeds = [float(s.removeprefix("anim_speed_")) for s in start if s.startswith("anim_speed_")]
            self.assertEqual(meta["initial_speed"], speeds[0] if speeds else 1.0, name)
            self.assertEqual(meta["v2"], "use_keyframes_v2" in start, name)
            body = meta["events_only"] if "events_only" in meta else encoded.pop(identifier)
            for bone, tracks in meta.get("eased", {}).items():
                body["bones"][bone].update(tracks)
            for field in ("timeline", "sound_effects", "oar"):
                if field in meta:
                    body[field] = meta[field]
            self.assertEqual(body, original[name], name)
            for bone, tracks in body.get("bones", {}).items():
                for kind, channel in tracks.items():
                    limit = {"position": 4096, "rotation": 1e6, "scale": 64}[kind]
                    for time, pre, post, _ in exporter.frames(channel, kind):
                        if max(map(abs, pre + post)) > limit:
                            outliers.append((name, bone, kind, time))
        self.assertEqual(encoded, {})
        self.assertEqual(outliers, [("hamster_pet", "itemgrip_left", "position", t) for t in (11.0833, 11.375)])


if __name__ == "__main__":
    unittest.main()
