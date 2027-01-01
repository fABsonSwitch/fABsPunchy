
"""Check a complete Punchy client ZIP, lip placement and upgrade without installing it."""
import argparse
from hashlib import file_digest, sha256
import json
import math
from pathlib import Path
import re
import stat
import struct
import tomllib
from zipfile import BadZipFile, ZIP_DEFLATED, ZIP_STORED, ZipFile

ROOT = Path(__file__).resolve().parents[1]
MOD = "fABsPunchy"
REPO = "github.com/fABsonSwitch/" + MOD
DEST = "mods/" + MOD + "/"
PACK = "resource_packs/Punchy/"
TEXTURES = PACK + "textures/punchy/items/"
WING_ATLAS = PACK + "textures/item_texture.json"
WING_ICON = PACK + "textures/punchy/folded_wings.png"
SOUND_DEFS = PACK + "sounds/sound_definitions.json"
SOUND_ROOT = "sounds/fabs_punchy/inspect/"
EFFECTS = {"diamond", "firstspinv2", "hitrockv2", "lastspinv2", "move1",
           "move2", "move3", "move4", "spin2", "sword_attack2"}
BOW_SOUND = "sounds/fabs_punchy/bow/load_bow"
BOW_FILE = PACK + BOW_SOUND + ".ogg"
SOUNDS = {PACK + SOUND_ROOT + name + ".ogg" for name in EFFECTS} | {SOUND_DEFS, BOW_FILE}
SETTINGS = {DEST + "config/" + name for name in ("punchy_config.json", "hand_profiles.json")}
ICONS = {"icon.png", PACK + "pack_icon.png"}
DLL = MOD + ".dll"
PACK_JSON = {PACK + "manifest.json"} | {
    PACK + kind + "/fabs_punchy.json"
    for kind in ("render_controllers", "animation_controllers", "animations")
}
BANKS = {"config/" + bank + suffix + ".bin" for bank in ("held", "lanterns")
         for suffix in ("", "_third_right", "_third_left", "_offhand")} | {"config/arm_effects.bin"}
INDEX = "config/first/index.json"
ANIMATIONS = "config/first/animations/player.animation.json"
FILES = {DLL, "manifest.json", INDEX, ANIMATIONS} | ICONS | PACK_JSON | BANKS
PNG = b"\x89PNG\r\n\x1a\n"
NUMBER = r"(0|[1-9][0-9]*)"
VERSION = rf"{NUMBER}\.{NUMBER}\.{NUMBER}(?:-(dev|beta)\.{NUMBER})?"
MIB = 1 << 20


def require(ok, reason):
    if not ok:
        raise ValueError(reason)


def launcher(root, version):
    build = (root / "xmake.lua").read_text("utf-8-sig")
    require(re.findall(r'(?m)^local version = "([^"]+)"', build) == [version], "xmake version")
    spec = tomllib.loads((root / "lip.toml").read_text("utf-8-sig"))
    require((spec["format"], spec["id"], spec["version"]) == (4, REPO, version), "lip identity")
    require(spec["info"]["logo"].replace("{{version}}", version) ==
            f"https://raw.githubusercontent.com/fABsonSwitch/{MOD}/v{version}/icon.png", "lip logo")
    require(set(spec["variants"]) == {""} and len(spec["variants"][""]) == 1, "one client variant required")
    variant = spec["variants"][""][0]
    require((variant["side"], variant["platform"]) == ("client", "win-x64"), "client platform")
    require(variant["deps"] == {"github.com/LiteLDev/LeviLamina": "26.60.14"}, "loader dependency")
    preserve = variant["preserve"]
    require(len(preserve) == len(SETTINGS) and set(preserve) == SETTINGS, "unsafe preservation list")
    asset, = variant["assets"]
    url, = asset["urls"]
    place, = asset["place"]
    require(asset["type"] == "zip" and place == {"src": MOD + "/", "dest": DEST}, "lip placement")
    require(url.replace("{{id}}", REPO).replace("{{version}}", version) ==
            f"https://{REPO}/releases/download/v{version}/{MOD}-{version}-client.zip", "lip asset URL")
    return place, preserve


