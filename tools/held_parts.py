"""Export Punched J3DS first-person model parts and their pendulum bindings."""
import argparse
from hashlib import sha256
import json
import math
from pathlib import Path
import re
import struct
from zipfile import ZipFile

from held_models import idle_model, lighting_layers, move, profiles, rotate, string, third_transform, transform
from j3ds_animation import _size

PARTS = "assets/minecraft/punchy/model_parts_items/"
ZERO = (0., 0., 0.)
# Punchy BedrockItemRenderer.getQuadVertices. A set bit selects x2, y2 or z2.
FACES = {"west": (3, 2, 0, 1), "east": (6, 7, 5, 4),
         "north": (2, 6, 4, 0), "south": (7, 3, 1, 5),
         "up": (3, 7, 6, 2), "down": (0, 4, 5, 1)}
AXES = (("east", "west"), ("up", "down"), ("north", "south"))


def vector(values, length=3):
    if len(values) != length or not all(math.isfinite(x) and abs(x) < 4096 for x in values):
        raise ValueError("Invalid vector")
    return tuple(values)


def relative(point, parent):
    x, y, z = move(vector(point), parent, -1)
    return -x, y, z


def angles(record):
    x, y, z = vector(record.get("rotation", ZERO))
    return -x, -y, z


def quads(cube, bone_pivot, width, height):
    """Cube coordinates relative to their bone. Bake cube rotations only."""
    if set(cube) - {"origin", "size", "uv", "rotation", "pivot"}:
        raise ValueError("Unsupported cube attributes")
    origin = vector(cube["origin"])
    sx, sy, sz = vector(cube["size"])
    if min(sx, sy, sz) < 0:
        raise ValueError("Negative cube size")
    x, y, z = relative(origin, bone_pivot)
    low, high = (x - sx, y, z), (x, y + sy, z + sz)
    pivot = relative(cube.get("pivot", origin), bone_pivot)
    turn = angles(cube)
    points = []
    for mask in range(8):
        pos = [high[i] if (4 >> i) & mask else low[i] for i in range(3)]
        points.append(move(rotate(move(pos, pivot, -1), turn, "xyz"), pivot))
    thin = [i for i, delta in enumerate((sx, sy, sz)) if delta <= .001]
    if len(thin) > 1:
        raise ValueError("Unsupported one-dimensional model part")
    if not isinstance(cube["uv"], dict):
        raise ValueError("Expected explicit UV faces")
    for face, info in cube["uv"].items():
        if face not in FACES:
            raise ValueError("Unknown face " + face)
        if thin and face not in AXES[thin[0]]:
            continue
        u, v = vector(info["uv"], 2)
        du, dv = vector(info["uv_size"], 2)
        # GeoLoader reflects the bounds across X. p32$cubeQuads swaps U.
        u0, u1 = (u + du) / width, u / width
        v0, v1 = v / height, (v + dv) / height
        coords = [(u0, v0), (u1, v0), (u1, v1), (u0, v1)]
        count = (int(info.get("uv_rotation", info.get("rotation", 0))) % 360) // 90
        vertices = []
        for index, mask in enumerate(FACES[face]):
            uv = coords[(index + count) % 4]
            vertices.extend(vector(points[mask]))
            vertices.extend(max(0., min(1., a)) for a in uv)
        yield struct.pack("<20f", *vertices)


def physics(definition):
    result = {}
    for group in definition.get("bone_physics", []):
        for bone, entries in group.items():
            if bone in result or len(entries) != 1:
                raise ValueError("Invalid bone binding: " + bone)
            src = entries[0]
            mode = src["pendulum_mode"].lower().removesuffix("_pendulum")
            if mode not in ("full", "forward"):
                raise ValueError("Unsupported pendulum mode: " + mode)
            data = dict(limit=src["limitDeg"], up=src["limitDegUp"], down=src["limitDegDown"],
                        force=src["force"], speed=src["speed"], camera=src["cameraSens"],
                        gravity=src["gravity"], motion=src["motion_sens"])
            if not all(math.isfinite(v) and 0 <= v < 4096 for v in data.values()):
                raise ValueError("Invalid model-part physics")
            result[bone] = dict(data, mode=mode, invert=bool(src.get("invert", False)))
    return result


