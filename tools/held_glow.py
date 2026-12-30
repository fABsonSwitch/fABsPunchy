"""Export model-attached item particles from the local Punchy tuning packs."""
import hashlib
import json
import math
from pathlib import Path
import re
from zipfile import ZipFile
from contextlib import nullcontext

NAME = "config/held_glow.json"
IMAGES = "resource_packs/Punchy/textures/punchy/items/"
DARK = ("blur_glow_at_dark", "bright_at_dark", "dark_bright", "bright_in_dark",
        "bright_at_night", "night_bright", "full_night_light", "night_fullbright")


def collect(source):
    docs = [json.loads(source.read(n)) for n in sorted(source.namelist())
            if "/punchy/compat/" in n and n.endswith(".json")]
    members = {g["name"]:g["items"] for d in docs for g in d.get("customGroups", [])}
    result = {}
    for key in ("item", "itemSpecific"):
        for doc in docs:
            for target, values in doc.get(key, {}).items():
                if "particle_emitters" not in values:
                    continue
                entries = values["particle_emitters"]
                if not any(v.get("lock_in_model") for v in entries):
                    continue
                if len(entries) != 1 or entries[0].get("target") != "item_center" or entries[0].get("triggers"):
                    raise ValueError("Unsupported item light in " + target)
                for item in (members.get(target, []) if key=="item" else [target]):
                    result[item] = entries[0]
    return result


def local_point(emitter):
    # The script uses blocks relative to the item centre. Meshes use pixels.
    local = [8+16*v for v in emitter.get("offset", (0,0,0))]
    if len(local)!=3 or not all(math.isfinite(v) for v in local):
        raise ValueError("Invalid held light centre")
    return local


def apply_lanterns(files, folder):
    """Rebind existing lights to the selected lantern bank, leaving material rules intact."""
    path = folder/"config/lantern_glow.json"
    if NAME not in files or not path.exists():
        return
    if path.stat().st_size > 65536:
        raise ValueError("Oversized lantern attachment data")
    data = json.loads(path.read_bytes())
    banks = files["config/lanterns.bin"]+files["config/lanterns_third_left.bin"]
    if data["sha256"] != hashlib.sha256(banks).hexdigest():
        raise ValueError("Lantern lights and meshes belong to different exports")
    records = json.loads(files[NAME])
    for key, points in data["points"].items():
        if (not re.fullmatch(r"minecraft:(?:lantern|soul_lantern|(?:waxed_)?(?:exposed_|weathered_|oxidized_)?copper_lantern)",key)
                or not isinstance(points,dict) or set(points)!={"right","left"}
                or not all(isinstance(xyz,list) and len(xyz)==3 and
                           all(type(v) in (float,int) and abs(v)<=256 for v in xyz)
                           for xyz in points.values())):
            raise ValueError("Invalid lantern attachment: "+key)
        if key in records:
            records[key].update(points)
    encoded = json.dumps(records,separators=(",",":"),sort_keys=True,allow_nan=False).encode()
    validate(encoded)
    files[NAME] = encoded


def validate(data):
    if len(data) > 1024*1024:
        raise ValueError("Oversized held glow cache")
    records = json.loads(data)
    if not isinstance(records, dict) or not 1 <= len(records) <= 2048:
        raise ValueError("Invalid held glow cache")
    textures = set()
    for name, r in records.items():
        if (not re.fullmatch("[a-z0-9_.-]+:[a-z0-9_./-]+", name) or
                not re.fullmatch("[a-f0-9]{24}", r["texture"]) or
                not 0 < r["radius"] <= 4 or not 0 <= r["alpha"] <= 1 or
                not all(type(r[key]) is bool for key in ("additive","bright","dark","menu")) or
                not all(len(r[side]) == 3 and all(abs(v)<=256 for v in r[side]) for side in ("right","left"))):
            raise ValueError("Invalid held glow entry: "+name)
        textures.add(IMAGES+r["texture"]+".png")
    return textures


def build(root, base, patch, potions=None):
    if __package__:
        from .held_models import asset, profiles, potion_rules, transform, third_transform, POTION_ITEMS, idle_model
        from .j3ds_rules import inspect_items
    else:
        from held_models import asset, profiles, potion_rules, transform, third_transform, POTION_ITEMS, idle_model
        from j3ds_rules import inspect_items
    rules = collect(patch)
    if potions:
        rules.update(collect(potions))
    profiles_right = profiles(patch)
    inventories = {}
    for side in ("right", "left"):
        view = "thirdperson_"+side+"hand"
        inventories[side] = (inspect_items(base,view),potion_rules(potions,view) if potions else None)
    sprites = {}
    additive = set()
    for source in (base,patch,potions):
        if not source:
            continue
        for path in source.namelist():
            if path.endswith("/punchy/model_parts_items/shading.json"):
                additive.update(rule["texture"] for rule in json.loads(source.read(path))["rules"]
                                if rule.get("additive") and "texture" in rule)
    result = {}
    for key,item in inventories["right"][0].java_ids.items():
        if item not in rules:
            continue
        emitter = rules[item]
        target = emitter["texture"]
        if target not in sprites:
            resource = "assets/"+target.replace(":","/",1)+".png"
            archive = next((s for s in (potions,patch,base) if s and resource in s.namelist()), None)
            if archive is None:
                raise ValueError("Missing held glow texture " + target)
            info = archive.getinfo(resource)
            if info.file_size > 4*1024*1024:
                raise ValueError("Oversized held glow texture " + target)
            raw = archive.read(info)
            if not raw.startswith(b"\x89PNG\r\n\x1a\n"):
                raise ValueError("Invalid held glow texture " + target)
            digest = hashlib.sha256(raw).hexdigest()[:24]
            sprites[target] = digest,raw
        dark = any(emitter.get(k,False) for k in DARK)
        rule = dict(texture=sprites[target][0],radius=emitter["size"],alpha=emitter.get("alpha",1),
                    dark=dark,menu=emitter.get("glow_target_menu",False),
                    bright=emitter.get("fullbright",emitter.get("full_bright",not dark)),
                    additive=target in additive or emitter.get("additive",False))
        local = local_point(emitter)
        for side,(standard, bottles) in inventories.items():
            use_bottles = bottles and key in POTION_ITEMS
            pack,info = (potions,bottles) if use_bottles else (base,standard)
            model = json.loads(pack.read(asset(info.models[key],"models","json")))
            # The left arm's profile already lives in the offhand runtime.
            # The right display profile is baked into the exported vertices.
            if side=="right":
                frame = transform(idle_model(model,item),profiles_right.get(item,{}))
            else:
                frame = third_transform(model,side)
            rule[side] = frame(local)
        result[key] = rule
    if not result:
        return 0
    encoded = json.dumps(result,separators=(",",":"),sort_keys=True,allow_nan=False).encode()
    validate(encoded)
    (root/IMAGES).mkdir(parents=True,exist_ok=True)
    (root/NAME).parent.mkdir(parents=True,exist_ok=True)
    for digest,image in sprites.values():
        (root/IMAGES/(digest+".png")).write_bytes(image)
    (root/NAME).write_bytes(encoded)
    return len(result)


if __name__ == "__main__":
    import argparse
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("models",type=Path)
    parser.add_argument("patch",type=Path)
    parser.add_argument("out",type=Path)
    parser.add_argument("--potions",type=Path)
    args = parser.parse_args()
    with ZipFile(args.models) as base, ZipFile(args.patch) as patch, \
            (ZipFile(args.potions) if args.potions else nullcontext()) as potions:
        print(build(args.out,base,patch,potions),"item glow profiles")
