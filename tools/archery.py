"""Compile optional archery models into local held banks."""
from __future__ import annotations
import json
import struct

# Metadata in the legacy format points at the vanilla atlas. The five
# allowed texture identifiers resolve in the currently loaded Bedrock pack.
TEXTURES = ("blocks/log_oak", "blocks/log_birch_top", "blocks/cactus_side", "blocks/stone", "items/arrow")
SOURCES = {"assets/minecraft/textures/"+name+".png": name for name in TEXTURES}


def tuning(punchy, hand, category="BOW"):
    path = "resourcepacks/punchy/assets/minecraft/punchy/compat/tuning_template.json"
    return json.loads(punchy.read(path))["item"][category]["transforms"][hand]


def crossbow_models(pack):
    """Use the supplied crossbow art only for the six held states."""
    textures = {"item/crossbow", "item/3darrow", "item/firework_rocket"}
    for state in ("", "pulling_0", "pulling_1", "pulling_2", "arrow", "firework"):
        name = "crossbow" + ("_" + state if state else "")
        path = "assets/minecraft/models/item/" + name + ".json"
        if pack.getinfo(path).file_size > 2**20:
            raise ValueError("Unexpected crossbow model size")
        model = json.loads(pack.read(path))
        if not 0 < len(model.get("elements", [])) <= 512:
            raise ValueError("Unexpected crossbow geometry: " + name)
        sources = set(model["textures"].values())
        if not sources <= textures or "item/crossbow" not in sources:
            raise ValueError("Unexpected crossbow textures: " + name)
        for element in model["elements"]:
            if any(not face["texture"].startswith("#") for face in element["faces"].values()):
                raise ValueError("Expected crossbow atlas reference")
        yield "minecraft:crossbow" + ("#" + state if state else ""), "minecraft:item/" + name


def compile_bow(pack, punchy, hand, bake, string, display=None):
    def load(name):
        path = "assets/minecraft/models/item/"+name+".json"
        if pack.getinfo(path).file_size > 2**20:
            raise ValueError("Unexpected bow model size")
        return json.loads(pack.read(path))
    idle = load("bow")
    stages = [("minecraft:bow", idle)]
    for i, threshold in enumerate((0., .65, .90)):
        entry = idle["overrides"][i]
        if (entry["model"] != f"item/bow_pulling_{i}" or entry["predicate"]["pulling"] != 1 or
                entry["predicate"].get("pull", 0) != threshold):
            raise ValueError("Unexpected bow pull order")
        stages.append((f"minecraft:bow#pulling_{i}", load(f"bow_pulling_{i}")))
    result, count = [], 0
    profile = tuning(punchy, "right") if hand is None else {}
    for key, model in stages:
        # The first-person arm holds the idle display transform across the
        # draw. F5 uses each stage's own left or right display transform.
        if hand is None:
            model = dict(model, display=idle["display"])
        if display is not None:
            display(key, model, profile)
        layers = bake(model, profile, third_hand=hand)
        if not 1 <= len(layers) <= len(TEXTURES):
            raise ValueError("Unexpected number of bow layers")
        entry = bytearray(string(key)+struct.pack("<H",len(layers)))
        for (name, tinted), data in sorted(layers.items()):
            if tinted or name not in SOURCES or not data or len(data)%80 or len(data)//80>16384:
                raise ValueError("Unsupported bow surface: "+name)
            entry.extend(string(SOURCES[name]))
            # Static source texture, no tint or emissive pass, outward quads.
            entry.extend(struct.pack("<HBI",0,0,len(data)//80))
            count += len(data)//80
            entry.extend(data)
        result.append(entry)
    return result, count
