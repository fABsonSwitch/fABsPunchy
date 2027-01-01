"""Build held mesh caches from local Java resource packs."""
import argparse
import collections
from contextlib import nullcontext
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


def profiles(patch,hand="right"):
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
                if hand in data.get("transforms", {}):
                    table[name] = data["transforms"][hand]
    # Stock 3.2d FLINT and itemSpecific.flint are inherited where the
    # compatible pack has no more specific transform. Units are blocks.
    defaults = {
        "right": {
            "minecraft:flint_and_steel": dict(offX=-.059999995,offY=-.27,offZ=-.01,
                                               rotX=-1,rotY=-1,rotZ=8,pivotY=.049999997),
            "minecraft:flint": dict(scale=.72000027,offY=-.18,pivotX=-.13999999,pivotZ=.01),
        },
        "left": {
            "minecraft:flint_and_steel": dict(scale=.97,offX=.059999995,offY=-.25000003,offZ=.09999999,
                                               rotX=-1,rotY=-167,rotZ=-4,pivotX=.09999999,pivotY=.049999997,pivotZ=-.03),
            "minecraft:flint": dict(scale=.72000027,offY=-.18,pivotX=.13999999,pivotZ=.01),
        },
    }[hand]
    result = {**defaults, **{i:groups[g] for i,g in members.items() if g in groups}, **specific}
    # The fragment inherits the grip of a full disc. Its smaller face ends
    # below the knuckles, edge-on to the camera. Tilt it into the palm and
    # raise it after rotation. Keep explicit per-item replacements intact.
    fragment = "minecraft:disc_fragment_5"
    if fragment in result and fragment not in specific:
        grip = result[fragment]
        result[fragment] = {**grip, "rotZ": 60 if hand == "right" else -60,
                            "pivotY": grip.get("pivotY", 0) + 1.5 / 16,
                            "pivotZ": grip.get("pivotZ", 0) - 1.5 / 16}
    for item in result:
        if palm_item(item):
            # These are already oriented to the palm. The additional sprite
            # rotation swings long models across the camera. Keep this shared
            # with the articulated paper and banner pattern renderer.
            result[item] = {"scale":.68} if item.endswith("_banner_pattern") else {}
    return result


def palm_item(item):
    if not item.startswith("minecraft:"):
        return False
    name = item[10:]
    return name.endswith(("_chain","_sapling","_tulip","_banner_pattern","_candle","_hanging_sign",
                          "_smithing_template","_eyeblossom","_vines")) or name in {
        "armor_stand","painting","item_frame","glow_item_frame","name_tag",
        "candle","vine","hanging_roots","glow_lichen","pale_hanging_moss","mangrove_propagule",
        "poppy","dandelion","blue_orchid","allium","azure_bluet","oxeye_daisy","cornflower",
        "lily_of_the_valley","torchflower","wither_rose","sunflower","rose_bush","peony","lilac",
        "cactus_flower","pitcher_plant","flower_pot","azalea","flowering_azalea","bamboo"}


def rocket_model(model):
    # The tip of this rocket uses intersecting single planes. Keep its skin
    # and rim, closing the tip in steps so it reads from either side.
    elements = model["elements"]
    if (len(elements)!=15 or elements[2]["from"]!=[5,9,5] or elements[2]["to"]!=[10,10,10]
            or any(all(x!=y for x,y in zip(e["from"],e["to"])) for e in elements[3:])):
        return model
    tip = [{**elements[2], "from":[7.5-r,y,7.5-r], "to":[7.5+r,top,7.5+r]}
           for r,y,top in ((2,10,11.5),(1.5,11.5,13),(1,13,14),(.5,14,15))]
    return {**model, "elements":elements[:3]+tip}


