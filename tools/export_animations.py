"""Compile numeric animation sources into local Bedrock channels and a native cue index.

No archive content is executed. Nothing is installed or included by the release packager.
"""
import argparse
from collections import Counter
from hashlib import sha256
import json
import math
from pathlib import Path
import re
import tempfile
from zipfile import ZipFile

ROOT = Path(__file__).resolve().parents[1]
FIRST = "resourcepacks/punchy/assets/minecraft/punchy/animations/player.animation.json"
TUNING = "resourcepacks/punchy/assets/minecraft/punchy/compat/tuning_template.json"
THIRD = "assets/punchy/animations/player_3_p.animation.json"
POTIONS = "assets/minecraft/punchy/animations/potion.animation.json"
RIGS = {"first": "assets/punchy/geo/player.geo.json", "third": "assets/punchy/geo/player_3_per.geo.json"}
BONES = {"right_arm", "left_arm", "itemgrip_right", "itemgrip_left", "camera"}
EASING = {"easeInOutSine", "easeOutBack"}
MAX_BYTES = 64 << 20


def unique(pairs):
    result = {}
    for key, value in pairs:
        if key in result:
            raise ValueError(f"Duplicate JSON key {key!r}")
        result[key] = value
    return result


def decode(data):
    return json.loads(data.decode("utf-8-sig"), object_pairs_hook=unique)


def encode(value):
    return json.dumps(value, sort_keys=True, ensure_ascii=False, allow_nan=False,
                      separators=(",", ":")).encode("utf-8")


def number(x):
    return type(x) in (int, float) and math.isfinite(x)


def vector(value):
    if not isinstance(value, list) or len(value) != 3 or not all(map(number, value)):
        raise ValueError("Expected three finite numeric components")
    return value


def frames(channel, kind):
    if number(channel) and kind == "scale":
        channel = [channel] * 3
    if isinstance(channel, list):
        return [(0., vector(channel), channel, "linear")]
    if not isinstance(channel, dict) or not channel:
        raise ValueError("Invalid or empty track")
    result = []
    for stamp, value in channel.items():
        t = float(stamp)
        if not math.isfinite(t) or t < 0:
            raise ValueError(f"Invalid key time {stamp}")
        if isinstance(value, dict):
            if value.keys() - {"pre", "post", "lerp_mode", "easing"} or ("easing" in value and "lerp_mode" in value):
                raise ValueError(f"Unsupported key format at {stamp}")
            post = vector(value["post"])
            pre = vector(value.get("pre", post))
            mode = value.get("lerp_mode", value.get("easing", "linear"))
            if mode not in EASING | {"linear", "catmullrom"}:
                raise ValueError(f"Unknown interpolation {mode}")
        else:
            pre = post = vector(value)
            mode = "linear"
        result.append((t, pre, post, mode))
    result.sort(key=lambda key: key[0])
    if any(a[0] >= b[0] for a, b in zip(result, result[1:])):
        raise ValueError("Duplicate numeric key time")
    return result


def ease(mode, t):
    if mode == "easeInOutSine":
        return .5 - .5 * math.cos(math.pi * t)
    u = t - 1
    return 1 + 2.70158 * u**3 + 1.70158 * u**2


def bedrock_channel(channel, keys):
    # The native track retains exact easing. Bedrock's JSON renderer needs
    # explicit in-between samples for these two nonstandard curves.
    if not any(k[3] in EASING for k in keys):
        return channel
    converted = {}
    for i, (t, pre, post, mode) in enumerate(keys):
        if i and mode in EASING:
            start, _, previous, prev_mode = keys[i - 1]
            if prev_mode == "catmullrom" or (i + 1 < len(keys) and keys[i + 1][3] == "catmullrom"):
                raise ValueError("Mixed easing and spline need a separate bake")
            steps = max(16, math.ceil((t - start) * 240))
            if steps > 8192:
                raise ValueError("Easing interval too long")
            for j in range(1, steps):
                u = j / steps
                converted[str(start + u * (t - start))] = [
                    x + ease(mode, u) * (y - x) for x, y in zip(previous, pre)]
        converted[str(t)] = ({"pre": pre, "post": post, "lerp_mode": "catmullrom"}
                             if mode == "catmullrom" else post if pre == post else {"pre": pre, "post": post})
    return converted


