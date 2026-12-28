"""Build the optional main-hand mesh cache from local Java resource packs."""
import argparse
import collections
import hashlib
import json
import math
from pathlib import Path
import struct
from zipfile import ZipFile

# Vertices run from the top-left corner around each outward-facing Java quad.
FACES = dict(north=(6,4,0,2), south=(3,1,5,7), west=(2,0,1,3),
             east=(7,5,4,6), up=(2,3,7,6), down=(1,0,4,5))
ZERO = (0., 0., 0.)


def rotate(point, angles, order="zyx"):
    p = list(point)
    for axis in order:
        k = "xyz".index(axis)
        if not angles[k]:
            continue
        a, b = (k+1)%3, (k+2)%3
        r = math.radians(angles[k])
        c, s = math.cos(r), math.sin(r)
        p[a], p[b] = c*p[a]-s*p[b], s*p[a]+c*p[b]
    return p


def move(p, delta, scale=1.):
    return [a+b*scale for a,b in zip(p,delta,strict=True)]


def corners(element):
    r = element.get("rotation", {})
    origin = r.get("origin", ZERO)
    angles = [r.get(i, 0) for i in "xyz"]
    if "axis" in r:
        angles["xyz".index(r["axis"])] = r["angle"]
    if r.get("rescale"):
        raise ValueError("Unsupported rescaled element")
    for key in range(8):
        p = [element["to" if key & (4 >> i) else "from"][i] for i in range(3)]
        yield move(rotate(move(p, origin, -1), angles, "xyz"), origin)


def uv(face):
    u, v, x, y = face["uv"]
    base = [(u,v), (u,y), (x,y), (x,v)]
    turns, rem = divmod(face.get("rotation",0),90)
    if rem:
        raise ValueError("Invalid face rotation")
    return [(a/16, b/16) for a,b in base[turns%4:] + base[:turns%4]]


def profiles(patch):
    groups, members, specific = {}, {}, {}
    for path in sorted(patch.namelist()):
        if "/punchy/compat/" not in path or not path.endswith(".json"):
            continue
        root = json.loads(patch.read(path))
        for g in root.get("customGroups", []):
            for name in g.get("items", []):
                members[name] = g["name"]
        for category, table in (("item", groups), ("itemSpecific", specific)):
            for name, data in root.get(category, {}).items():
                if "right" in data.get("transforms", {}):
                    table[name] = data["transforms"]["right"]
    return {**{i:groups[g] for i,g in members.items() if g in groups}, **specific}


def transform(model, profile):
    # Punchy 3.2d renders the third-person display variant on the first-person arm.
    display = model.get("display", {}).get("thirdperson_righthand", {})
    scale = display.get("scale", (1,1,1))
    angles = display.get("rotation", ZERO)
    translation = display.get("translation", ZERO)
    def triple(name):
        return [profile.get(name+c,0) for c in "XYZ"]
    pivot = triple("pivot")
    offset = move(triple("off"),(-.04,-.03,-.02))
    tuning = triple("rot")
    factor = profile.get("scale",1)
    def vertex(point):
        centered = [(a-8)*s for a,s in zip(point,scale,strict=True)]
        p = move(rotate(centered, angles), translation)
        p = move(p, offset, 16)
        p = move(rotate(move(p,(-.04,-.14,.11),-16),tuning),(-.04,-.14,.11),16)
        return [factor*(a+b*16) for a,b in zip(p,pivot,strict=True)]
    return vertex


def asset(name, category, suffix):
    domain, _, value = name.partition(":") if ":" in name else ("minecraft",":",name)
    return f"assets/{domain}/{category}/{value}.{suffix}"


def mesh(model, profile):
    textures = model.get("textures", {})
    out = collections.defaultdict(bytearray)
    place = transform(model,profile)
    for element in model.get("elements", []):
        points = list(map(place,corners(element)))
        for side, face in element.get("faces",{}).items():
            key = face["texture"]
            for _ in range(len(textures)+1):
                if not key.startswith("#"):
                    break
                key = textures[key[1:]]
            else:
                raise ValueError("Circular texture reference")
            buf = out[asset(key,"textures","png")]
            for index, coord in zip(FACES[side],uv(face),strict=True):
                block = (*points[index],*coord)
                if not all(math.isfinite(x) and abs(x)<4096 for x in block):
                    raise ValueError("Invalid vertex")
                buf.extend(struct.pack("<5f",*block))
    return out


def string(value):
    data = value.encode("ascii")
    return struct.pack("<H",len(data))+data


