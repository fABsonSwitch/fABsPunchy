# fABsPunchy!

First-person hand and item animations for Minecraft Bedrock on Windows, built for LeviLamina.

**Development preview** · Source only. No playable release is available yet.

The first build adds motion to bare-hand swings, swords, axes, pickaxes, shovels and held blocks. It uses the local player's swing and equip progress. Attack timing, damage and block breaking stay with the game.

The client leaves active item use and specialised poses such as bows, maps and shields to Bedrock. In-game testing is in progress.

## Epic Fight

Punchy! yields both hands to Epic Fight in combat and resumes in build mode when the Epic Fight client provides its combat mode through `EpicFight_InCombatV1`. The published Epic Fight 1.0.1 client lacks this signal. With that version installed, Punchy! pauses in both modes to prevent overlapping animations.

## Building the client

Use a Windows x64 development environment with Visual Studio C++ tools, clang-cl and xmake. The project targets LeviLamina 26.60.14.

```powershell
xmake f -p windows -a x64 -m release --target_type=client
xmake -j 2
```

The build produces `bin/fABsPunchy/`. The native entry point is `fABsPunchy.dll`. There is no dedicated-server component.

## Development checks

Run `tests/Run.ps1 -GlmInclude <include-directory>` in a Visual Studio x64 developer shell. The include directory must contain `glm/glm.hpp`. The tests cover motion sampling, nested draws and matrix restoration. Visual checks require the Bedrock client.

This is an independent implementation. The original Java mod and its animation assets are not included.
