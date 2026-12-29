<p align="center"><img src="icon.png" width="192" height="192" alt="fABs’ Punchy!"></p>

# fABs’ Punchy!

First-person hand and item animations for Minecraft Bedrock on Windows, built for LeviLamina.

**Development preview** · Source only. No playable release is available yet.

Punchy! animates your hands and held items as you walk, sprint, climb, swim, mine, eat and drink. It leaves attack timing, damage and block breaking to the game. Bows, shields, maps and other specialised items keep their own poses.

## Controls

Press **P** in first person to open the Hand Editor. Choose a hand, then select **Item** to move the held object or **Arm** to adjust the arm. The second row controls which items share the adjustment. Leave it on **Item** to change only the current item. Right-click a slider to reset it. Choose **Save** to keep the preview or **Discard** to undo unsaved edits.

Press **I** to inspect a sword or **J** for the classic inspection. A third, longer inspection starts unbound so Epic Fight can keep **G**.

Open **F8 → fABs Punchy! → Shortcuts** in ModMenuBE to change or unbind any of these four shortcuts. The mod settings also let you adjust motion, hide extra arms and exclude specific items.

In **Excluded items**, separate entries with commas. Use `minecraft:*_shovel` for all vanilla shovels or `example:` for every item from that namespace. A match leaves that hand alone. Prefix an entry with `!` to leave both hands alone when it matches, as in `!example:staff`. Put specific exceptions first because the first match wins.

## Playing with Epic Fight

Install the two clients separately. Epic Fight 1.0.2 adds the handoff for locally hosted worlds. Punchy! handles supported items at rest. Epic Fight takes over for attacks, weapon trails, guards and special stances. With Epic Fight 1.0.1 installed, Punchy! pauses to prevent overlapping animations.

Under **Combat camera**, choose **Keep current view** to stay in first person when attacking from first person, or **Third person in combat** to switch to a rear view automatically. The second option restores the previous view when you leave combat. Pressing F5 overrides that automatic return.

## Building the client

Use a Windows x64 development environment with Visual Studio C++ tools, clang-cl and xmake. The project targets LeviLamina 26.60.14.

```powershell
xmake f -p windows -a x64 -m release --target_type=client
xmake -j 2
```

Run `python tools/package.py` to package the compiled client and bundled resource pack. The build produces `bin/fABsPunchy/`. The native entry point is `fABsPunchy.dll`. There is no dedicated-server component.

## Local animation comparison

The client can load an optional first-person track library at startup. To test your own compatible animation data, run `python tools/export_animations.py <source-archive> local` and copy the resulting `build/animation-cache/local/first` folder to `mods/fABsPunchy/config/first` before launching. Keep the index and animations together. Use a new output name for each export.

With a free offhand, the client can use imported tracks for sword, pickaxe, goat horn and golden dandelion inspections, bare-hand punches and mining with supported tools. Other actions still use built-in motion or the game's original poses. The library keeps timing and sound cues for comparison. Importing a cue does not trigger it in game.

## Custom 3D items

The optional [item model API](docs/ItemModels.md) lets a separate client mod place its models on Punchy's animated main hand. The model mod supplies the geometry and draws it. No extra mod is required to use Punchy on its own.

In **F8 → Punchy! → General**, set **3D Items** to **0** for normal items or **1** for compatible models (default). Switching keeps your hand animations and saved placements. Without a model provider, both positions use the usual item.

## Development checks

Run `tests/Run.ps1 -GlmInclude <include-directory>` in a Visual Studio x64 developer shell. The include directory must contain `glm/glm.hpp`. The tests cover motion sampling, nested draws and matrix restoration. Visual checks require the Bedrock client.

For a self-contained local test, run `python tools/package.py --local-clips build/animation-cache/local/first`. The ZIP in `build/local` includes the export and leaves your settings alone. The standard package in `build/dist` stays separate.

This is an independent implementation. The original Java mod and its animation assets are not included.