def binary(raw, version):
    require(len(raw) >= 64 and raw.startswith(b"MZ"), "invalid DLL")
    pe, = struct.unpack_from("<I", raw, 60)
    require(64 <= pe <= len(raw) - 26 and raw[pe:pe+6] == b"PE\0\0\x64\x86"
            and raw[pe+23] & 0x20 and raw[pe+24:pe+26] == b"\x0b\x02", "expected an x64 DLL")
    require(b"ll_mod_load\0" in raw and f"{MOD} {version} |".encode() in raw, "wrong DLL build")
    text = raw.lower().replace(b"\0", b"")
    require(not re.search(rb"qa\d{2,4}[a-z]?\d?[-._ ]|motion samples views|punchy_replay |punchy_world |check grip|tune\.txt|[a-z]:[\\/]+users[\\/]", text),
            "diagnostic or private path in DLL")


def pack_version(files, version):
    # Bedrock resource packs use numeric triples. Preview .N maps to [major, minor, N].
    a, b, c, _, preview = re.fullmatch(VERSION, version).groups()
    expected = [int(a), int(b), int(preview or c)]
    pack = json.loads(files[PACK + "manifest.json"])
    module, = pack["modules"]
    require(pack["format_version"] == 2 and module["type"] == "resources"
            and pack["header"]["uuid"] == "4353811c-aabc-4d1d-ab59-040039275fdd"
            and module["uuid"] == "a6dedbf8-79f5-4907-bf29-3f16c8171088"
            and pack["header"]["version"] == module["version"] == expected, "resource pack identity")
    return expected


def clips(files):
    meta = json.loads(files[INDEX])
    data = files[ANIMATIONS]
    anim = json.loads(data)
    require(meta["schema"] == 1 and meta["group"] == "first" and anim.get("format_version") == "1.8.0"
            and meta["animation_sha256"] == sha256(data).hexdigest(), "animation index mismatch")
    tracks = anim["animations"]
    playable = {key for key, info in meta["clips"].items() if "events_only" not in info}
    # The complete export has 237 playable clips plus a separate events-only track.
    require(playable == tracks.keys() and len(playable) >= 237, "incomplete first-person tracks")
    require(all(0 < track["animation_length"] <= 3600 and 0 < meta["clips"][key]["initial_speed"] <= 100
                and track["bones"] for key, track in tracks.items()), "unusable first-person track")
    for name in ("hand_out", "hand_in"):
        key = "animation.fabs_punchy.first." + name
        require(key in tracks and meta["clips"][key]["initial_speed"] == 2, "hotbar tracks")
    for name in ("throw_potions_left", "throw_potions_right", "use_drink_left", "use_drink_right"):
        require("animation.fabs_punchy.first." + name in tracks, "missing " + name)


