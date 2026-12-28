# fABsPunchy!

First-person hand and item animations for Minecraft Bedrock on Windows, built for LeviLamina.

**Development preview** Â· Source only. No playable release is available yet.

Punchy! animates your hands and held items as you walk, sprint, climb, swim, mine, eat and drink. It leaves attack timing, damage and block breaking to the game. Bows, shields, maps and other specialised items keep their own poses.

## Controls

Press **G** to inspect a sword or **J** for the classic inspection. Use **F8 → fABs Punchy!** with ModMenuBE to rebind either key, adjust motion, hide the extra arms or exclude specific items. If another mod uses G, choose a free key under **Sword inspection**.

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

## Development checks

Run `tests/Run.ps1 -GlmInclude <include-directory>` in a Visual Studio x64 developer shell. The include directory must contain `glm/glm.hpp`. The tests cover motion sampling, nested draws and matrix restoration. Visual checks require the Bedrock client.

This is an independent implementation. The original Java mod and its animation assets are not included.
