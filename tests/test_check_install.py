
"""Offline release checks using small generated fixtures, with no client or private packs."""
from hashlib import sha256
import json
from pathlib import Path
from struct import pack
import sys
from tempfile import TemporaryDirectory
import unittest
from warnings import catch_warnings, simplefilter
from zipfile import ZIP_DEFLATED, ZipFile, ZipInfo

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import check_install as ci

VERSION = "0.1.0-dev.75"
LIP = """
format = 4
id = "github.com/fABsonSwitch/fABsPunchy"
version = "0.1.0-dev.75"
[info]
logo = "https://raw.githubusercontent.com/fABsonSwitch/fABsPunchy/v{{version}}/icon.png"
[[variants.""]]
side = "client"
platform = "win-x64"
preserve = ["mods/fABsPunchy/config/punchy_config.json", "mods/fABsPunchy/config/hand_profiles.json"]
[variants."".deps]
"github.com/LiteLDev/LeviLamina" = "26.60.14"
[[variants."".assets]]
type = "zip"
urls = ["https://{{id}}/releases/download/v{{version}}/fABsPunchy-{{version}}-client.zip"]
place = [{ src = "fABsPunchy/", dest = "mods/fABsPunchy/" }]
"""


def encoded(value):
    return json.dumps(value).encode()


def string(value):
    return pack("<H", len(value)) + value.encode()


def fixture():
    # Headers alone are sufficient here. No executable code or artwork.
    icon = ci.PNG + pack(">I4sII", 13, b"IHDR", 1024, 1024)
    image = ci.PNG + b"texture"
    digest = sha256(image).hexdigest()[:24]
    pe = bytearray(128)
    pe[:2], pe[60:64], pe[64:70], pe[87:90] = b"MZ", pack("<I", 64), b"PE\0\0\x64\x86", b"\x20\x0b\x02"
    native = dict(name=ci.MOD, entry=ci.DLL, version=VERSION, platform="client", type="native",
                  modmenu={"icon": "icon.png"})
    files = {ci.DLL: bytes(pe) + b"ll_mod_load\0fABsPunchy 0.1.0-dev.75 |",
             "manifest.json": encoded(native), ci.TEXTURES + digest + ".png": image}
    files.update(dict.fromkeys(ci.ICONS, icon))
    files["Playback-MIT.txt"] = (ci.ROOT / "src/third_party/playback/LICENSE").read_bytes()
    files.update(dict.fromkeys(ci.PACK_JSON, b"{}"))
    files[ci.PACK + "manifest.json"] = encoded(dict(format_version=2,
        header=dict(uuid="4353811c-aabc-4d1d-ab59-040039275fdd", version=[0, 1, 75]),
        modules=[dict(type="resources", uuid="a6dedbf8-79f5-4907-bf29-3f16c8171088", version=[0, 1, 75])]))
    tracks = ["hand_in", "hand_out", "use_drink_left", "use_drink_right", "throw_potions_left", "throw_potions_right"]
    tracks.extend(f"sample_{i}" for i in range(231))
    tracks = ["animation.fabs_punchy.first." + key for key in tracks]
    files[ci.ANIMATIONS] = encoded(dict(format_version="1.8.0",
        animations=dict.fromkeys(tracks, {"animation_length": 0.1, "bones": {"camera": {}}})))
    files[ci.INDEX] = encoded(dict(schema=1, group="first", clips=dict.fromkeys(tracks, {"initial_speed": 2}),
        animation_sha256=sha256(files[ci.ANIMATIONS]).hexdigest()))
    held = ["bow", "crossbow", "crossbow#arrow", "crossbow#firework", "potion", "splash_potion", "lingering_potion",
            "experience_bottle", "glass_bottle", "dragon_breath", "honey_bottle", "ominous_bottle"]
    held += [f"{item}#pulling_{i}" for item in ("bow", "crossbow") for i in range(3)]
    held += [f"{item}{i}" for item in ("potion#drink_", "honey_bottle#drink_honey_", "ominous_bottle#omin_drink_")
             for i in range(20)]
    held += [f"item_{i}" for i in range(851 - len(held))]
    lamps = ["lantern", "soul_lantern"] + [prefix + state + "copper_lantern" for prefix in ("", "waxed_")
                                           for state in ("", "weathered_", "oxidized_", "exposed_")]
    effects = "burn legacy freeze1 freeze2 freeze3 mud1 mud2 mud3 sweat1 sweat2 sweat3 sweat4".split()
    for name in ci.BANKS:
        if "arm_effects" in name:
            keys = [hand + fx for hand in ("wr", "wl", "sr", "sl") for fx in effects]
        else:
            keys = ["minecraft:" + item for item in (lamps if "lanterns" in name else held)]
        profile = "_offhand" in name
        if profile:
            keys = [key for key in keys if "#" not in key]
        count = 6 if "arm_effects" in name else 1
        row = (pack("<f36x", 1) if profile else
               pack("<H", 1) + string(digest) + pack("<HBI", 0, 0, count) + bytes(count*80))
        files[name] = pack("<4sI", b"PHL1" if profile else b"PHM3", len(keys)) + b"".join(string(k)+row for k in keys)
    return files


