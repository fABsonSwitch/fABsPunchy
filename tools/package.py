"""Package the native Windows client from the xmake output."""
import argparse
from hashlib import sha256
from io import BytesIO
import json
from pathlib import Path
import re
from struct import unpack_from
from zipfile import ZipFile, ZIP_DEFLATED

NAME = "fABsPunchy"
ROOT = Path(__file__).resolve().parents[1]


def add_textures(files, folder):
    textures = sorted((folder / "resource_packs/Punchy/textures/punchy/items").glob("*.png"))
    if not textures:
        raise ValueError("Missing held item textures")
    for path in textures:
        raw = path.read_bytes()
        if path.stem != sha256(raw).hexdigest()[:24] or not raw.startswith(b"\x89PNG"):
            raise ValueError("Invalid packed texture")
        key = path.relative_to(folder).as_posix()
        if files.setdefault(key, raw) != raw:
            raise ValueError("Conflicting item textures")


def add_effects(files, folder):
    # This bank is private and optional. Copy exactly its referenced
    # textures, even if the export directory also holds other meshes.
    name = "config/arm_effects.bin"
    data = (folder / name).read_bytes()
    if not 8 < len(data) <= 8*1024*1024 or unpack_from("<4sI", data) != (b"PHM3", 48):
        raise ValueError("Invalid arm effects cache")
    kinds = ("burn", "legacy", "freeze1", "freeze2", "freeze3", "mud1", "mud2", "mud3",
             "sweat1", "sweat2", "sweat3", "sweat4")
    expected = {side+kind for side in ("wr", "wl", "sr", "sl") for kind in kinds}
    pos = 8
    def take(n):
        nonlocal pos
        if pos+n > len(data):
            raise ValueError("Truncated arm effects cache")
        pos += n
        return data[pos-n:pos]
    def string():
        return take(unpack_from("<H", take(2))[0]).decode("ascii")
    images = set()
    for _ in range(48):
        key = string()
        if key not in expected or take(2) != b"\1\0":
            raise ValueError("Invalid arm effect key")
        expected.remove(key)
        digest = string()
        if not re.fullmatch("[0-9a-f]{24}", digest):
            raise ValueError("Invalid arm texture identifier")
        images.add(digest)
        frames, flags, count = unpack_from("<HBI", take(7))
        if frames or flags > 1 or not 0 < count <= 1536 or count % 6:
            raise ValueError("Invalid arm effect mesh")
        take(80*count)
    if pos != len(data):
        raise ValueError("Unexpected arm effects data")
    for digest in sorted(images):
        path = f"resource_packs/Punchy/textures/punchy/items/{digest}.png"
        image = (folder / path).read_bytes()
        if sha256(image).hexdigest()[:24] != digest or not image.startswith(b"\x89PNG"):
            raise ValueError("Invalid arm effect texture")
        if files.setdefault(path, image) != image:
            raise ValueError("Conflicting arm effect texture")
    files[name] = data



