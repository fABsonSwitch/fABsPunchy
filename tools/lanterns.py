"""Bake independent Punchy first- and third-person lantern meshes from local reference assets."""
import argparse
import hashlib
import json
import math
from pathlib import Path
import struct
from zipfile import ZipFile

import held_glow
from held_models import asset, corners, mesh, rotate, string, third_transform, transform
from j3ds_animation import bake_texture


# In 26.4 the four waxed item definitions resolve the corresponding unwaxed
# model. The pack's identically named waxed model files reference absent PNGs.
COPPER = ("copper_lantern", "exposed_copper_lantern", "weathered_copper_lantern", "oxidized_copper_lantern")
MODELS = {"minecraft:"+name: "minecraft:item/"+name
          for name in ("lantern", "soul_lantern", *COPPER)}
MODELS.update({"minecraft:waxed_"+name: "minecraft:item/"+name for name in COPPER})


def resolve(pack, ref, parents=()):
    if ref in parents or len(parents) >= 16:
        raise ValueError(f"Recursive model parent: {ref}")
    obj = json.loads(pack.read(asset(ref, "models", "json")))
    parent = obj.get("parent")
    inherited = resolve(pack, parent, (*parents, ref)) if parent else {}
    for key in ("display", "textures"):
        obj[key] = {**inherited.get(key, {}), **obj.get(key, {})}
    return {**inherited, **obj}


def profile_values(profile):
    values = [profile["scale"]]
    values.extend(profile[key+c] for key in ("off", "rot", "pivot") for c in "XYZ")
    if not 0 < values[0] <= 16 or any(not math.isfinite(v) or abs(v)>4096 for v in values):
        raise ValueError("Invalid lantern grip profile")
    return struct.pack("<10f", *values)


def grip_profile(model, profile, hand):
    """Attach the top of the loop to Punchy's first-person pendulum."""
    links = [e for e in model["elements"] if e.get("name")=="Chain"]
    if not links:
        raise ValueError("Missing lantern handle")
    bar = max(links, key=lambda e: e["to"][1])
    centre = [sum(coords)/8 for coords in zip(*corners(bar))]
    anchor = third_transform(model,hand)(centre)
    # Both banks start with the third-person display. Keep that display in
    # third person. In first person undo its steep tilt, then apply the
    # pack's first-person angles and the JAR's lantern tuning, in that order.
    def display(view):
        data = model["display"][view+"_"+hand+"hand"]
        x,y,z = data["rotation"]
        return ([x,-y,-z] if hand == "left" else [x,y,z]), data["scale"]
    third, scale = display("thirdperson")
    first, target = display("firstperson")
    if scale != target:
        raise ValueError("Incompatible lantern display scales")
    tuning = [profile["rot"+c] for c in "XYZ"]
    def turn(axis):
        v = rotate(axis,[-a for a in third],"xyz")
        return rotate(rotate(v,first),tuning)
    # Encode the combined rotation in the XYZ order used in both the
    # baked right-hand mesh and the PHL1 left-hand transform.
    x,y,z = (turn(axis) for axis in ((1,0,0),(0,1,0),(0,0,1)))
    angles = math.atan2(-z[1],z[2]), math.asin(z[0]), math.atan2(-y[0],x[0])
    result = dict(profile)
    for i,c in enumerate("XYZ"):
        result["rot"+c] = math.degrees(angles[i])
        # Centre minus the stock item translation, in blocks. This makes
        # the handle's pre-rotation vector zero in either hand.
        result["off"+c] = (0,-.11,.13)[i] - anchor[i]/16
    return result


def tuning(punchy, punched):
    template = "resourcepacks/punchy/assets/minecraft/punchy/compat/tuning_template.json"
    default = json.loads(punchy.read(template))["item"]["LANTERN"]
    path = "assets/minecraft/punchy/compat/punchy_lantern.json"
    if punched is None or path not in punched.namelist():
        return default["transforms"], b""
    entries = json.loads(punched.read(path))["itemSpecific"]
    # One spring and one pair of arms persist across finish changes.
    # Reject mixed sets instead of applying the wrong pivot to a variant.
    def pair(item):
        values = entries.get(item, {})
        return tuple(values.get(key, default[key]) for key in ("transforms","armTransforms"))
    profiles, arms = pair("minecraft:lantern")
    if any(pair(item) != (profiles, arms) for item in MODELS):
        raise ValueError("Mixed lantern grip profiles")
    trailer = bytearray(b"LAP1")
    for hand in ("right","left"):
        arm, item = arms[hand], profiles[hand]
        if arm["scale"] != 1 or any(arm["pivot"+c] != 0 for c in "XYZ"):
            raise ValueError("Unsupported lantern arm pivot or scale")
        trailer.extend(profile_values(arm))
        trailer.extend(struct.pack("<4f",item["scale"],*(item["pivot"+c] for c in "XYZ")))
    return profiles, trailer


