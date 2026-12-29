<p align="center"><img src="icon.png" width="192" height="192" alt="fABs’ Punchy!"></p>

# fABs’ Punchy!

First-person hand and item animations for Minecraft Bedrock on Windows, built for LeviLamina.

**Development preview** · Source only. No playable release is available yet.

Punchy! animates your hands and held items as you walk, sprint, climb, swim, mine, eat and drink. It leaves attack timing, damage and block breaking to the game. Bows, shields, maps and other specialised items keep their own poses.

## Controls

Press **P** on its own during first-person play to open the Hand Editor. Choose **Main** or **Off**, then **Item** or **Arm**. Leave the second row on **Item** to change only the current item. Drag a slider to preview the placement. Right-click to reset that slider. Choose **Save** to keep your changes, then **Done** to close.

Press **I** to inspect a supported item or **J** for the classic sword inspection. The reworked sword inspection starts unbound. Some inspections need compatible local animations.

With ModMenuBE installed, open **F8 → fABs Punchy! → Shortcuts** to change the keys. **General** controls 3D items, arm visibility, physics, speed and item exclusions. **Movement** includes rowing and sprint controls. **Arm effects** covers shivering, frost, mud and heat.

See the [settings and Hand Editor guide](docs/Settings.md) for defaults, exclusion examples, profile files and shortcut conflicts. Punchy! Moves has its own settings for third-person player motion, the shoulder camera and emotes. ParCool traversal controls belong to ParCool.

## Playing with Epic Fight

The two clients are separate. In a locally hosted world with a compatible Epic Fight build, Punchy! handles supported items at rest. Epic Fight takes over for attacks, weapon trails, guards and special stances. With Epic Fight 1.0.1 installed, Punchy! pauses to prevent overlapping animations.

Under **Combat camera**, choose **Keep current view** to stay in first person when attacking from first person, or **Third person in combat** to switch to a rear view automatically. The second option restores the previous view when you leave combat. Pressing F5 overrides that automatic return.

## Building the client

Use a Windows x64 development environment with Visual Studio C++ tools, clang-cl, xmake and Python 3.11 or newer. The project targets LeviLamina 26.60.14.

```powershell
xmake f -p windows -a x64 -m release --target_type=client
xmake -j 2
```

Run `python tools/package.py` to package the compiled client and bundled resource pack. The ZIP in `build/dist` contains one `fABsPunchy/` folder with `manifest.json` and `fABsPunchy.dll`. For a local test, extract that folder into the instance's `mods/` directory. Back up [both settings files](docs/Settings.md) before replacing the folder. There is no dedicated-server component.

## Local animation comparison

The client can load an optional first-person track library at startup. To test your own compatible animation data, run `python tools/export_animations.py <source-archive> local` and copy the resulting `build/animation-cache/local/first` folder to `mods/fABsPunchy/config/first` before launching. Keep the index and animations together. Use a new output name for each export.

Imported tracks cover actions such as equipping a tool, drinking, drawing a bow and inspecting a sword. The available poses depend on the library, held items and which hands are free. The client keeps built-in motion or the game's original poses when an action lacks compatible data.

## Custom 3D items

Under **General**, set **3D Items** to **1** for compatible models (default) or **0** for normal items. Switching preserves hand motion and saved placements. Supported local model exports can provide first-person and third-person items. A separate Better Lanterns export works in either mode.

The optional [item model API](docs/ItemModels.md) lets another client mod supply and draw a model on Punchy's animated first-person main hand. Items without a compatible model keep their usual appearance.

## Development checks

Run `tests/Run.ps1 -GlmInclude <include-directory>` in a Visual Studio x64 developer shell. The include directory must contain `glm/glm.hpp`. The tests cover motion sampling, nested draws and matrix restoration. Visual checks require the Bedrock client.

For a private test with exported animations, run `python tools/package.py --local-clips build/animation-cache/local/first`. The ZIP goes to `build/local`. The optional `--local-models`, `--local-lanterns` and `--local-effects` arguments each take their respective export directory. A package with `--local-models` goes to `build/local-models`.

For a complete package with all four exports, run `python tools/check_install.py <version> --archive <zip>`. Add `--previous <previous-zip>` to compare an upgrade. This simulates manual and launcher installation without changing the game.

This is an independent implementation. The original Java mod and its animation assets are not included.