def bank(data, name, images, left_displays=None):
    """Check the PHM3 meshes and PHL1 profiles consumed by the client."""
    pos = 0

    def take(size):
        nonlocal pos
        pos += size
        require(pos <= len(data), "truncated " + name)
        return data[pos-size:pos]

    def read(fmt):
        fmt = "<" + fmt
        return struct.unpack(fmt, take(struct.calcsize(fmt)))

    def string():
        size, = read("H")
        require(0 < size <= 256, "invalid name in " + name)
        return take(size).decode("ascii")

    profiles = name.endswith("_offhand.bin")
    effects = name.endswith("arm_effects.bin")
    magic, count = read("4sI")
    require(magic == (b"PHL1" if profiles else b"PHM3") and 0 < count <= 8192, "invalid " + name)
    keys = set()
    for _ in range(count):
        key = string()
        require(key not in keys, "duplicate model in " + name)
        keys.add(key)
        if profiles:
            values = read("10f")
            require(0 < values[0] <= 16 and all(abs(v) <= 4096 for v in values), "offhand transform")
            continue
        batches, = read("H")
        require(0 < batches <= (1 if effects else 16), "mesh batch count")
        for _ in range(batches):
            image = string()
            if re.fullmatch("[a-f0-9]{24}", image):
                images.add(TEXTURES + image + ".png")
            else:
                require(re.fullmatch(r"minecraft:bow(?:#pulling_[0-2])?", key) and image in {
                    "blocks/log_oak", "blocks/log_birch_top", "blocks/cactus_side", "blocks/stone", "items/arrow"
                }, "unexpected texture reference")
            frames, = read("H")
            if frames:
                x, y, flags = read("HHH")
                require(not effects and frames <= 256 and 0 < x*y <= 256 and flags <= 1, "texture schedule")
                for _ in range(frames):
                    index, duration = read("HH")
                    require(index < x*y and duration, "texture frame")
            flags, quads = read("BI")
            require(flags <= 7 and 0 < quads <= 16384, "invalid mesh")
            if effects:
                require(flags <= 1 and quads <= 1536 and quads % 6 == 0, "invalid overlay")
            # Each quad has four vertices of five little-endian floats.
            vertices = memoryview(take(80 * quads)).cast("f")
            require(math.isfinite(sum(vertices)) and min(vertices) > -4096 and max(vertices) < 4096,
                    "invalid vertex")
    if name.endswith("held_offhand.bin") and pos < len(data):
        header, n = read("4sI")
        require(header == b"LDC1" and 0 < n <= 8192, "bad left display count")
        displays = set()
        for _ in range(n):
            key = string()
            require(key.partition("#")[0] in keys and key not in displays, "unpaired left display")
            displays.add(key)
            if left_displays is not None:
                left_displays.add(key)
            values = read("12f")
            require(all(abs(v)<4096 for v in values), "invalid left display")
            a,b,c,d,e,f,g,h,i = values[:9]
            require(a*(e*i-f*h)-b*(d*i-f*g)+c*(d*h-e*g) > 1e-8, "degenerate left display")
    if profiles and "lanterns" in name and pos < len(data):
        require(take(4) == b"LAP1", "bad lantern profile")
        for _ in range(2):
            arm = read("14f")
            require(arm[0] == 1 and arm[7:10] == (0, 0, 0) and 0 < arm[10] <= 16
                    and all(abs(v) <= 360 for v in arm)
                    and all(abs(arm[i]) <= 2 for i in (1, 2, 3, 11, 12, 13)), "bad lantern pose")
    require(pos == len(data), "trailing data in " + name)
    return keys


PARTS = {"config/held_parts.bin", "config/held_parts.json"}


def check_parts(files, images, held=None):
    require(PARTS <= files.keys(), "missing articulated item bank or index")
    raw = files["config/held_parts.json"]
    require(len(raw) <= MIB, "oversized articulated item index")
    index = json.loads(raw)
    require(isinstance(index, dict) and index.get("version") == 1, "unknown articulated item version")
    profiles, display = index.get("models"), index.get("display")
    require(isinstance(profiles, dict) and 0 < len(profiles) <= 512 and isinstance(display, dict)
            and profiles.keys() == display.keys(), "inconsistent articulated item profiles")
    if held is not None:
        require(profiles.keys() <= held, "articulated item without a static model")

    def vector(values, size, bound):
        return isinstance(values, list) and len(values) == size and all(
            type(v) in (int, float) and abs(v) <= bound for v in values)

    expected = set()
    for key, bones in profiles.items():
        require(0 < len(key) <= 248 and isinstance(bones, list) and 0 < len(bones) <= 16,
                "invalid articulated item")
        require(isinstance(display[key], dict), "missing item transforms")
        for side, sign in (("left", -1), ("right", 1)):
            m = display[key].get(side)
            require(vector(m, 16, 512) and m[3::4] == [0, 0, 0, 1], "invalid display transform")
            det = (m[0]*(m[5]*m[10]-m[6]*m[9]) - m[1]*(m[4]*m[10]-m[6]*m[8])
                   + m[2]*(m[4]*m[9]-m[5]*m[8]))
            require(sign*det > 1e-6, "singular or mirrored display transform")
        names = set()
        for i, bone in enumerate(bones):
            require(isinstance(bone, dict) and isinstance(bone.get("name"), str)
                    and 0 < len(bone["name"]) <= 128 and bone["name"] not in names
                    and type(bone.get("parent")) is int and -1 <= bone["parent"] < i
                    and vector(bone.get("pivot"), 3, 512) and vector(bone.get("rotation"), 3, 32)
                    and "physics" in bone, "invalid articulated item bone")
            names.add(bone["name"])
            physics = bone["physics"]
            if physics is not None:
                limits = dict(up=180, down=180, force=1024, speed=128, camera=128, gravity=2048, motion=128)
                require(isinstance(physics, dict) and physics.get("mode") in ("forward", "full")
                        and isinstance(physics.get("invert", False), bool)
                        and all(type(physics.get(k)) in (int, float) and 0 <= physics[k] <= cap
                                for k, cap in limits.items()) and physics["speed"] > 0, "invalid part physics")
            expected.add(f"{key}/{i}")
    binary = "config/held_parts.bin"
    require(bank(files[binary], binary, images) == expected, "unpaired articulated item geometry")


