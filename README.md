<p align="center"><img src="icon.png" width="192" height="192" alt="fABs’ Punchy!"></p>

# fABs’ Punchy!

Watch your hands and tools move as you walk, sprint, climb, swim, mine, eat or draw a bow. Punchy! changes the first-person animation while Minecraft controls attack timing, damage and block breaking.

## Install the preview

Use the **Windows x64 client** with **Minecraft Bedrock 1.26.60.5** and **LeviLamina 26.60.14**. Punchy! runs on its own. ModMenuBE is optional.

1. Close Minecraft. Download the `fABsPunchy-…-client.zip` asset from [Releases](https://github.com/fABsonSwitch/fABsPunchy/releases).
2. Extract the ZIP into your instance’s `mods/` directory. Check that `mods/fABsPunchy/fABsPunchy.dll` sits beside `manifest.json`. Keep the resource pack inside the mod folder. It loads automatically.
3. Enter a world in first person, hold a sword and press **I**. No Java files or server mod are needed.

Before a manual update, back up `config/punchy_config.json`, `config/hand_profiles.json` and custom packs from the mod folder. Replace the old folder, then restore the two settings files. The launcher preserves these two files. Keep a separate backup of custom packs for either installation method.

Further multiplayer testing required.

## Controls

| Key | Action |
| --- | --- |
| **I** | Inspect a supported item, such as a sword or pickaxe |
| **J** | Play the classic sword inspection |
| **P** | Open the Hand Editor in first person |
| **F8** | Open ModMenuBE, if installed |

To change one grip, equip the item and press **P**. Pick **Main** or **Off**, select **Item** and keep the second row on **Item**. Drag a slider to preview the change. Right-click the slider to reset it. **Done** saves and closes the editor. **Save** keeps the editor open. **Discard** drops unsaved changes.

Use **Shortcuts** in ModMenuBE to remap these controls. Under **General**, turn **3D Items** off for ordinary item models while keeping your saved grips. Better Lanterns works in either mode. The [settings guide](docs/Settings.md) covers movement, arm effects, item exclusions and shortcuts. You can also [mix first-person animation packs](docs/ANIMATION_PACKS.md).

## Playing with other mods

[Punchy! Moves](https://github.com/fABsonSwitch/fABsPunchyMoves) adds third-person motion, emotes and a shoulder camera separately.

With a compatible Epic Fight client in a locally hosted world, Punchy! handles supported items at rest. Epic Fight takes over for combat actions. Choose **Keep current view** to stay in first person or **Third person in combat** to switch automatically. Pressing **F5** overrides the automatic return. With Epic Fight 1.0.1, Punchy! pauses to avoid overlapping animations.

Epic Fight 1.0.2 keeps control of the camera when Punchy! Moves is installed. The camera handoff tested with a private Epic Fight 1.0.3 build is unavailable in 1.0.2.

## Included content

The client ZIP includes adapted content from the following creators.

| Creator | Original work |
| --- | --- |
| Dev Punchy Man | Punchy! 3.2d, including animations and sounds |
| WinterS | Just 3D Stuffs 2.0 |
| Mattelo01 | Punched J3DS 2.3 |
| Nagi | Just 3D Potions 1.2 |
| Nico4play | Better Lanterns 1.4.1 |
| keyschain | Universal 3D Archery LEGACY 1.0 and Alternate 3D Crossbow 1.0.1 |

Original works remain the property of their creators. The original Java archives and converted asset libraries are outside this source repository. The Playback SDK notice ships in `Playback-MIT.txt`.

## Building the client

Use a Windows x64 development environment with Visual Studio C++ tools, clang-cl, xmake and Python 3.11 or newer. The project targets LeviLamina 26.60.14.

```powershell
xmake f -p windows -a x64 -m release --target_type=client
xmake -j 2
```

Run `python tools/package.py` for a minimal development build under `build/dist`. The downloadable client adds converted animations, item models, effects and sounds. Use only files you have permission to convert and distribute.

## Local animation comparison

The client can load an optional first-person track library at startup. To test your own compatible animation data, run `python tools/export_animations.py <source-archive> local` and copy the resulting `build/animation-cache/local/first` folder to `mods/fABsPunchy/config/first` before launching. Keep the index and animations together. Use a new output name for each export.

Imported tracks cover actions such as equipping a tool, drinking, drawing a bow and inspecting a sword. The available poses depend on the library, held items and which hands are free. The client keeps built-in motion or the game's original poses when an action lacks compatible data.

## Custom 3D items

The optional [item model API](docs/ItemModels.md) lets another client mod supply and draw a model on Punchy's animated first-person main hand. Items without a compatible model keep their usual appearance.

## Development checks

Run `tests/Run.ps1 -GlmInclude <include-directory>` in a Visual Studio x64 developer shell. The include directory must contain `glm/glm.hpp`. The tests cover motion sampling, nested draws and matrix restoration. Visual checks require the Bedrock client.

To assemble the full client from authorised inputs, supply `--local-clips`, `--local-models`, `--local-lanterns` and `--local-effects` with the corresponding exports and `--local-inspection-sounds` with the original Punchy! 3.2d JAR. The ZIP and SHA-256 file go to `build/local-models`.

Run `python tools/check_install.py <version> --archive <zip> --previous <previous-zip>` to simulate manual installation, launcher placement and an upgrade. Omit `--previous` to check against a simulated older installation.