def offhand_profiles(base,patch,root,*,archery=None,crossbow=None,elytra=None):
    """Reuse left display geometry in first person, with the left profile."""
    from j3ds_rules import inspect_items
    transforms = profiles(patch,"left")
    rules = inspect_items(base,"thirdperson_lefthand")
    if elytra is not None:
        rules.java_ids["minecraft:elytra"]="minecraft:elytra"
    for name, packs in (("bow",archery),("crossbow",crossbow)):
        if packs is None:
            continue
        from archery import tuning
        key = "minecraft:" + name
        if key in rules.java_ids:
            raise ValueError("Duplicate archery entry: " + key)
        rules.java_ids[key] = key
        transforms[key] = tuning(packs[1], "left", name.upper())
    data = bytearray(b"PHL1"+struct.pack("<I",len(rules.java_ids)))
    for item,source in sorted(rules.java_ids.items()):
        profile = transforms.get(source,{})
        values = [profile.get("scale",1)]
        values.extend(profile.get(k+c,0) for k in ("off","rot","pivot") for c in "XYZ")
        if not 0 < values[0] <= 16 or any(not abs(v)<=4096 for v in values):
            raise ValueError(f"Invalid left-hand profile: {source}")
        data.extend(string(item))
        data.extend(struct.pack("<10f",*values))
    # The offhand shares the world left mesh. Store deviations from that
    # display separately so F5, mobs and articulated items are unaffected.
    poses = []
    for key, variants in rules.variants.items():
        item = rules.java_ids[key]
        if not (alternate_family(item) or palm_item(item)):
            continue
        for ref in variants:
            model = json.loads(base.read(asset(ref,"models","json")))
            correction = offhand_correction(model,item)
            if correction:
                name = key if ref == rules.models[key] else key+"#"+ref.rsplit("/",1)[-1]
                poses.append(string(name)+struct.pack("<12f",*correction))
    if poses:
        data.extend(b"LDC1"+struct.pack("<I",len(poses))+b"".join(poses))
    (root/"config/held_offhand.bin").write_bytes(data)
    return len(rules.java_ids)


def alternate_family(java_id):
    # Only the following audited 26.4 block, lantern and bucket families
    # diverge in this pack. Food (including milk), ingredients and spears
    # retain third-person display. Explicit model-part renderers bypass this.
    if not java_id.startswith("minecraft:") or java_id == "minecraft:milk_bucket":
        return False
    item = java_id[10:]
    return item in {"bell", "bucket", "glow_lichen", "hanging_roots", "lantern",
                    "pale_hanging_moss", "twisting_vines", "vine", "weeping_vines"} or item.endswith(
            ("_banner", "_bucket", "_chain", "_hanging_sign", "_lantern"))


def idle_model(model, java_id, hand="right"):
    """Punchy 3.2d resolveHeldItemDisplayContextBase, before hand mirroring."""
    if palm_item(java_id):
        displays = model.get("display", {})
        if java_id.endswith("_chain"):
            view = dict(rotation=[0,23,0],translation=[0,0,1.5],scale=[.65]*3)
        elif java_id in ("minecraft:glow_item_frame","minecraft:item_frame"):
            view = dict(translation=[-1.6,11.6,2],scale=[.65]*3)
        elif java_id == "minecraft:name_tag":
            view = dict(translation=[0,8,2.5],scale=[.58]*3)
        elif java_id == "minecraft:painting" or java_id.endswith("_hanging_sign"):
            view = dict(translation=[0,4.5,1.8],scale=[.6]*3)
        elif java_id.endswith("_banner_pattern"):
            view = dict(translation=[0,5,2],scale=[.8]*3)
        elif alternate_family(java_id):
            view = dict(translation=[0,4,1.5],scale=[.55]*3)
        else:
            return model
        return {**model, "display":{**displays,"thirdperson_"+hand+"hand":view}}
    if not alternate_family(java_id):
        return model
    if hand not in ("left","right"):
        raise ValueError("Invalid idle display hand")
    displays = model.get("display", {})
    third = displays.get("thirdperson_"+hand+"hand",displays.get("thirdperson_righthand",{}))
    # An absent display slot in a cuboid model resolves to NO_TRANSFORM,
    # not the other hand context. Empty and fluid buckets rely on this.
    first = displays.get("firstperson_"+hand+"hand",displays.get("firstperson_righthand",{}))
    a, b = (rotate((0,1,0), view.get("rotation", ZERO)) for view in (third, first))
    if sum(u*v for u,v in zip(a,b,strict=True)) >= .6:
        return model
    return {**model, "display":{**displays, "thirdperson_"+hand+"hand":first}}