def models(files):
    images = set()
    left_displays = set()
    meshes = {name: bank(files[name], name, images, left_displays) for name in BANKS}
    require(left_displays <= meshes["config/held_third_left.bin"], "missing left display variant")
    kinds = ("burn", "legacy", "freeze1", "freeze2", "freeze3", "mud1", "mud2", "mud3",
             "sweat1", "sweat2", "sweat3", "sweat4")
    require(meshes["config/arm_effects.bin"] == {side+k for side in ("wr", "wl", "sr", "sl") for k in kinds},
            "incomplete arm effects")
    for kind in ("held", "lanterns"):
        base = "config/" + kind
        keys = meshes[base + ".bin"]
        require(keys == meshes[base + "_third_right.bin"] == meshes[base + "_third_left.bin"],
                "unpaired " + kind + " meshes")
        require(meshes[base + "_offhand.bin"] == {k for k in keys if "#" not in k}, "offhand model mismatch")
    lanterns = {"minecraft:lantern", "minecraft:soul_lantern"}
    lanterns.update("minecraft:" + wax + state + "copper_lantern" for wax in ("", "waxed_")
                    for state in ("", "exposed_", "weathered_", "oxidized_"))
    require(meshes["config/lanterns.bin"] == lanterns, "incomplete lanterns")
    held = meshes["config/held.bin"]
    required = {"minecraft:" + key for key in ("bow", "crossbow", "crossbow#arrow", "crossbow#firework",
                "potion", "splash_potion", "lingering_potion", "ominous_bottle", "experience_bottle",
                "glass_bottle", "honey_bottle", "dragon_breath")}
    required.update(f"minecraft:{w}#pulling_{i}" for w in ("bow", "crossbow") for i in range(3))
    for key in ("potion#drink_", "honey_bottle#drink_honey_", "ominous_bottle#omin_drink_"):
        required.update(f"minecraft:{key}{i}" for i in range(20))
    # Minimum from the complete held-item export, including the variant keys.
    require(len(held) >= 851 and required <= held, "incomplete held models")
    optional = set()
    if "minecraft:elytra#gui" in held:
        require("minecraft:elytra" in held and WING_ATLAS in files and WING_ICON in files,
                "incomplete folded Elytra")
        require(json.loads(files[WING_ATLAS]) == {
            "resource_pack_name": "fabs_punchy", "texture_name": "atlas.items",
            "texture_data": {"fabs_punchy_folded_wings": {"textures": "textures/punchy/folded_wings"}}
        }, "unexpected item atlas override")
        require(files[WING_ICON].startswith(b"\x89PNG\r\n\x1a\n\x00\x00\x00\rIHDR" + struct.pack(">II",128,128)),
                "invalid folded Elytra icon")
        optional.update((WING_ATLAS,WING_ICON))
    require(("config/held.pose" in files)==("config/held_third_left.pose" in files),
            "incomplete display poses")
    for base in ("config/held","config/held_third_left"):
        path = base+".pose"
        if path not in files:
            continue
        data = files[path]
        keys = meshes[base+".bin"]
        prefix = b"PHF1"+sha256(files[base+".bin"]).digest()+struct.pack("<I",len(keys))
        require(data.startswith(prefix), "unmatched display poses")
        at = len(prefix)
        for key in sorted(keys):
            header = struct.pack("<H",len(key))+key.encode("ascii")
            require(data.startswith(header,at) and len(data)>=at+len(header)+48, "invalid display pose")
            at += len(header)
            require(all(abs(v)<4096 for v in struct.unpack_from("<12f",data,at)), "invalid display matrix")
            at += 48
        require(at==len(data), "unexpected display pose data")
        optional.add(path)
    if "config/held_glow.json" in files:
        if __package__:
            from . import held_glow
        else:
            import held_glow
        data = files[held_glow.NAME]
        images.update(held_glow.validate(data))
        require(json.loads(data).keys() <= held, "lights without corresponding models")
        optional.add(held_glow.NAME)
    if PARTS.intersection(files):
        check_parts(files, images, held)
        optional.update(PARTS)
    require(images == files.keys() - FILES - SOUNDS - optional - {"Playback-MIT.txt"},
            "missing or unreferenced item texture")
    for name in images:
        raw = files[name]
        require(raw.startswith(PNG) and TEXTURES + sha256(raw).hexdigest()[:24] + ".png" == name,
                "item texture digest mismatch")