def package(root, local_clips=None, local_models=None, local_lanterns=None, local_effects=None,
            local_inspection_sounds=None):
    source = root / "bin" / NAME
    dll = NAME + ".dll"
    files = {name: (source / name).read_bytes() for name in ("manifest.json", dll)}
    manifest = json.loads(files["manifest.json"])
    version = re.search(r'local version = "([0-9a-z.-]+)"', (root / "xmake.lua").read_text())[1]
    required = dict(name=NAME, entry=dll, version=version, type="native", platform="client")
    if not required.items() <= manifest.items():
        raise ValueError("Manifest does not match this client")
    icon = (root / "icon.png").read_bytes()
    if (manifest.get("modmenu", {}).get("icon") != "icon.png"
            or not icon.startswith(b"\x89PNG\r\n\x1a\n")
            or unpack_from(">II", icon, 16) != (1024, 1024)):
        raise ValueError("Missing Punchy! icon or incorrect ModMenuBE reference")
    for path in ("icon.png", "resource_packs/Punchy/pack_icon.png"):
        if (source / path).read_bytes() != icon:
            raise ValueError(f"Rebuild the client to refresh {path}")
        files[path] = icon
    files["Playback-MIT.txt"] = (root / "src/third_party/playback/LICENSE").read_bytes()
    raw = files[dll]
    if len(raw) < 64 or not raw.startswith(b"MZ"):
        raise ValueError("Invalid DLL")
    pe = unpack_from("<I", raw, 60)[0]
    if (raw[pe:pe+6] != b"PE\0\0\x64\x86" or b"ll_mod_load\0" not in raw
            or (NAME + " " + version + " |").encode() not in raw
            or b"Motion samples views" in raw or b"CHECK grip" in raw or b"tune.txt" in raw
            or b"PUNCHY_REPLAY " in raw or b"PUNCHY_WORLD " in raw
            or re.search(rb"qa\d{2,4}[-.]", raw.lower().replace(b"\0", b""))):
        raise ValueError("Expected a matching x64 client without diagnostic counters")
    for path in ("manifest.json", "render_controllers/fabs_punchy.json", "animations/fabs_punchy.json",
                 "animation_controllers/fabs_punchy.json"):
        asset = f"resource_packs/Punchy/{path}"
        files[asset] = (root / asset).read_bytes()
        json.loads(files[asset])
    if local_clips is not None:
        folder = Path(local_clips)
        index = (folder / "index.json").read_bytes()
        data = (folder / "animations/player.animation.json").read_bytes()
        meta = json.loads(index)
        if (meta.get("schema") != 1 or meta.get("group") != "first"
                or meta.get("animation_sha256") != sha256(data).hexdigest()):
            raise ValueError("Inconsistent first-person animation export")
        tracks = json.loads(data)["animations"]
        for name in ("hand_out", "hand_in"):
            key = "animation.fabs_punchy.first." + name
            if key not in tracks or meta["clips"][key]["initial_speed"] != 2:
                raise ValueError("Missing hotbar animation or incompatible timeline")
        files["config/first/index.json"] = index
        files["config/first/animations/player.animation.json"] = data
    if local_models is not None:
        folder = Path(local_models)
        data = (folder / "config/held.bin").read_bytes()
        if data[:4] not in (b"PHM1", b"PHM2", b"PHM3") or not unpack_from("<I",data,4)[0]:
            raise ValueError("Invalid held item cache")
        files["config/held.bin"] = data
        if b"minecraft:elytra#gui" in data:
            atlas = "resource_packs/Punchy/textures/item_texture.json"
            image = "resource_packs/Punchy/textures/punchy/folded_wings.png"
            files[atlas] = (root / atlas).read_bytes()
            files[image] = (folder / image).read_bytes()
            if (json.loads(files[atlas])["texture_data"]["fabs_punchy_folded_wings"]["textures"]
                    != "textures/punchy/folded_wings" or files[image][:8] != b"\x89PNG\r\n\x1a\n"
                    or unpack_from(">II",files[image],16) != (128,128)):
                raise ValueError("Missing or inconsistent Elytra projection")
        hands = ["config/held_third_right.bin", "config/held_third_left.bin"]
        if any((folder / name).exists() for name in hands):
            for name in hands:
                bank = (folder / name).read_bytes()
                if len(bank) < 8 or bank[:4] != b"PHM3" or not 0 < unpack_from("<I",bank,4)[0] <= 8192:
                    raise ValueError("Invalid third-person held item cache")
                files[name] = bank
        if (any((folder/name).exists() for name in hands) and
                (folder/"config/held.pose").is_file() != (folder/"config/held_third_left.pose").is_file()):
            raise ValueError("Incomplete held display poses")
        for name in ("config/held","config/held_third_left"):
            meta = name+".pose"
            if (folder/meta).is_file():
                raw = (folder/meta).read_bytes()
                bank = files.get(name+".bin")
                if not bank or len(raw)>3*1024*1024 or raw[:40] != b"PHF1"+sha256(bank).digest()+bank[4:8]:
                    raise ValueError("Mismatched held display poses")
                files[meta] = raw
        profile = "config/held_offhand.bin"
        if (folder / profile).exists():
            data = (folder / profile).read_bytes()
            if (not all(name in files for name in hands) or len(data)<8 or data[:4]!=b"PHL1" or
                    not 0 < unpack_from("<I",data,4)[0] <= 8192):
                raise ValueError("Invalid first-person offhand profiles")
            files[profile] = data
        add_textures(files, folder)
        parts = ("config/held_parts.bin", "config/held_parts.json")
        if any((folder / k).is_file() for k in parts):
            if __package__:
                from .check_install import check_parts
            else:
                from check_install import check_parts
            files.update({k: (folder / k).read_bytes() for k in parts})
            images = set()
            check_parts(files, images)
            if not images <= files.keys():
                raise ValueError("Missing articulated item textures")
        if __package__:
            from . import held_glow
        else:
            import held_glow
        if (folder / held_glow.NAME).exists():
            data = (folder / held_glow.NAME).read_bytes()
            if not held_glow.validate(data) <= files.keys():
                raise ValueError("Missing held glow texture")
            files[held_glow.NAME] = data
    if local_lanterns is not None:
        folder = Path(local_lanterns)
        for suffix in ("", "_third_left", "_third_right", "_offhand"):
            name = f"config/lanterns{suffix}.bin"
            data = (folder / name).read_bytes()
            magic = b"PHL1" if suffix == "_offhand" else b"PHM3"
            if len(data) <= 8 or unpack_from("<4sI", data) != (magic, 10):
                raise ValueError(f"Invalid lantern data in {name}")
            files[name] = data
        add_textures(files, folder)
        if local_models is not None:
            held_glow.apply_lanterns(files, folder)
    if local_effects is not None:
        add_effects(files, Path(local_effects))
    if local_inspection_sounds is not None:
        if __package__:
            from .inspect_sounds import inspection_files
        else:
            from inspect_sounds import inspection_files
        files.update(inspection_files(local_inspection_sounds))
    archive = BytesIO()
    with ZipFile(archive, "w", compression=ZIP_DEFLATED) as out:
        for name, data in files.items():
            out.writestr(f"{NAME}/{name}", data)
    with ZipFile(archive) as check:
        if len(check.infolist()) != len(files) or any(
                check.read(f"{NAME}/{name}") != data for name, data in files.items()):
            raise ValueError("Invalid package")
    target = root / "build" / "dist" / f"{NAME}-{version}-client.zip"
    if local_models is not None:
        target = root / "build" / "local-models" / target.name
    elif local_lanterns is not None:
        target = root / "build" / "local-lanterns" / target.name
    elif local_effects is not None:
        target = root / "build" / "local-effects" / target.name
    elif local_clips is not None:
        target = root / "build" / "local" / target.name
    elif local_inspection_sounds is not None:
        target = root / "build" / "local-inspection" / target.name
    target.parent.mkdir(exist_ok=True, parents=True)
    target.write_bytes(archive.getvalue())
    digest = sha256(target.read_bytes()).hexdigest()
    target.with_suffix(".zip.sha256").write_text(f"{digest}  {target.name}\n", encoding="ascii")
    return target


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--local-clips", type=Path, help="Include a local first-person export in build/local only")
    parser.add_argument("--local-models", type=Path, help="Include privately converted held items in build/local-models only")
    parser.add_argument("--local-lanterns", type=Path, help="Include a private lantern export independently of 3D Items")
    parser.add_argument("--local-effects", type=Path, help="Include a private first-person arm overlay export")
    parser.add_argument("--local-inspection-sounds", type=Path, metavar="JAR",
                        help="Include private sword and pickaxe inspection effects from Punchy 3.2d")
    args = parser.parse_args()
    print(package(ROOT, args.local_clips, args.local_models, args.local_lanterns, args.local_effects,
                  args.local_inspection_sounds))