def offhand_correction(model,java_id):
    """From left world pixels to left idle pixels. No second hand reflection."""
    idle = idle_model(model,java_id,"left")
    if idle is model:
        return None
    source, target = (third_transform(m,"left") for m in (model,idle))
    centre = source((8,8,8))
    # The three display axes are orthogonal and may have different lengths.
    inverse = []
    for p in ((9,8,8),(8,9,8),(8,8,9)):
        axis = move(source(p),centre,-1)
        length2 = sum(x*x for x in axis)
        if not length2 > 1.e-12:
            raise ValueError("Non-invertible offhand display: "+java_id)
        inverse.append([x/length2 for x in axis])
    def apply(point):
        d = move(point,centre,-1)
        return target([8+sum(x*y for x,y in zip(d,v,strict=True)) for v in inverse])
    origin = apply(ZERO)
    matrix = [x for v in ((1,0,0),(0,1,0),(0,0,1)) for x in move(apply(v),origin,-1)]+list(origin)
    if not all(abs(v)<4096 for v in matrix):
        raise ValueError("Invalid offhand correction: "+java_id)
    return matrix


def transform(model, profile):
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


def third_transform(model, hand):
    """Java ItemTransform.apply in model pixels, before the arm socket transform."""
    if hand not in ("right", "left"):
        raise ValueError("Invalid third-person hand")
    displays = model.get("display", {})
    view = displays.get("thirdperson_"+hand+"hand", displays.get("thirdperson_righthand", {}))
    def vector(key, default, bound):
        values = view.get(key, default)
        if len(values) != 3 or not all(math.isfinite(n) for n in values):
            raise ValueError("Invalid display "+key)
        return [min(bound, max(-bound, n)) for n in values]
    scale = vector("scale", (1,1,1), 4)
    angles = vector("rotation", ZERO, math.inf)
    translation = vector("translation", ZERO, 80)
    # Java uses left-specific data (or right if absent), then reverses
    # X translation and Y/Z rotation. The mesh and UVs are not reflected.
    if hand == "left":
        translation[0] *= -1
        angles[1] *= -1
        angles[2] *= -1
    def vertex(point):
        centered = [(a-8)*s for a,s in zip(point,scale,strict=True)]
        return move(rotate(centered, angles), translation)
    return vertex


def asset(name, category, suffix):
    domain, _, value = name.partition(":") if ":" in name else ("minecraft",":",name)
    return f"assets/{domain}/{category}/{value}.{suffix}"


def mesh(model, profile, *, third_hand=None):
    return {name: data for (name, _), data in
            mesh_batches(model,profile,third_hand=third_hand).items()}


def mesh_batches(model, profile, *, third_hand=None, potion_tint=False):
    textures = model.get("textures", {})
    out = collections.defaultdict(bytearray)
    place = transform(model,profile) if third_hand is None else third_transform(model,third_hand)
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
            # Both a declared potion colour source and a matching face
            # index are required. Other bottles use index 0 for fixed art.
            tint = potion_tint and face.get("tintindex") == 0
            buf = out[asset(key,"textures","png"),tint]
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


# Just 3D Stuffs 26.3 item.fsh marks fully lit fragments by alpha byte.
# Alpha 254 is a separate, lightmapped treatment and must stay world-lit.
_EMISSIVE = frozenset({130,175,252,154,253,220,206,207,100,180,50,70,30,10,249,1})


def lighting_layers(raw):
    """Split mixed glow and world-lit texels without changing visible RGBA."""
    from j3ds_animation import _size, _chunk, _rgba_rows, _MAGIC
    import zlib
    if raw[24:29] != bytes((8,6,0,0,0)):
        return [(raw,0)]
    rows = list(_rgba_rows(raw,*_size(raw)))
    alpha = {a for row in rows for a in row[3::4] if a}
    groups = ((alpha - _EMISSIVE,0),(alpha & _EMISSIVE,2))
    out = []
    for values,flags in groups:
        if not values:
            continue
        layer = raw
        if values != alpha:
            keep = bytes(v if v in values else 0 for v in range(256))
            image = bytearray()
            for row in rows:
                data = bytearray(row)
                data[3::4] = row[3::4].translate(keep)
                image.append(0)
                image.extend(data)
            layer = _MAGIC + _chunk(b"IHDR",raw[16:29]) + _chunk(b"IDAT",zlib.compress(image)) + _chunk(b"IEND",b"")
        out.append((layer,flags | int(min(values) < 249)))
    return out or [(raw,0)]