def check_sounds(files, legacy=False):
    required = SOUNDS - {BOW_FILE} if legacy and BOW_FILE not in files else SOUNDS
    require(required <= files.keys(), "missing animation sound files")
    expected = {"fabs_punchy.inspect." + name: {
        "category": "ui", "sounds": [SOUND_ROOT + ("move3" if name == "move32" else name)]}
        for name in EFFECTS | {"move32"}}
    if BOW_FILE in required:
        expected["fabs_punchy.bow.load"] = {"category": "ui", "sounds": [BOW_SOUND]}
    require(json.loads(files[SOUND_DEFS]) == {"format_version": "1.14.0", "sound_definitions": expected},
            "incorrect inspection sound mapping")
    for path in required - {SOUND_DEFS}:
        data = files[path]
        require(data.startswith(b"OggS") and b"\x01vorbis" in data[:64], "invalid Vorbis effect " + path)


def read_zip(path, version, previous=False):
    require(path.name == f"{MOD}-{version}-client.zip", "archive filename")
    require(path.stat().st_size <= 256*MIB, "oversized ZIP")
    with path.open("rb") as stream:
        digest = file_digest(stream, "sha256").hexdigest()
        checksum = path.with_suffix(".zip.sha256").read_text("ascii").rstrip("\r\n")
        require(checksum == f"{digest}  {path.name}", "ZIP checksum or filename mismatch")
        stream.seek(0)
        with ZipFile(stream) as z:
            require(sum(e.file_size for e in z.infolist()) <= 256*MIB, "oversized archive contents")
            files = {}
            seen = set()
            for entry in z.infolist():
                raw = entry.filename
                require(raw == entry.orig_filename and raw.startswith(MOD + "/"), "invalid installation root")
                name = raw[len(MOD)+1:]
                require(name in FILES or name in SOUNDS or name in PARTS or name in (WING_ATLAS, WING_ICON, "Playback-MIT.txt", "config/held_glow.json", "config/held.pose", "config/held_third_left.pose") or
                        re.fullmatch(TEXTURES + r"[a-f0-9]{24}\.png", name),
                        "unexpected or unsafe path " + repr(raw))
                require(name.casefold() not in seen, "duplicate Windows path")
                seen.add(name.casefold())
                require(stat.S_IFMT(entry.external_attr >> 16) in (0, stat.S_IFREG)
                        and not entry.external_attr & 0x410 and not entry.flag_bits & 1,
                        "non-regular or encrypted ZIP entry")
                require(entry.compress_type in (ZIP_DEFLATED, ZIP_STORED)
                        and 0 < entry.file_size <= 64*MIB, "invalid ZIP entry")
                files[name] = z.read(entry)
    early = re.fullmatch(r"0\.1\.0-dev\.(\d+)", version)
    if SOUNDS.intersection(files) or not (early and int(early[1]) < 83):
        check_sounds(files, legacy=previous)
    # Earlier previews shipped no icons. A new release must include both.
    missing = FILES - files.keys()
    require(not missing or (previous and missing == ICONS), "missing files " + repr(sorted(missing)))
    native = json.loads(files["manifest.json"])
    require(dict(name=MOD, entry=DLL, version=version, type="native", platform="client").items() <= native.items()
            and not native.get("dependencies"), "native manifest")
    binary(files[DLL], version)
    return files, pack_version(files, version), digest