def compile_group(sources, group, rig=None):
    animations, index, counters = {}, {}, Counter()
    for source, clips in sources:
        for name, clip in clips.items():
            slug = re.sub("[^a-z0-9_]+", "_", name.lower()).strip("_")
            identifier = f"animation.fabs_punchy.{group}.{slug}"
            if not slug or identifier in index:
                raise ValueError(f"Ambiguous animation identifier {name}")
            extra = clip.keys() - {"bones", "animation_length", "loop", "blend_weight",
                                   "timeline", "sound_effects", "oar"}
            if extra:
                raise ValueError(f"Unrecognised fields in {name}: {extra}")
            length = clip.get("animation_length", 0.)
            if not number(length) or length < 0:
                raise ValueError(f"Invalid length in {name}")
            output = {k: clip[k] for k in ("animation_length", "loop", "blend_weight") if k in clip}
            if "blend_weight" in output and not re.fullmatch(
                    r"math\.clamp\(query\.anim_time / [24], 0, 1\)", str(output["blend_weight"])):
                raise ValueError(f"Unexpected weight in {name}")
            meta = {k: clip[k] for k in ("timeline", "sound_effects", "oar") if k in clip}
            meta.update(name=name, source=source, raw_sha256=sha256(encode(clip)).hexdigest())
            start = [s.strip() for t, commands in clip.get("timeline", {}).items() if float(t) == 0
                     for text in ([commands] if isinstance(commands, str) else commands)
                     for s in text.split(";")]
            meta["v2"] = "use_keyframes_v2" in start
            meta["initial_speed"] = next((float(s[11:]) for s in start if s.startswith("anim_speed_")), 1.)
            if not number(meta["initial_speed"]) or meta["initial_speed"] <= 0:
                raise ValueError(f"Invalid speed in {name}")
            counters["v2"] += meta["v2"]
            counters["entries"] += 1
            bones = {}
            maximum = 0.
            for bone, tracks in clip.get("bones", {}).items():
                if group == "first" and bone not in BONES:
                    raise ValueError(f"Unknown first-person bone {bone}")
                bones[bone] = {}
                for kind, channel in tracks.items():
                    if kind not in {"rotation", "position", "scale"}:
                        raise ValueError(f"Unknown channel {kind}")
                    keys = frames(channel, kind)
                    maximum = max(maximum, keys[-1][0])
                    counters["channels"] += 1
                    counters["keys"] += len(keys)
                    baked = bedrock_channel(channel, keys)
                    if baked is not channel:
                        meta.setdefault("eased", {}).setdefault(bone, {})[kind] = channel
                        counters["eased_tracks"] += 1
                    bones[bone][kind] = baked
            if maximum > length and "animation_length" in clip:
                counters["keys_beyond_duration"] += 1
                meta["last_key"] = maximum
            if bones:
                output["bones"] = bones
                animations[identifier] = output
                counters["bone_clips"] += 1
            else:
                meta["events_only"] = output
                counters["events_only"] += 1
            index[identifier] = meta
    bundle = {"schema": 1, "group": group, "clips": index, "counts": dict(counters)}
    if rig:
        bundle["skeleton"] = [{k: b[k] for k in ("name", "parent", "pivot", "rotation") if k in b}
                              for b in rig["minecraft:geometry"][0]["bones"]]
    return {"format_version": "1.8.0", "animations": animations}, bundle