POTION_ITEMS = frozenset("minecraft:"+name for name in (
    "potion", "splash_potion", "lingering_potion", "ominous_bottle",
    "experience_bottle", "glass_bottle", "honey_bottle", "dragon_breath"))


def potion_rules(pack, context):
    """Check the supported 1.2 held variants before replacing any items."""
    from j3ds_rules import inspect_items
    rules = inspect_items(pack,context)
    if rules.models.keys() != POTION_ITEMS or rules.unhandled or rules.missing:
        raise ValueError("Expected the complete Just 3D Potions 1.2 pack")
    drinks = {"minecraft:potion":"drink_", "minecraft:honey_bottle":"drink_honey_",
              "minecraft:ominous_bottle":"omin_drink_"}
    for item, refs in rules.variants.items():
        stems = {ref.rsplit("/",1)[-1] for ref in refs if ref != rules.models[item]}
        expected = {drinks[item]+str(i) for i in range(20)} if item in drinks else set()
        if stems != expected:
            raise ValueError("Incompatible drink variants for "+item)
    return rules


def project_icon(chunks, source, target):
    """Orthographic Java GUI projection. Use per-pixel depth at export only."""
    from j3ds_animation import _size, _chunk, _rgba_rows, _MAGIC
    import zlib
    side = 128
    pixels = bytearray(side*side*4)
    depth = [-math.inf]*(side*side)
    for (name, _), data in chunks.items():
        raw = source.read(name)
        w,h = _size(raw)
        rows = list(_rgba_rows(raw,w,h,rgb=raw[25]==2))
        for start in range(0,len(data),80):
            a,b,_,d = struct.iter_unpack("<5f",data[start:start+80])
            ab = [v-u for u,v in zip(a,b)]
            ad = [v-u for u,v in zip(a,d)]
            normal = [ab[i-2]*ad[i-1]-ab[i-1]*ad[i-2] for i in range(3)]
            det = normal[2]
            if det < 1e-8:
                continue
            lit = .72+.28*max(0,sum(x*y for x,y in zip(normal,(-.4,.7,.58)))/math.hypot(*normal))
            for y in range(side):
                dy = 8-(y+.5)*16/side-a[1]
                for x in range(side):
                    dx = (x+.5)*16/side-8-a[0]
                    s = (dx*ad[1]-dy*ad[0])/det
                    t = (ab[0]*dy-ab[1]*dx)/det
                    if not (0<=s<=1 and 0<=t<=1):
                        continue
                    z,u,v = (a[i]+ab[i]*s+ad[i]*t for i in (2,3,4))
                    p = y*side+x
                    if z<=depth[p]:
                        continue
                    col = max(0,min(w-1,int(u*w)))*4
                    color = rows[max(0,min(h-1,int(v*h)))][col:col+4]
                    if color[3]:
                        depth[p] = z
                        pixels[p*4:p*4+3] = bytes(round(c*lit) for c in color[:3])
                        pixels[p*4+3] = color[3]
    if not any(pixels[3::4]):
        raise ValueError("Empty item icon")
    header = struct.pack(">IIBBBBB",side,side,8,6,0,0,0)
    scan = b"".join(b"\0"+pixels[i:i+4*side] for i in range(0,len(pixels),4*side))
    target.write_bytes(_MAGIC+_chunk(b"IHDR",header)+_chunk(b"IDAT",zlib.compress(scan))+_chunk(b"IEND",b""))


def folded_wings(model, gui, *, world_hand=False):
    # This optional pack supplies an item only. Keep the wearable and
    # world-drop renderers on the game's own geometry and skin.
    displays=model["display"]
    if gui:
        view=displays["gui"]
    else:
        # The wrist already turns the item towards the camera. Keep the
        # folded wing's broad surface visible from either hand.
        # The world socket sits on the front face of the fist. Keep the
        # bottom fold inside it without changing the first-person wrist.
        view=dict(rotation=[0,30,0],translation=[0,1.3 if world_hand else 4,1.4],scale=[.60]*3)
    return {**model,"display":dict(thirdperson_righthand=view,thirdperson_lefthand=view)}