def display(source, profile, hand, item=""):
    # ItemTransform.Deserializer scales translation by 1/16. The first-person
    # BedrockItemRenderer applies another 1/16 to that translation, then an
    # X mirror for the left hand. The caller's socket already converts pixels.
    view = source.get("display", {})
    row = view.get("firstperson_" + hand + "hand", view.get("firstperson_righthand", {}))
    shift = [max(-5., min(5., value / 16)) / 16 for value in vector(row.get("translation", ZERO))]
    size = vector(row.get("scale", (1., 1., 1.)))
    orient = vector(row.get("rotation", ZERO))
    if source.get("parent") or any(abs(v) > 4 for v in size):
        raise ValueError("Unsupported inherited or oversized display")
    # Left profiles are already in pass.offModel. Main hand profiles are
    # normally baked into held.bin and therefore included in this matrix.
    right = transform({}, profile)
    # Pattern poles and cloth use the static model's 16-pixel coordinates.
    # Keep the pole on the same grip when the animated pass takes over.
    pattern = None
    if item.endswith("_banner_pattern"):
        idle = idle_model(source, item, hand)
        pattern = third_transform(idle, hand) if hand == "left" else transform(idle, profile)

    def apply(point):
        if pattern:
            x, y, z = pattern(point)
            return (-x if hand == "left" else x, y, z)
        x, y, z = move(point, (-.5, -.5, -.5))
        value = (-x if hand == "left" else x, y, z)
        value = move(rotate([a * b for a, b in zip(value, size)], orient), shift)
        value = move(value, (.5, 0, .5))
        return value if hand == "left" else right(move(value, (8, 8, 8)))

    origin = apply(ZERO)
    columns = []
    for axis in ((1, 0, 0), (0, 1, 0), (0, 0, 1)):
        columns.extend(vector(move(apply(axis), origin, -1)))
        columns.append(0)
    return columns + list(vector(origin)) + [1]


def key_for(item, cast):
    if not re.fullmatch(r"minecraft:[a-z0-9_]{1,64}", item):
        raise ValueError("Unsupported item identifier")
    if cast:
        if item != "minecraft:fishing_rod":
            raise ValueError("Invalid cast item")
        return item + "#fishing_rod_cast_3d"
    if item.endswith("_banner"):
        return "minecraft:banner" + ("" if item == "minecraft:black_banner" else "#" + item[10:] + "_3d")
    return item


def asset(pack, name, directory, suffix):
    if not re.fullmatch(r"minecraft:punchy/model_parts_items/" + directory + r"/[a-z0-9_/.-]+", name):
        raise ValueError("Invalid resource identifier")
    key = "assets/minecraft/" + name.removeprefix("minecraft:") + suffix
    if ".." in key or pack.getinfo(key).file_size > 2**20:
        raise ValueError("Invalid model resource")
    return pack.read(key)


