"""Read Just 3D Stuffs item rules directly from a ZIP, without extracting it.

Punchy's renderer displays ordinary held models in third-person right-hand
context, even in the first-person view. Use FIRST_PERSON for vanilla Java.
Inventory alternatives are model references, not a live state evaluator.
"""
from dataclasses import dataclass, field
import json
import math
import re
import zipfile

THIRD_PERSON = "thirdperson_righthand"
FIRST_PERSON = "firstperson_righthand"
_ID = re.compile(r"[a-z0-9_.-]+:[a-z0-9_./-]+")
_ITEM = re.compile(r"assets/([^/]+)/items/(.+)\.json")
_COLORS = frozenset("white orange magenta light_blue yellow lime pink gray light_gray cyan "
                    "purple blue brown green red black".split())
# Bedrock 26.60 vanilla catalog. nether_brick is a block in Bedrock.
_ALIASES = {
    "cobweb": "web", "dead_bush": "deadbush", "glow_item_frame": "glow_frame",
    "item_frame": "frame", "lily_pad": "waterlily", "map": "empty_map",
    "nether_brick": "netherbrick", "oak_door": "wooden_door",
    "powered_rail": "golden_rail", "zombified_piglin_spawn_egg": "zombie_pigman_spawn_egg",
}
# No matching held item in the target vanilla catalog. fishing_rod_cast
# is a state of fishing_rod and is already covered by the rod definition.
_NO_ITEM = {"cave_vines", "copper_horn", "fishing_rod_cast", "frostbite_spawn_egg",
            "furnace_minecart", "knowledge_book", "music_disc_flurry"}


@dataclass
class Inventory:
    models: dict[str, str] = field(default_factory=dict)
    java_ids: dict[str, str] = field(default_factory=dict)
    variants: dict[str, tuple[str, ...]] = field(default_factory=dict)
    dynamic: dict[str, tuple[str, ...]] = field(default_factory=dict)
    tint_defaults: dict[str, tuple[int, ...]] = field(default_factory=dict)
    unhandled: list[str] = field(default_factory=list)
    missing: list[str] = field(default_factory=list)
    skipped: list[str] = field(default_factory=list)


def _id(value: str) -> str:
    if not isinstance(value, str):
        raise ValueError("expected a resource identifier")
    value = value if ":" in value else "minecraft:" + value
    if not _ID.fullmatch(value) or any(part in ("", ".", "..") for part in value.split(":")[1].split("/")):
        raise ValueError(f"invalid identifier {value!r}")
    return value


def bedrock_id(java_id: str) -> str | None:
    """Return a namespaced Bedrock key, or None for a known unsupported item."""
    key = _id(java_id)
    namespace, name = key.split(":")
    if namespace != "minecraft":
        return key
    if name in _NO_ITEM:
        return None
    for suffix in ("bed", "banner"):
        if name.endswith("_" + suffix) and name[:-len(suffix)-1] in _COLORS:
            return "minecraft:" + suffix
    return "minecraft:" + _ALIASES.get(name, name)


def _matches(when, value):
    return value in when if isinstance(when, list) else value == when