def build(base,patch,root,*,third_hand=None,potions=None,archery=None,crossbow=None,elytra=None):
    from j3ds_rules import inspect_items
    from j3ds_animation import bake_texture
    texture_keys = set()
    if third_hand not in (None,"right","left"):
        raise ValueError("Invalid third-person hand")
    context = "thirdperson_"+(third_hand or "right")+"hand"
    rules = inspect_items(base,context)
    replacements = potion_rules(potions,context) if potions is not None else None
    if replacements and not POTION_ITEMS <= rules.models.keys():
        raise ValueError("Base pack is missing potion or bottle entries")
    transforms = profiles(patch) if third_hand is None else {}
    textures = root/"resource_packs/Punchy/textures/punchy/items"
    textures.mkdir(parents=True,exist_ok=True)
    cache = root/"config"/("held.bin" if third_hand is None else f"held_third_{third_hand}.bin")
    cache.parent.mkdir(parents=True,exist_ok=True)
    entries, used, missing = [], {}, {}
    poses = {}
    # A physics renderer needs the pre-bake display transform on the same
    # variants used for drawing. Reconstruct all four columns in model pixels.
    def display(item, model, profile):
        if third_hand == "right":
            return
        place = transform(model,profile) if third_hand is None else third_transform(model,third_hand)
        centre = place((8,8,8))
        axes = [place(v) for v in ((24,8,8),(8,24,8),(8,8,24))]
        cols = [u-v for axis in axes for u,v in zip(axis,centre)] + list(centre)
        if not all(abs(x)<4096 for x in cols):
            raise ValueError("Invalid item display pose: "+item)
        poses[item] = struct.pack("<12f", *cols)
    count = 0
    jobs = {}
    for item in rules.models:
        source, inventory = (potions,replacements) if replacements and item in POTION_ITEMS else (base,rules)
        for ref in inventory.variants[item]:
            key = item if ref == inventory.models[item] else item+"#"+ref.rsplit("/",1)[-1]
            if key in jobs:
                raise ValueError(f"Duplicate variant: {key}")
            tint = inventory.tint_defaults.get(ref) == (0x385dc6,)
            jobs[key] = (ref, inventory.java_ids[item], source, tint)
    if crossbow is not None:
        from archery import crossbow_models, tuning
        if third_hand is None:
            transforms["minecraft:crossbow"] = tuning(crossbow[1], "right", "CROSSBOW")
        for key, ref in crossbow_models(crossbow[0]):
            if key in jobs:
                raise ValueError("Duplicate crossbow entry: " + key)
            jobs[key] = (ref, "minecraft:crossbow", crossbow[0], False)
    if elytra is not None:
        for name in ("minecraft:elytra","minecraft:elytra#gui"):
            if name in jobs:
                raise ValueError("Duplicate folded wing model")
            jobs[name]=("minecraft:item/elytra","minecraft:elytra",elytra,False)
    for item, (ref, java_id, source, tint) in sorted(jobs.items()):
        path = asset(ref,"models","json")
        if path not in source.namelist():
            missing[item] = path
            continue
        model = json.loads(source.read(path))
        if source is elytra:
            model=folded_wings(model,item.endswith("#gui"),world_hand=third_hand is not None)
            if item.endswith("#gui") and third_hand is None:
                project_icon(mesh_batches(model,{},third_hand="right"),source,textures.parent/"folded_wings.png")
        if java_id == "minecraft:firework_rocket":
            model = rocket_model(model)
        profile = transforms.get(java_id,{})
        if third_hand is None:
            model = idle_model(model,java_id)
        if third_hand is None and java_id == "minecraft:fishing_rod":
            model = rod_parts_display(model,patch,ref)
        chunks = mesh_batches(model,profile,third_hand=third_hand,potion_tint=tint)
        if not chunks:
            if source is potions:
                raise ValueError("Empty potion mesh: "+ref)
            missing[item] = "no cuboids: "+ref
            continue
        display(item,model,profile)
        buf = bytearray(string(item))
        batches = []
        for (name, tinted), data in sorted(chunks.items()):
            texture = (source,name)
            if texture not in used:
                raw, schedule = bake_texture(source, name)
                used[texture] = []
                for layer,flags in lighting_layers(raw):
                    key = hashlib.sha256(layer).hexdigest()[:24]
                    if key not in texture_keys:
                        (textures/(key+".png")).write_bytes(layer)
                        texture_keys.add(key)
                    used[texture].append((key,flags,schedule))
            for key,flags,schedule in used[texture]:
                batches.append((key,flags | (4 if tinted else 0),schedule,data))
        if source is potions:
            # Draw liquid, spills and labels before the translucent shell.
            batches.sort(key=lambda batch: batch[1] & 1)
        if len(batches) > 16:
            raise ValueError(f"Too many material layers: {item}")
        buf.extend(struct.pack("<H",len(batches)))
        for key,flags,schedule,data in batches:
            count += len(data)//80
            buf.extend(string(key))
            buf.extend(schedule)
            buf.append(flags)
            buf.extend(struct.pack("<I",len(data)//80))
            buf.extend(data)
        entries.append(buf)
    if archery is not None:
        from archery import compile_bow
        if "minecraft:bow" in jobs:
            raise ValueError("Duplicate bow entry")
        bows, bow_quads = compile_bow(*archery, third_hand, mesh_batches, string, display)
        entries.extend(bows)
        count += bow_quads
    payload = b"PHM3"+struct.pack("<I",len(entries))+b"".join(entries)
    cache.write_bytes(payload)
    if poses:
        if len(poses)!=len(entries):
            raise ValueError("Missing display pose")
        encoded = b"PHF1"+hashlib.sha256(payload).digest()+struct.pack("<I",len(poses))
        encoded += b"".join(string(k)+poses[k] for k in sorted(poses))
        cache.with_suffix(".pose").write_bytes(encoded)
    return dict(defaults=len(rules.models)+int(archery is not None)+int(crossbow is not None),models=len(entries),quads=count,textures=len(texture_keys),
                missing=missing,unhandled=rules.unhandled,profiles=len(transforms))


if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("models",type=Path)
    parser.add_argument("patch",type=Path)
    parser.add_argument("out",type=Path)
    parser.add_argument("--third",action="store_true",help="Also bake right and left third-person held models")
    parser.add_argument("--potions",type=Path,help="Replace the eight bottles with Just 3D Potions 1.2")
    parser.add_argument("--elytra",type=Path,help="Folded wing model for hands and inventory")
    parser.add_argument("--archery",type=Path,nargs=2,metavar=("ARCHERY_ZIP","PUNCHY_JAR"),
                        help="Include Universal 3D Archery Legacy and the matching bow tuning")
    parser.add_argument("--crossbow",type=Path,nargs=2,metavar=("CROSSBOW_ZIP","PUNCHY_JAR"),
                        help="Include Alternate 3D Crossbow and the matching crossbow tuning")
    args=parser.parse_args()
    with ZipFile(args.models) as base, ZipFile(args.patch) as patch, \
            (ZipFile(args.potions) if args.potions else nullcontext()) as potions, \
            (ZipFile(args.archery[0]) if args.archery else nullcontext()) as bows, \
            (ZipFile(args.archery[1]) if args.archery else nullcontext()) as punchy, \
            (ZipFile(args.crossbow[0]) if args.crossbow else nullcontext()) as bolts, \
            (ZipFile(args.crossbow[1]) if args.crossbow else nullcontext()) as crossbow_mod, \
            (ZipFile(args.elytra) if args.elytra else nullcontext()) as elytra:
        archery = (bows,punchy) if args.archery else None
        crossbow = (bolts,crossbow_mod) if args.crossbow else None
        report=build(base,patch,args.out,potions=potions,archery=archery,crossbow=crossbow,elytra=elytra)
        from held_glow import build as build_glow
        report["lights"]=build_glow(args.out,base,patch,potions)
        if args.third:
            report["third"]={hand:build(base,None,args.out,third_hand=hand,potions=potions,archery=archery,crossbow=crossbow,elytra=elytra)
                             for hand in ("right","left")}
            report["offhand"]=offhand_profiles(base,patch,args.out,archery=archery,crossbow=crossbow,elytra=elytra)
        print(json.dumps(report,indent=2))