def compile_models(models, pack):
    styles = profiles(pack)
    index = dict(version=1, models={}, display={})
    bank, files = [], {}
    definitions = sorted(name for name in pack.namelist()
                         if name.startswith(PARTS + "definitions/") and name.endswith(".json"))
    if not definitions or len(definitions) > 512 or len(set(definitions)) != len(definitions):
        raise ValueError("Invalid model-parts definitions")
    for name in definitions:
        if pack.getinfo(name).file_size > 2**20:
            raise ValueError("Oversized definition")
        definition = json.loads(pack.read(name))
        if set(definition) - {"items", "geo", "texture", "bone_physics", "state_models"}:
            raise ValueError("Unsupported model-parts definition " + name)
        item, = definition["items"]
        texture = asset(pack, definition["texture"], "textures", ".png")
        width, height = _size(texture)
        if max(width, height) > 1024:
            raise ValueError("Oversized model texture")
        layers = []
        for png, flag in lighting_layers(texture):
            key = sha256(png).hexdigest()[:24]
            if files.setdefault(key, png) != png:
                raise ValueError("Texture collision")
            layers.append(string(key) + struct.pack("<HB", 0, flag))
        if not layers:
            raise ValueError("Model has no visible texture")
        settings = physics(definition)
        states = definition.get("state_models", {})
        if set(states) - {"fishing_rod_cast"}:
            raise ValueError("Unsupported item state")
        for state, desc in [("", definition), *states.items()]:
            key = key_for(item, bool(state))
            if key in index["models"]:
                raise ValueError("Duplicate profile " + key)
            ref = item[10:] + ("_cast" if state else "") + "_3d.json"
            source = json.loads(models.read("assets/minecraft/models/item/" + ref))
            profile = styles[item]
            index["display"][key] = {h: display(source, profile, h, item) for h in ("right", "left")}
            geometry, = json.loads(asset(pack, desc["geo"], "geo", ""))["minecraft:geometry"]
            info = geometry["description"]
            if (info["texture_width"], info["texture_height"]) != (width, height):
                raise ValueError("Mismatched model texture dimensions")
            parts, parents = [], {}
            for bone in geometry["bones"]:
                idx = len(parts)
                label = bone["name"]
                if label in parents or not re.fullmatch("[a-z0-9_]{1,64}", label) or idx >= 64:
                    raise ValueError("Invalid model part")
                parent, root = parents[bone["parent"]] if "parent" in bone else (-1, ZERO)
                pivot = vector(bone["pivot"])
                parents[label] = idx, pivot
                data = b"".join(quad for cube in bone["cubes"] for quad in quads(cube, pivot, width, height))
                if not data or len(data) > 80*16384:
                    raise ValueError("Invalid bone geometry " + label)
                parts.append(dict(name=label, parent=parent, pivot=relative(pivot, root),
                                  rotation=list(map(math.radians, angles(bone))),
                                  physics=settings.get(label)))
                entry = string(f"{key}/{idx}") + struct.pack("<H", len(layers))
                mesh = struct.pack("<I", len(data)//80) + data
                bank.append(entry + b"".join(layer + mesh for layer in layers))
            if not parts or (not state and settings.keys() - parents.keys()):
                raise ValueError("Missing profile bone")
            index["models"][key] = parts
    cache = b"PHM3" + struct.pack("<I", len(bank)) + b"".join(bank)
    if len(cache) > 64*1024**2 or len(bank) > 8192:
        raise ValueError("Oversized model-parts cache")
    return index, cache, files


def build(models, pack, config, textures):
    with ZipFile(models) as base, ZipFile(pack) as patch:
        index, payload, files = compile_models(base, patch)
    config.mkdir(exist_ok=True, parents=True)
    textures.mkdir(exist_ok=True, parents=True)
    for key, png in files.items():
        target = textures/(key + ".png")
        if target.exists() and target.read_bytes() != png:
            raise ValueError("Unexpected texture collision")
        if not target.exists():
            target.write_bytes(png)
    index_file = json.dumps(index, sort_keys=True, separators=(",", ":"), allow_nan=False)
    (config/"held_parts.bin").write_bytes(payload)
    (config/"held_parts.json").write_text(index_file + "\n", encoding="ascii", newline="\n")
    bones = [p for model in index["models"].values() for p in model]
    return dict(models=len(index["models"]), bones=len(bones), physics=sum(p["physics"] is not None for p in bones),
                textures=len(files), bytes=len(payload))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("models", "pack", "config", "textures"):
        parser.add_argument("--" + name, type=Path, required=True)
    print(json.dumps(build(**vars(parser.parse_args()))))