class InstallChecks(unittest.TestCase):
    def test_model_parts(self):
        key = "minecraft:bow"
        digest = sha256(ci.PNG + b"texture").hexdigest()[:24]
        mesh = (pack("<4sI", b"PHM3", 1) + string(key+"/0") + pack("<H", 1) +
                string(digest) + pack("<HBI", 0, 0, 1) + bytes(80))
        matrix = [1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1]
        part = dict(name="pole", parent=-1, pivot=[0]*3, rotation=[0]*3, physics=None)
        data = dict(version=1, models={key: [part]},
                    display={key: dict(right=matrix, left=[-1]+matrix[1:])})
        bind = {"config/held_parts.bin": mesh, "config/held_parts.json": encoded(data)}
        ci.models(self.files | bind)
        for entry in bind:
            with self.assertRaisesRegex(ValueError, "missing articulated"):
                ci.models(self.files | {entry: bind[entry]})
        with self.assertRaisesRegex(ValueError, "unpaired"):
            ci.models(self.files | bind | {"config/held_parts.bin": mesh.replace(b"bow/0", b"bow/1")})
        for field, bad in (("parent", 0), ("rotation", [0,0,33]), ("physics", {"mode": "full"})):
            invalid = {**data, "models": {key: [{**part, field: bad}]}}
            with self.assertRaises(ValueError):
                ci.models(self.files | bind | {"config/held_parts.json": encoded(invalid)})
        data["display"][key]["left"] = matrix
        with self.assertRaisesRegex(ValueError, "mirrored"):
            ci.models(self.files | bind | {"config/held_parts.json": encoded(data)})

    def test_inspection_sounds(self):
        events = {"fabs_punchy.inspect." + k: {"category": "ui", "sounds": [ci.SOUND_ROOT+k]}
                  for k in ci.EFFECTS}
        events["fabs_punchy.inspect.move32"] = events["fabs_punchy.inspect.move3"]
        events["fabs_punchy.bow.load"] = {"category": "ui", "sounds": [ci.BOW_SOUND]}
        files = {p: b"OggS" + bytes(24) + b"\x01vorbis" for p in ci.SOUNDS}
        definition = {"format_version": "1.14.0", "sound_definitions": events}
        files[ci.SOUND_DEFS] = encoded(definition)
        ci.check_sounds(files)
        older = dict(files)
        del older[ci.BOW_FILE]
        legacy = dict(events)
        del legacy["fabs_punchy.bow.load"]
        older[ci.SOUND_DEFS] = encoded({**definition, "sound_definitions": legacy})
        with self.assertRaisesRegex(ValueError, "missing"):
            ci.check_sounds(older)
        ci.check_sounds(older, legacy=True)
        events.pop("fabs_punchy.inspect.move32")
        with self.assertRaisesRegex(ValueError, "mapping"):
            ci.check_sounds({**files, ci.SOUND_DEFS: encoded(definition)})
        clip = ci.PACK + ci.SOUND_ROOT + "move3.ogg"
        with self.assertRaisesRegex(ValueError, "Vorbis"):
            ci.check_sounds({**files, clip: b"wrong"})
        files.pop(clip)
        with self.assertRaisesRegex(ValueError, "missing"):
            ci.check_sounds(files)

    @classmethod
    def setUpClass(cls):
        cls.files = fixture()

    def setUp(self):
        folder = TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.root = Path(folder.name)
        self.lip = self.root / "lip.toml"
        self.lip.write_text(LIP, "utf-8")
        notice = self.root / "src/third_party/playback/LICENSE"
        notice.parent.mkdir(parents=True)
        notice.write_bytes(self.files["Playback-MIT.txt"])
        (self.root / "xmake.lua").write_text(f'local version = "{VERSION}"', "utf-8")
        for name in ci.PACK_JSON | {"icon.png"}:
            file = self.root / name
            file.parent.mkdir(parents=True, exist_ok=True)
            file.write_bytes(self.files[name])
        self.archive = self.root / "build/dist" / f"{ci.MOD}-{VERSION}-client.zip"
        self.archive.parent.mkdir(parents=True)

    def write(self, changes=None, extra=(), path=None):
        path = path or self.archive
        with catch_warnings(), ZipFile(path, "w", compression=ZIP_DEFLATED) as z:
            simplefilter("ignore", UserWarning)
            for name, data in (self.files | (changes or {})).items():
                if data is not None:
                    z.writestr(ci.MOD + "/" + name, data)
            for name, data in extra:
                z.writestr(name, data)
        path.with_suffix(".zip.sha256").write_text(sha256(path.read_bytes()).hexdigest() + "  " + path.name + "\n",
                                                  "ascii")
        return path

    def test_clean_and_upgrade(self):
        self.write()
        self.assertIn("settings preserved", ci.check(VERSION, self.root))
        old = self.archive.with_name(self.archive.name.replace(".75-", ".74-"))
        packfile = ci.PACK + "manifest.json"
        files = {key: self.files[key].replace(b"dev.75", b"dev.74") for key in ("manifest.json", ci.DLL)}
        files[packfile] = self.files[packfile].replace(b"1, 75", b"1, 74")
        self.write(files | dict.fromkeys(ci.ICONS) | {"Playback-MIT.txt": None}, path=old)
        self.assertIn("settings preserved", ci.check(VERSION, self.root, self.archive, old))
        self.assertFalse((self.root / "mods").exists())

    def test_beta_resource_pack(self):
        name = ci.PACK + "manifest.json"
        pack = self.files[name].replace(b"0, 1, 75", b"0, 2, 1")
        self.assertEqual(ci.pack_version({name: pack}, "0.2.0-beta.1"), [0, 2, 1])
        with self.assertRaisesRegex(ValueError, "resource pack identity"):
            ci.pack_version(self.files, "0.2.0-beta.1")
        with self.assertRaisesRegex(ValueError, "invalid version"):
            ci.check("0.2.0-beta.01", self.root)

    def test_display_poses(self):
        frames = {}
        for base in ("config/held","config/held_third_left"):
            name = base+".bin"
            keys = sorted(ci.bank(self.files[name], name, set()))
            body = b"".join(string(k)+pack("<12f",16,0,0,0,16,0,0,0,16,0,0,0) for k in keys)
            header = b"PHF1"+sha256(self.files[name]).digest()+pack("<I",len(keys))
            frames[base+".pose"] = header+body
        self.write(frames)
        self.assertIn("settings preserved", ci.check(VERSION, self.root))
        for name, data in frames.items():
            for damaged in (None, data[:-1], data+b"!", data[:4]+bytes(32)+data[36:],
                            data[:36]+bytes(4)+data[40:], data[:42]+b"x"+data[43:],
                            data[:-4]+pack("<f",float("nan"))):
                with self.subTest(name=name):
                    self.write({**frames, name:damaged})
                    with self.assertRaises(ValueError):
                        ci.check(VERSION, self.root)
        place, preserve = ci.launcher(self.root, VERSION)
        ci.simulate(self.files, place, preserve, {**self.files, **frames})

    def test_lip(self):
        for old, new in (("format = 4", "format = 3"), ("26.60.14", "26.60.15"), ('"client"', '"server"'),
                         ("v{{version}}/icon", "main/icon"), ("-client.zip", "-server.zip"),
                         ("hand_profiles.json", "punchy_config.json"), ("config/hand_profiles.json", "config/"),
                         ('src = "fABsPunchy/"', 'src = ""'), ('dest = "mods/fABsPunchy/"', 'dest = "../"')):
            with self.subTest(old=old):
                self.lip.write_text(LIP.replace(old, new), "utf-8")
                with self.assertRaises(ValueError):
                    ci.launcher(self.root, VERSION)

    def test_unsafe_paths_and_links(self):
        for name in ("manifest.json", "fABsPunchy/../file", "fABsPunchy\\manifest.json", "fABsPunchy//icon.png",
                     "fABsPunchy/CON", "fABsPunchy/icon.png.", "fABsPunchy/icon.png:stream", "fABsPunchy/ICON.PNG",
                     "fABsPunchy/fABsPunchy/icon.png", "fABsPunchy/icon.png", "fABsPunchy/config/punchy_config.json",
                     "fABsPunchy/config/hand_profiles.json", "fABsPunchy/test.dll", "other/mod.dll"):
            with self.subTest(name=name):
                self.write(extra=[(name, b"x")])
                with self.assertRaises(ValueError):
                    ci.check(VERSION, self.root)
        for attributes in (0o120777 << 16, 0x400):
            link = ZipInfo("fABsPunchy/icon.png")
            link.external_attr = attributes
            self.write({"icon.png": None}, [(link, self.files["icon.png"])])
            with self.assertRaisesRegex(ValueError, "non-regular"):
                ci.check(VERSION, self.root)

    def test_filename_and_digest(self):
        with self.assertRaisesRegex(ValueError, "filename"):
            ci.check(VERSION, self.root, self.archive.with_name("different.zip"))
        self.write().with_suffix(".zip.sha256").write_text("0"*64 + "  " + self.archive.name, "ascii")
        with self.assertRaisesRegex(ValueError, "checksum"):
            ci.check(VERSION, self.root)

    def test_build(self):
        data = self.files[ci.DLL]
        for marker in (b"qa236-probe", "Qa222.log".encode("utf-16le"), b"CHECK grip", b"Motion samples views",
                       b"tune.txt", rb"C:\Users\account\build"):
            with self.subTest(marker=marker), self.assertRaisesRegex(ValueError, "diagnostic"):
                ci.binary(data + marker, VERSION)
        for old in (b"ll_mod_load", b"dev.75", b"MZ", b"\x64\x86"):
            with self.subTest(old=old), self.assertRaises(ValueError):
                ci.binary(data.replace(old, b"XX"), VERSION)

    def test_missing_or_stale_assets(self):
        texture = next(key for key in self.files if key.startswith(ci.TEXTURES))
        for name, data in (("icon.png", None), (ci.PACK+"pack_icon.png", ci.PNG),
                           ("Playback-MIT.txt", None), ("Playback-MIT.txt", b"bad"),
                           ("manifest.json", self.files["manifest.json"].replace(b"icon.png", b"old.png")),
                           (ci.INDEX, None), (ci.ANIMATIONS, b"{}"), ("config/held.bin", b"PHM3"),
                           ("config/held_third_left.bin", None), ("config/held_offhand.bin", b"PHL1"),
                           ("config/lanterns_offhand.bin", None), ("config/arm_effects.bin", None),
                           (texture, b"bad"), (texture, None)):
            with self.subTest(name=name):
                self.write({name: data})
                with self.assertRaises(ValueError):
                    ci.check(VERSION, self.root)

    def test_content(self):
        for name in ci.BANKS:
            raw = self.files[name]
            with self.subTest(name=name), self.assertRaises(ValueError):
                ci.bank(raw[:-1], name, set())
        mesh = self.files["config/held.bin"]
        with self.assertRaisesRegex(ValueError, "vertex"):
            ci.bank(mesh[:-4] + pack("<f", float("nan")), "config/held.bin", set())
        with self.assertRaisesRegex(ValueError, "unpaired"):
            ci.models(self.files | {"config/held_third_left.bin": mesh.replace(b"item_1", b"fake_1")})
        with self.assertRaisesRegex(ValueError, "incomplete"):
            ci.models(self.files | {"config/held.bin": mesh.replace(b"pulling", b"missing"),
                                    "config/held_third_left.bin": mesh.replace(b"pulling", b"missing"),
                                    "config/held_third_right.bin": mesh.replace(b"pulling", b"missing")})


if __name__ == "__main__":
    unittest.main()