def verify(folder):
    index = decode((folder / "index.json").read_bytes())
    if "tuning_sha256" in index and sha256(encode(index["tuning"])).hexdigest() != index["tuning_sha256"]:
        raise ValueError("Item tuning mismatch")
    animation_data = (folder / "animations" / "player.animation.json").read_bytes()
    if sha256(animation_data).hexdigest() != index["animation_sha256"]:
        raise ValueError("Animation/index mismatch")
    clips = decode(animation_data)["animations"]
    if set(clips) != {i for i, m in index["clips"].items() if "events_only" not in m}:
        raise ValueError("Unmatched animation IDs")
    for identifier, meta in index["clips"].items():
        body = dict(meta["events_only"] if "events_only" in meta else clips[identifier])
        for bone, tracks in meta.get("eased", {}).items():
            body["bones"][bone].update(tracks)
        for field in ("timeline", "sound_effects", "oar"):
            if field in meta:
                body[field] = meta[field]
        if sha256(encode(body)).hexdigest() != meta["raw_sha256"]:
            raise ValueError(f"Lost data in {identifier}")
    return index["counts"]


def read_overlay(archive):
    """Read only the first-person potion clips. Models and settings in the pack are ignored."""
    with ZipFile(archive) as z:
        if z.namelist().count(POTIONS) != 1:
            raise ValueError("Expected one first-person potion animation file")
        if z.getinfo(POTIONS).file_size > MAX_BYTES:
            raise ValueError("Animation data exceeds budget")
        data = z.read(POTIONS)
    clips = decode(data)["animations"]
    if not isinstance(clips, dict) or not clips:
        raise ValueError("No potion clips")
    return clips, sha256(data).hexdigest()


def read_groups(archive, potions=None):
    with ZipFile(archive) as z:
        names = z.namelist()
        if len(names) != len(set(names)):
            raise ValueError("Duplicate archive entries")
        if FIRST in names:
            groups = {"first": [FIRST], "third": [THIRD]}
        else:
            moves = sorted(x for x in names if x.startswith("assets/punchy_moves/animations/")
                           and x.endswith(".animation.json"))
            if not moves:
                raise ValueError("No supported animation source")
            groups = {"moves": moves}
        if potions and "first" not in groups:
            raise ValueError("Potion clips need the base first-person source")
        size = 0

        def read(path):
            nonlocal size
            size += z.getinfo(path).file_size
            if size > MAX_BYTES:
                raise ValueError("Animation data exceeds budget")
            return decode(z.read(path))

        for group, files in groups.items():
            sources = [(x, read(x)["animations"]) for x in files]
            rig = read(RIGS[group]) if group in RIGS else None
            overlay = None
            if group == "first" and potions:
                extra, digest = read_overlay(potions)
                # A clip with the same name replaces the base clip.
                replaced = sorted(name for _, clips in sources for name in clips if name in extra)
                sources = [(x, {n: c for n, c in clips.items() if n not in extra}) for x, clips in sources]
                sources.append((POTIONS, extra))
                overlay = {"source": POTIONS, "sha256": digest, "clips": sorted(extra), "replaced": replaced}
            data, index = compile_group(sources, group, rig)
            if overlay:
                index["overlay"] = overlay
            if group == "first" and TUNING in names:
                index["tuning"] = read(TUNING)
                index["tuning_sha256"] = sha256(encode(index["tuning"])).hexdigest()
            yield group, (data, index)


def export(archive, destination, potions=None):
    if destination.exists():
        raise FileExistsError(f"Choose a new output directory: {destination}")
    destination.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=destination.parent) as staging:
        root = Path(staging) / "cache"
        for group, (data, index) in read_groups(archive, potions):
            folder = root / group
            (folder / "animations").mkdir(parents=True)
            payload = encode(data)
            index["animation_sha256"] = sha256(payload).hexdigest()
            (folder / "animations" / "player.animation.json").write_bytes(payload)
            (folder / "index.json").write_bytes(encode(index))
            print(group, verify(folder))
        root.rename(destination)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path)
    parser.add_argument("name", help="New folder under build/animation-cache")
    parser.add_argument("--potions", type=Path, metavar="ZIP",
                        help="Optional local Just 3D Potions pack. Adds only its first-person clips")
    args = parser.parse_args()
    if not re.fullmatch("[A-Za-z0-9_-]+", args.name):
        parser.error("Expected a simple folder name")
    export(args.source, ROOT / "build" / "animation-cache" / args.name, args.potions)