def build(pack, punchy, out, *, punched=None):
    profiles, trailer = tuning(punchy, punched)
    profile_values(profiles["left"])
    profile_values(profiles["right"])
    count = struct.pack("<I", len(MODELS))
    caches = {hand: bytearray(b"PHM3"+count) for hand in (None, "right", "left")}
    offhand = bytearray(b"PHL1"+count)
    used = {}
    emitters = held_glow.collect(punched) if punched else {}
    points = {}
    quads = 0
    for item, ref in sorted(MODELS.items()):
        model = resolve(pack, ref)
        if not model.get("elements") or any("thirdperson_"+h+"hand" not in model["display"] for h in ("right","left")):
            raise ValueError("Incomplete lantern model: "+ref)
        right = grip_profile(model,profiles["right"],"right")
        left = grip_profile(model,profiles["left"],"left")
        profile_values(right)
        if item in emitters:
            point = held_glow.local_point(emitters[item])
            # The left profile is applied by the offhand renderer at draw time.
            points[item] = {"right": transform(model,right)(point),
                            "left": third_transform(model,"left")(point)}
        offhand.extend(string(item)+profile_values(left))
        for hand, buf in caches.items():
            chunks = mesh(model, right if hand is None else {}, third_hand=hand)
            if len(chunks) != 1:
                raise ValueError("Unexpected lantern material count for "+ref)
            tex, data = next(iter(chunks.items()))
            if not data or len(data) % 80 or len(data)//80 > 16384:
                raise ValueError("Invalid lantern quads for "+ref)
            if tex not in used:
                raw, schedule = bake_texture(pack, tex)
                key = hashlib.sha256(raw).hexdigest()[:24]
                used[tex] = key, raw, schedule
            key, _, schedule = used[tex]
            # The pack uses alpha cutout, ordinary item lighting and no
            # custom shader channels. Preserve its complete frame sequence.
            buf.extend(string(item)+struct.pack("<H",1)+string(key)+schedule)
            buf.extend(struct.pack("<BI",0,len(data)//80)+data)
            if hand is None:
                quads += len(data)//80
    config = out/"config"
    textures = out/"resource_packs/Punchy/textures/punchy/items"
    config.mkdir(parents=True, exist_ok=True)
    textures.mkdir(parents=True, exist_ok=True)
    for key, raw, _ in used.values():
        (textures/(key+".png")).write_bytes(raw)
    for hand, buf in caches.items():
        name = f"lanterns_third_{hand}.bin" if hand else "lanterns.bin"
        (config/name).write_bytes(buf)
    # Keep the arm data and both pivots in this same set. A normal export
    # without a compatibility pack remains byte-identical to the old bank.
    (config/"lanterns_offhand.bin").write_bytes(offhand + trailer)
    # Build-only metadata. Package with these meshes, never the generic item grip.
    binding = {"sha256": hashlib.sha256(caches[None]+caches["left"]).hexdigest(), "points": points}
    (config/"lantern_glow.json").write_bytes(json.dumps(binding,allow_nan=False).encode())
    return {"ids": sorted(MODELS), "textures": len(used), "quads_per_bank": quads}


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("lanterns", type=Path)
    parser.add_argument("punchy", type=Path)
    parser.add_argument("out", type=Path)
    parser.add_argument("--punched", type=Path, help="Optional Punched J3DS lantern and arm tuning")
    args = parser.parse_args()
    with ZipFile(args.lanterns) as pack, ZipFile(args.punchy) as punchy:
        if args.punched:
            with ZipFile(args.punched) as patch:
                result = build(pack, punchy, args.out, punched=patch)
        else:
            result = build(pack, punchy, args.out)
        print(json.dumps(result, indent=2))
