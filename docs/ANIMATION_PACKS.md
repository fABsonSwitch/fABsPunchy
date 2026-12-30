# First-person animation packs

Punchy! uses its built-in first-person motions when no alternate pack is installed. Optional packs can replace individual actions for a tool family or one item. Punchy! Moves manages third-person animation separately.

## Installing an alternate pack

Use Python 3.11 or newer and the matching Punchy! `config/first` cache. Keep the input ZIPs outside the mod folder. Run the importer from the source checkout. The first pack has the highest priority.

```powershell
python tools/import_animation_mix.py "C:/path/to/fABsPunchy/config/first" mix --pack light "light.zip" --pack heavy "heavy.zip"
```

The output must be a new folder. Move the resulting `mix` folder into `fABsPunchy/config/first/` while the game is closed and restart Minecraft. Keep the original files in `config/first`. To return to the built-in motions, remove the optional `mix` folder and restart.

## Choosing motions

Open ModMenuBE, select Punchy! and open **Mix animation packs**. This category appears when a compatible mix is loaded. Choose **Resource order** to use the highest available pack or **Punchy!** to use a built-in motion. Choosing a family pack clears that family's action overrides. You can then pick a different pack for one action. A specific item can override its family. Changing a selection affects subsequent first-person draws. Changing the files themselves requires a restart.

The same choices are saved in `punchy_config.json`. This example keeps the sword attack from the light pack, uses other sword motions from the heavy pack and selects an item-specific iron sword profile when available.

```json
{
  "animationPackSelections": {
    "kind:sword": "pack:heavy",
    "specific:minecraft:iron_sword": "pack:light"
  },
  "animationPackTypeSelections": {
    "kind:sword|attack": "pack:light"
  },
  "mixSpecificForceOverride": {
    "specific:minecraft:iron_sword": true
  }
}
```

## Pack format

Use compatible first-person animation files in `assets/minecraft/punchy/animations/*.animation.json`. The importer recognizes the same paths under `resourcepacks/punchy/`. Existing track names work without a tuning file. For named replacements add `assets/minecraft/punchy/compat/item_tuning.json` with matching `item`, `itemSpecific` or `emptyHand` action entries. An example for an alternate sword opener follows.

```json
{"item":{"SWORD":{"customAnimation":[{"type":"attack","var_1":"first_cut"}]}}}
```

The importer uses the existing first-person skeleton and checks track compatibility with the installed cache. Supported replacements cover existing attack, mining, hand switch, inspect, use, ranged and consumption routes. A pack cannot introduce new gameplay triggers, model assemblies, item classes, custom sounds or a different skeleton through this importer. Keep potion tracks in `potion.animation.json` when replacing a bundled potion animation. The original item and compatibility rules still determine which motions are available.