def rod_parts_display(model, patch, ref):
    """Place the two J3DS rods in the matching Punched model-parts space."""
    files = "assets/minecraft/punchy/model_parts_items/"
    definition = files+"definitions/canas/fishing_rod.json"
    if ref not in ("minecraft:item/fishing_rod_3d", "minecraft:item/fishing_rod_cast_3d"):
        return model
    if definition not in patch.namelist():
        return model
    parts = json.loads(patch.read(definition))
    if "minecraft:fishing_rod" not in parts.get("items", []):
        return model
    if ref.endswith("_cast_3d"):
        parts = parts.get("state_models", {}).get("fishing_rod_cast", {})
    geo = files+"geo/canas/"+ref.rsplit("/",1)[-1].removesuffix("_3d")+".geo.json"
    if parts.get("geo") != "minecraft:"+geo.removeprefix("assets/minecraft/") or geo not in patch.namelist():
        return model
    fixed = model.get("display", {}).get("fixed", {})
    shift = fixed.get("translation", [])
    if len(shift) != 3 or set(fixed) != {"translation"}:
        return model
    # Bedrock model parts mirror X. Verify the same grip-end cuboid in
    # both sources before bypassing the vanilla third-person transform.
    geometry = json.loads(patch.read(geo)).get("minecraft:geometry", [])
    bones = geometry[0].get("bones", []) if geometry else []
    cubes = next((b.get("cubes", []) for b in bones if b.get("name")=="rod"), [])
    if not cubes or any(len(cubes[0].get(k, [])) != 3 for k in ("origin", "size")):
        return model
    cube = cubes[0]
    x,y,z = cube["origin"]
    low = [-x-cube["size"][0], y, z]
    if not any(math.dist(move(e["from"],shift),low) < .0001 and
               math.dist(move(e["to"],e["from"],-1),cube["size"]) < .0001 for e in model["elements"]):
        return model
    # transform() subtracts (8,8,8) for regular item displays.
    return dict(model, display={"thirdperson_righthand":{"translation":move(shift,(8,8,8))}})


def build(base,patch,root):
    from j3ds_rules import inspect_items
    from j3ds_animation import bake_texture, _rgba_rows, _size
    schedules = {}
    materials = {}
    rules = inspect_items(base)
    transforms = profiles(patch)
    textures = root/"resource_packs/Punchy/textures/punchy/items"
    textures.mkdir(parents=True,exist_ok=True)
    cache = root/"config/held.bin"
    cache.parent.mkdir(parents=True,exist_ok=True)
    entries, used, missing = [], {}, {}
    count = 0
    jobs = {}
    for item, variants in rules.variants.items():
        for ref in variants:
            key = item if ref == rules.models[item] else item+"#"+ref.rsplit("/",1)[-1]
            if key in jobs:
                raise ValueError(f"Duplicate variant: {key}")
            jobs[key] = (ref, rules.java_ids[item])
    for item, (ref, java_id) in sorted(jobs.items()):
        path = asset(ref,"models","json")
        if path not in base.namelist():
            missing[item] = path
            continue
        model = json.loads(base.read(path))
        profile = transforms.get(java_id,{})
        if java_id == "minecraft:fishing_rod":
            model = rod_parts_display(model,patch,ref)
        chunks = mesh(model,profile)
        if not chunks:
            missing[item] = "no cuboids: "+ref
            continue
        buf = bytearray(string(item))
        buf.extend(struct.pack("<H",len(chunks)))
        for name, data in sorted(chunks.items()):
            if name not in used:
                raw, schedules[name] = bake_texture(base, name)
                # Java 26.3+ uses specific alpha bytes as lighting markers.
                # Preserve the original map and classify fully emissive sheets.
                alpha = set()
                if raw[24:29] == bytes((8,6,0,0,0)):
                    alpha = {a for row in _rgba_rows(raw,*_size(raw)) for a in row[3::4] if a}
                flags = int(any(a < 249 for a in alpha))
                if alpha and alpha <= {249,252,253}:
                    flags |= 2
                if name == "assets/minecraft/textures/item/items/potion_overlay.png":
                    flags |= 4
                materials[name] = flags
                key = hashlib.sha256(raw).hexdigest()[:24]
                (textures/(key+".png")).write_bytes(raw)
                used[name] = key
            count += len(data)//80
            buf.extend(string(used[name]))
            buf.extend(schedules[name])
            buf.append(materials[name])
            buf.extend(struct.pack("<I",len(data)//80))
            buf.extend(data)
        entries.append(buf)
    cache.write_bytes(b"PHM3"+struct.pack("<I",len(entries))+b"".join(entries))
    return dict(defaults=len(rules.models),models=len(entries),quads=count,textures=len(set(used.values())),
                missing=missing,unhandled=rules.unhandled,profiles=len(transforms))


if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("models",type=Path)
    parser.add_argument("patch",type=Path)
    parser.add_argument("out",type=Path)
    args=parser.parse_args()
    with ZipFile(args.models) as base, ZipFile(args.patch) as patch:
        print(json.dumps(build(base,patch,args.out),indent=2))