class _Rule:
    """Visit only the requested display context, inventorying other state branches."""

    def __init__(self, context):
        self.context = context
        self.variants = {}
        self.dynamic = {}
        self.errors = {}
        self.tints = {}

    def walk(self, node):
        if not isinstance(node, dict):
            raise ValueError("missing item model")
        kind = _id(node["type"]).removeprefix("minecraft:")
        if kind == "model":
            name = _id(node["model"])
            if name == "minecraft:item/air":
                return None
            if "tints" in node:
                self.tints[name] = tuple(t["default"] & 0xffffff for t in node["tints"])
            self.variants[name] = None
            return name
        if kind == "empty":
            return None
        if kind == "composite":
            layers = [value for branch in node["models"] if (value := self.walk(branch))]
            if len(layers) > 1:
                self.errors["multiple visible default layers"] = None
                return None
            return layers[0] if layers else None

        prop = _id(node["property"]).removeprefix("minecraft:")
        if kind == "select" and prop == "display_context":
            for case in node["cases"]:
                if _matches(case["when"], self.context):
                    return self.walk(case["model"])
            return self.walk(node.get("fallback"))

        self.dynamic[prop] = None
        if kind == "condition":
            # Resting stack, no cast, optional components or enchanted overlay.
            known = (prop in ("using_item", "fishing_rod/cast") or
                     prop == "has_component" and _id(node["component"]) == "minecraft:lodestone_tracker" or
                     prop == "component" and _id(node["predicate"]) == "minecraft:enchantments")
            if not known:
                raise ValueError(f"unknown condition {prop}")
            default = node["on_false"]
            others = [node["on_true"]]
        elif kind == "select" and prop in ("component", "context_dimension"):
            value = "minecraft:overworld" if prop == "context_dimension" else None
            if prop == "component":
                self.dynamic[_id(node["component"])] = None
            default = node.get("fallback")
            others = [case["model"] for case in node["cases"]]
            if value is not None:
                for case in node["cases"]:
                    if _matches(case["when"], value):
                        default = case["model"]
                        break
                if "fallback" in node:
                    others.append(node["fallback"])
        elif kind == "range_dispatch" and prop in ("compass", "use_duration"):
            # No live needle direction or use animation. Evaluate zero and
            # keep all frames, even when entries arrive in descending order.
            default = node.get("fallback")
            others = [case["model"] for case in node["entries"]]
            if default is not None:
                others.append(default)
            best = -math.inf
            for case in node["entries"]:
                threshold = float(case["threshold"])
                if best <= threshold <= 0:
                    default = case["model"]
                    best = threshold
        else:
            raise ValueError(f"unknown rule {kind}/{prop}")
        result = self.walk(default)
        for branch in others:
            if branch is not default:
                try:
                    self.walk(branch)
                except (KeyError, TypeError, ValueError) as exc:
                    self.errors[f"alternate branch: {exc}"] = None
        return result


def inspect_items(z: zipfile.ZipFile, context: str = THIRD_PERSON) -> Inventory:
    """Resolve stock held items and report variants, omissions and unresolved rules."""
    result = Inventory()
    entries = set(z.namelist())
    for path in sorted(entries):
        match = _ITEM.fullmatch(path)
        if not match or path.endswith(".folderpack.json"):
            continue
        source = ":".join(match.groups())
        try:
            key = bedrock_id(source)
            if key is None:
                result.skipped.append(source)
                continue
            if z.getinfo(path).file_size > (2 << 20):
                raise ValueError("oversized item definition")
            rule = _Rule(context)
            model = rule.walk(json.loads(z.read(path))["model"])
            if not model:
                raise ValueError("no single visible default")
        except (KeyError, TypeError, ValueError, RecursionError, zipfile.BadZipFile) as exc:
            result.unhandled.append(f"{source}: {exc}")
            continue

        # Bed and banner colors are auxiliary values in Bedrock. The default
        # auxiliary value is white for beds and black for banners.
        if key not in result.models or source in ("minecraft:white_bed", "minecraft:black_banner"):
            result.models[key] = model
            result.java_ids[key] = source
        variants = dict.fromkeys((result.models[key], *result.variants.get(key, ()), *rule.variants))
        result.variants[key] = tuple(variants)
        if key in ("minecraft:bed", "minecraft:banner"):
            rule.dynamic["aux_color"] = None
        if rule.dynamic:
            result.dynamic[key] = tuple(rule.dynamic)
        result.tint_defaults.update(rule.tints)
        result.unhandled.extend(f"{source}: {message}" for message in rule.errors)

    refs = {ref for variants in result.variants.values() for ref in variants}
    for ref in sorted(refs):
        ns, name = ref.split(":")
        if f"assets/{ns}/models/{name}.json" not in entries:
            result.missing.append(ref)
    return result


def resolve_items(z: zipfile.ZipFile, context: str = THIRD_PERSON) -> dict[str, str]:
    """Map Bedrock IDs to namespaced Java models without file extensions."""
    return inspect_items(z, context).models
