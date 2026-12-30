# First-person item models

Include [ItemApi.h](../include/fABsPunchy/ItemApi.h) in a Windows x64 client mod. Version 1 covers the local main hand. The provider owns its mesh, materials and choice of variants. Punchy supplies the grip motion. Inventory icons, offhand items, dropped models and third-person rendering stay with their existing renderers.

Declare `fABsPunchy` as an optional dependency. Resolve the exports from the loaded module while holding a module reference. If the DLL or an export is missing, keep your usual rendering path. Register once when both mods are enabled, and register again after a DLL reload. Never call a cached function after releasing the module.

| Export | Type in the public header |
| --- | --- |
| `Punchy_RegisterGripV1` | `PunchyRegisterGripFn` |
| `Punchy_ItemPoseV1` | `PunchyItemPoseFn` |
| `Punchy_RemoveGripsV1` | `PunchyRemoveGripsFn` |

## Register a grip

```cpp
constexpr char provider[] = "example_models";
constexpr char item[] = "example:tools/hammer";
PunchyGripV1 grip{sizeof(PunchyGripV1), PunchyItemHammer,
                  {0, -2, 0}, {0, 90, 0}, 1};
bool registered = registerGrip(provider, item, &grip) == 1;
```

Use exact lowercase namespaced IDs. Both vanilla replacements and new items are supported. The first provider owns an ID until removal. That provider can register it again to update its settings. Punchy copies the values and retains no callback or pointer into your DLL. Call `removeGrips(provider)` on disable before unloading your renderer. A draw already underway can finish using its snapshot.

Auto keeps the existing hand style and gives unknown IDs the general grip. A grip selects hand posture. It does not grant combat abilities or remap gameplay. Air and reserved interactions such as bows, maps and shields cannot be claimed. Exclusions, hidden arms and other mods taking over the hands take precedence. Epic Fight retains its combat handoff rules.

### Provider switches

Use one stable lowercase provider ID per feature. You can group features with a slash, for example `example_models/tools`. The `punchy/` prefix is reserved. A successful registration adds a switch under **Compatibility**. An off switch pauses new grip requests and keeps the registration. A draw already in progress can finish. Keep the normal item renderer available if the pose query returns zero. Use the exact provider ID again when removing grips.

## Draw a replacement once

Run your item draw hook downstream of Punchy, for example at LeviLamina's Lowest priority on `ItemInHandRenderer::renderItem`. Check the first-person main hand, local actor and item ID and exclude UI passes. Query on the same thread before forwarding the draw.

```cpp
PunchyItemPoseV1 pose{};
pose.size = sizeof(pose);
if (readPose(provider, item, &pose) && pose.actor == localRuntimeId &&
    pose.subclient == localSubclient && pose.tick == playerTick) {
    // Draw your mesh using pose.model as the absolute world matrix.
    // Skip the original item draw only when your mesh actually rendered.
}
```

The matrices use column-major floats with column vectors, in the current first-person world matrix stack's coordinates before view and projection. Use `model` directly, or compose your own transform from `socket` for a variant. Multiplying either by the existing native item matrix a second time will offset the model. Keep the original draw when a query fails. The grip registration alone never hides the original item.

The model transform is `socket * T(offset / 16) * Rz * Ry * Rx * S`. Offsets range from −128 to 128, rotations from −360 to 360 degrees and scale from 0.01 to 16. Centre your mesh at its point of contact. Player adjustments from the hand editor are already included. Never reuse a pose outside the matching draw.

Run `tests/RunBridge.ps1 -GlmInclude <include-directory>` in an x64 developer shell to exercise a separate [C provider](../tests/ModelProvider.c) against the bridge. This verifies the interface independently of the game. Each model pack still needs its own visual checks.
