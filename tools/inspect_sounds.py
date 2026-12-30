"""Export the supplied 3.2d inspection effects into a private Bedrock overlay."""
from hashlib import sha256
from pathlib import Path
from zipfile import ZipFile
import argparse
import json

SOURCE_SHA256 = "70d7b040a0c1af2a0a99ef9f66a024536ee78f3c12c16152031d098304c2c7e3"
PACK = "resource_packs/Punchy/sounds/"
INSPECTIONS = {"new_inspect_right": 5, "new_inspect_left": 5,
               "new_inspect_pickaxe_right": 13, "new_inspect_pickaxe_left": 13}
EFFECTS = ("diamond", "firstspinv2", "hitrockv2", "lastspinv2", "move1", "move2",
           "move3", "move32", "move4", "spin2", "sword-attack2")


def inspection_files(jar):
    source = Path(jar)
    if sha256(source.read_bytes()).hexdigest() != SOURCE_SHA256:
        raise ValueError("Expected the original Punchy 3.2d Fabric 26.4 JAR")
    files, definitions = {}, {}
    with ZipFile(source) as archive:
        assets = "resourcepacks/punchy/assets/"
        actions = json.loads(archive.read(assets + "minecraft/punchy/animations/player.animation.json"))["animations"]
        sounds = json.loads(archive.read(assets + "punchy/sounds.json"))
        needed = set()
        for key, count in INSPECTIONS.items():
            cues = actions[key]["sound_effects"]
            if len(cues) != count or any(set(v) != {"effect"} for v in cues.values()):
                raise ValueError(f"Unexpected cues for {key}")
            needed.update(v["effect"] for v in cues.values())
        if needed != set(EFFECTS):
            raise ValueError("Unexpected inspection effect list")
        for effect in EFFECTS:
            sound = "animationssounds/" + effect
            # 3.2d routes the move32 event to the move3 clip.
            # Preserve the published binding even though move32.ogg also exists.
            source_sound = "animationssounds/move3" if effect == "move32" else sound
            if sounds[sound]["sounds"] != ["punchy:" + source_sound]:
                raise ValueError(f"Unexpected resource binding for {sound}")
            data = archive.read(assets + "punchy/sounds/" + source_sound + ".ogg")
            if not data.startswith(b"OggS") or b"\x01vorbis" not in data[:64]:
                raise ValueError(f"Expected Ogg Vorbis for {sound}")
            slug = effect.replace("-", "_")
            path = "fabs_punchy/inspect/" + source_sound.rsplit("/", 1)[1].replace("-", "_")
            files[PACK + path + ".ogg"] = data
            definitions["fabs_punchy.inspect." + slug] = {"category": "ui", "sounds": ["sounds/" + path]}
        # Bow audio ships at the JAR root, outside the optional animation
        # resource pack. The two active draws share the same one-shot cue.
        for action in ("use_bow_right", "use_bow_left"):
            if actions[action].get("sound_effects") != {"1.125": {"effect": "load_bow"}}:
                raise ValueError("Unexpected bow draw cues")
        core = json.loads(archive.read("assets/punchy/sounds.json"))
        if core["animationssounds/load_bow"]["sounds"] != ["punchy:animationssounds/load_bow"]:
            raise ValueError("Unexpected bow sound binding")
        bow = archive.read("assets/punchy/sounds/animationssounds/load_bow.ogg")
        if not bow.startswith(b"OggS") or b"\x01vorbis" not in bow[:64]:
            raise ValueError("Expected Ogg Vorbis for load_bow")
        files[PACK + "fabs_punchy/bow/load_bow.ogg"] = bow
        definitions["fabs_punchy.bow.load"] = {"category": "ui", "sounds": ["sounds/fabs_punchy/bow/load_bow"]}
    payload = {"format_version": "1.14.0", "sound_definitions": definitions}
    files[PACK + "sound_definitions.json"] = (json.dumps(payload, indent=2) + "\n").encode()
    return files


def export(jar, destination):
    files = inspection_files(jar)
    # A shared pack may have unrelated sound definitions. Only populate
    # a new overlay or repeat the same export there.
    targets = [(Path(destination) / k, v) for k, v in files.items()]
    for path, data in targets:
        if path.exists() and path.read_bytes() != data:
            raise FileExistsError(f"Choose a fresh overlay folder. Existing file differs at {path}")
    for path, data in targets:
        path.parent.mkdir(exist_ok=True, parents=True)
        path.write_bytes(data)
    return len(files) - 1


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("jar", type=Path)
    parser.add_argument("destination", type=Path)
    args = parser.parse_args()
    print(f"Exported {export(args.jar, args.destination)} inspection effects")