def simulate(files, place, preserve, old):
    """Compare manual extraction and lip on virtual filesystems. Never extract an input path."""
    manual = {"mods/" + MOD + "/" + name: data for name, data in files.items()}
    sources = {MOD + "/" + name: data for name, data in files.items()}
    placed = {place["dest"] + name[len(place["src"]):]: data for name, data in sources.items()
              if name.startswith(place["src"])}
    require(manual == placed and not SETTINGS.intersection(placed), "manual and lip installs differ")
    settings = {name: b'{"saved":true}\n' + b" " * i for i, name in enumerate(sorted(SETTINGS))}
    unrelated = {"mods/Other/manifest.json": b"other"}
    before = {DEST + name: data for name, data in old.items()} | settings | unrelated
    upgraded = {name: data for name, data in before.items() if not name.startswith(DEST) or name in preserve}
    upgraded.update(placed)
    require(upgraded == manual | settings | unrelated, "upgrade changed private data or kept a stale file")


def check(version, root=ROOT, archive=None, previous=None):
    require(re.fullmatch(VERSION, version), "invalid version")
    place, preserve = launcher(root, version)
    path = archive or root / "build" / "dist" / f"{MOD}-{version}-client.zip"
    files, current, digest = read_zip(path, version)
    require(files.get("Playback-MIT.txt") == (root / "src/third_party/playback/LICENSE").read_bytes(),
            "missing or stale Playback SDK notice")
    icon = (root / "icon.png").read_bytes()
    require(icon.startswith(PNG) and len(icon) >= 24 and struct.unpack_from(">II", icon, 16) == (1024, 1024)
            and all(files[name] == icon for name in ICONS)
            and json.loads(files["manifest.json"])["modmenu"]["icon"] == "icon.png", "icon mismatch")
    for name in PACK_JSON:
        require(files[name] == (root / name).read_bytes(), "pack differs from source at " + name)
        json.loads(files[name])
    clips(files)
    models(files)
    old = {DLL: b"old client", "config/held.bin": b"old models", TEXTURES + "obsolete.png": b"obsolete"}
    if previous:
        match = re.fullmatch(MOD + "-(" + VERSION + r")-client\.zip", previous.name)
        require(match and match[1] != version, "previous archive filename")
        old, prior, _ = read_zip(previous, match[1], True)
        require(current >= prior, "resource pack downgrade")
        if current == prior:
            packs = [{name: data for name, data in fs.items() if name.startswith(PACK)} for fs in (old, files)]
            require(packs[0] == packs[1], "changed resource pack needs a new version")
    simulate(files, place, preserve, old)
    return f"Verified {MOD} {version}, {len(files)} files, manual and lip install, settings preserved, SHA256 {digest}"


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("version")
    parser.add_argument("--archive", type=Path, help="complete client ZIP, defaults to build/dist")
    parser.add_argument("--previous", type=Path, help="previous complete ZIP for the upgrade comparison")
    args = parser.parse_args()
    try:
        print(check(args.version, archive=args.archive, previous=args.previous))
    except (BadZipFile, OSError, ValueError, KeyError, TypeError, IndexError, AttributeError, struct.error) as exc:
        parser.error(str(exc))
