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


def package(root, local_clips=None, local_models=None, local_lanterns=None):
    source = root / "bin" / NAME
    dll = NAME + ".dll"
    files = {name: (source / name).read_bytes() for name in ("manifest.json", dll)}
    manifest = json.loads(files["manifest.json"])
    version = re.search(r'local version = "([0-9a-z.-]+)"', (root / "xmake.lua").read_text())[1]
    required = dict(name=NAME, entry=dll, version=version, type="native", platform="client")
    if not required.items() <= manifest.items():
        raise ValueError("Manifest does not match this client")
    raw = files[dll]
    if len(raw) < 64 or not raw.startswith(b"MZ"):
        raise ValueError("Invalid DLL")
    pe = unpack_from("<I", raw, 60)[0]
    if (raw[pe:pe+6] != b"PE\0\0\x64\x86" or b"ll_mod_load\0" not in raw
            or (NAME + " " + version + " |").encode() not in raw
            or b"Motion samples views" in raw or b"CHECK grip" in raw or b"tune.txt" in raw):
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
        hands = ["config/held_third_right.bin", "config/held_third_left.bin"]
        if any((folder / name).exists() for name in hands):
            for name in hands:
                bank = (folder / name).read_bytes()
                if len(bank) < 8 or bank[:4] != b"PHM3" or not 0 < unpack_from("<I",bank,4)[0] <= 8192:
                    raise ValueError("Invalid third-person held item cache")
                files[name] = bank
        profile = "config/held_offhand.bin"
        if (folder / profile).exists():
            data = (folder / profile).read_bytes()
            if (not all(name in files for name in hands) or len(data)<8 or data[:4]!=b"PHL1" or
                    not 0 < unpack_from("<I",data,4)[0] <= 8192):
                raise ValueError("Invalid first-person offhand profiles")
            files[profile] = data
        add_textures(files, folder)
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
    elif local_clips is not None:
        target = root / "build" / "local" / target.name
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
    args = parser.parse_args()
    print(package(ROOT, args.local_clips, args.local_models, args.local_lanterns))
