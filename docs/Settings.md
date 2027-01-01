# Punchy! settings and Hand Editor

Open **F8 → fABs Punchy!** in ModMenuBE. Without ModMenuBE, close the game and edit the generated JSON files under `mods/fABsPunchy/config/`.

| File | What to keep when updating |
| --- | --- |
| `punchy_config.json` | Motion, effects, item exclusions, camera preference and shortcuts |
| `hand_profiles.json` | Saved adjustments for each hand, item, group and tag |

Back up both files before editing. Leave `inspectionBindingsVersion` in place. **General → Restore defaults** resets the options and shortcuts in the first file. Saved hand placements remain available.

## Shortcuts

Use a single key during gameplay. Release Ctrl, Shift, Alt and the Windows key before pressing it. A quick **Ctrl+P** leaves the Hand Editor closed, so that combination is available for a separate ParCool binding.

| Action | Default | JSON field | Value |
| --- | --- | --- | --- |
| Inspect weapon | I | `inspectKey` | `73` |
| Sword inspection (classic) | J | `inspectOldKey` | `74` |
| Sword inspection (reworked) | Unbound | `inspectReworkKey` | `0` |
| Hand Editor | P | `editorKey` | `80` |

With compatible animations, **I** supports swords, pickaxes, goat horns and golden dandelions. Try an idle sword in the main hand with the other hand free. If you open the Hand Editor at the same moment, the editor takes priority.

Assign keys in **Shortcuts**. Reusing another Punchy! key swaps the assignments. For manual edits use `0` for Unbound, `65–90` for A–Z, `96–105` for Numpad 0–9 or `120–123` for F9–F12. With duplicate values in JSON, the first action in the table keeps the key. Full Keyboard Gameplay reserves Numpad 1–9 for looking around. A saved binding for one of those keys resumes when you change keyboard modes.

Imported [animation packs](ANIMATION_PACKS.md) can add shortcuts for compatible held items. Assign them under **Shortcuts**. They start **Unbound** even when a Java pack suggests a key. The optional `triggerKeys` object saves each key by action ID so reordering packs keeps your bindings.

### Settings in other mods

Each client saves its own shortcuts. When remapping, check both Minecraft and the other clients for conflicts. The table shows defaults, which may differ from your saved layout.

| Client | Controls and settings |
| --- | --- |
| Punchy! Moves | **Home** toggles the shoulder camera, **Insert** opens its editor, top-row **0** toggles free camera and **U** opens the emote wheel. The four direct emote shortcuts start unbound. Use **F8 → fABs Punchy! Moves → Controls**. Third-person player motion, camera and emote preferences live in `mods/fABsPunchyMoves/config/moves.json`. |
| Epic Fight | **K** opens Skills, **Y** opens Emotes, **F7** opens TPS Setup and **Mouse 4** switches combat mode. Combat bindings live in `mods/fABsEpicFight/config/combat.cfg`. |
| Physics Pro | **F9** opens the physics menu and **F6** controls GUI physics. Check `mods/fABsPhysicsPro/config/controls.json` before assigning F9 here. |
| ParCool | Configure traversal and movement actions in ParCool. Punchy! only controls the appearance of your arms during movement. |

## Hand Editor

1. Equip the item and press **P** in first person while out of combat. Choose **Main** or **Off**. An empty hand starts on **Arm**.
2. Select **Item** to adjust the held object or **Arm** for the arm. With a compatible main-hand fishing rod, **Line** adjusts where the line meets the tip. Keep **Show arms** on and leave the rod out of your exclusion list.
3. Choose the scope on the second row. **Item** limits changes to that item type. **Tag** cycles through available tags on repeated clicks. **Group** covers a tool family or, for other items, the namespace. **All** affects the selected hand across items.
4. Drag a slider, or select a row with **Up/Down** and nudge it with **Left/Right**. Hold **Shift** for ten steps. **Home/End** jump to the limits and **Page Up/Down** move by a tenth of the range. Double-click the number or press **Space** to enter a value. Use a decimal point or comma. While typing, **Ctrl+Z** only undoes text changes in that field. Press **Enter** to apply or **Esc** to cancel that field. Scroll the wheel for more rows. Right-click a slider to reset its value. **Reset** clears the selected target and scope. **Mirror to other hand** copies a reflected adjustment to the opposite hand. Use **Ctrl+Z** to undo and **Ctrl+Y** or **Ctrl+Shift+Z** to redo up to 50 edits. Saving or discarding clears the history.
5. Choose **Done** to save and close. **Save** or **Enter** outside a text field keeps the preview and leaves the editor open. **Discard**, **Esc** or the editor shortcut closes the panel and drops changes since the last save.

Adjustments from **All**, **Group**, each matching **Tag** and **Item** add together. If a reset leaves the object shifted, check the other scopes. Arm rotation needs a narrower scope than **All**. **Line** uses **Item** only.

## General

Values below are the defaults stored in JSON. **Arm physics**, **Item physics** and **Rowing** start on because their corresponding `disable` fields are `false`.

| Setting | JSON field | Default | Effect |
| --- | --- | --- | --- |
| Enable Punchy! | `enableMod` | `true` | Enable the client's animation features. |
| Show arms | `showArms` | `true` | Draw arms with supported held items. Some first-person poses and 3D models also need this switch. |
| Hand editor sounds | `interfaceSounds` | `true` | Play a click when choosing a button or releasing a slider at a changed value. |
| Hand sway | `enableSway` | `true` | Allow gentle idle motion. |
| Arm physics | `disableArmPhysics` | `false` | Let arms lag and settle during movement. |
| Item physics | `disableNativeItemPhysics` | `false` | Let lanterns and articulated items swing. Shield recoil needs both physics switches. |
| Resource pack model parts | `disableResourcePackModelParts` | `false` | Animate supported 3D items by bone. Turn this off for static models. |
| Held vehicles | `disableBoatMinecartRaftModels` | `false` | Show boats, rafts, minecarts and their cargo. |
| Held chests | `disableChestModels` | `false` | Let chest lids open when falling. |
| Held pistons | `disablePistonModels` | `false` | Let pistons extend during falls and on redstone components. |
| Held enchanting tables | `disableEnchantingTableModels` | `false` | Show a floating book with moving pages. |
| Show empty offhand | `showEmptyOffhand` | `false` | Show the free left hand when **Show arms** is on and the pose leaves it available. |
| Animation speed | `animationSpeed` | `5.5` | Adjust visual speed from 0.5 to 7 in steps of 0.1. Gameplay timing stays the same. |
| Inspection volume | `inspectVolume` | `1` | Adjust inspection sounds from 0 to 1 in steps of 0.05. Zero mutes them. |
| 3D Items | `items3D` | `true` | Choose **1** for compatible models or **0** for ordinary items. The included Better Lanterns models work with both choices. |
| Combat camera | `autoPerspective` | `false` | Choose **Keep current view** or **Third person in combat** with a compatible Epic Fight client. F5 overrides the automatic return. |

### Compatibility

**Built-in mod support** starts on. Turn it off to let Epic Fight keep its own combat hands and skip automatic combat camera changes. Your camera preference is kept. Other mods that use the [item grip API](ItemModels.md) get their own switches. Disable a provider to try the standard grip for its items. You can enable it again without restarting.

In `punchy_config.json`, set `builtInModSupport` to `false` to turn off the built-in integration. The `apiDisabledIds` list stores provider IDs, for example `["example_models","example_pack/tools"]`. Disabling a parent also disables its subgroups. Resetting defaults enables all providers.

### Excluded items

Separate patterns with commas or spaces. The first match wins. Use `*` for any number of characters and `?` for one. For example, `!example:staff, example:, minecraft:*_shovel` leaves both hands to the game for the staff. Other items from `example` and vanilla shovels exclude just the matching hand.

The exact entry `minecraft:air` keeps bare-hand idle and punches native. Wildcards skip the empty hand. **Show empty offhand** can still display the left arm. Actions that need both hands can temporarily take over.

The menu expands a plain name such as `stick` to `minecraft:stick`. In JSON, use the full item ID because a bare name means a namespace. The `!` prefix in the menu becomes a separate entry in `blacklistApplyDualHanded`. Both fields start empty. This example shows the two fields to edit in your existing file.

```json
{
  "itemBlacklist": ["example:staff", "example:", "minecraft:*_shovel"],
  "blacklistApplyDualHanded": { "example:staff": true }
}
```

## Movement

| Setting | JSON field | Default | Effect |
| --- | --- | --- | --- |
| Walking motion | `enableCustomWalk` | `true` | Walking animation |
| Sprint arm swing | `enableSprintArmSwing` | `true` | Arm swing while sprinting |
| Falling | `enableFallArmAnimation` | `true` | Arm motion during a fall |
| Climbing | `enableClimbAnimation` | `true` | Ladder and vine motion |
| Swimming | `enableSwimAnimation` | `true` | Swimming strokes |
| Crawling | `enableCrawlAnimation` | `true` | Crawling motion |
| Elytra flight | `enableElytraFlightAnimation` | `true` | Arms spread during gliding |
| Camera animations | `enableCameraAnimations` | `true` | Follow your hand motion when mounting a horse. |
| Rowing | `disableBoatFirstPersonAnimations` | `false` | First-person paddling in a boat or raft. Steering is unchanged. |
| Sprint swing intensity | `sprintArmSwingIntensity` | `1` | Range -1 to 1 in steps of 0.01. Zero or less turns off the swing. |
| Sprint swing speed | `sprintArmSwingSpeed` | `0` | Range -1 to 1 in steps of 0.01. Use -1 to stop the sprint cycle or 0 for normal speed. |

## Arm effects

The visible overlays need compatible local arm artwork and a supported skin. Shivering has a separate motion control.

| Setting | JSON field | Default | Effect |
| --- | --- | --- | --- |
| Shivering | `enableFreezeShake` | `true` | Hands shake as you freeze. |
| Frost | `enableFreezeArmOverlay` | `true` | Frost builds up on cold hands. |
| Mud | `enableMud` | `true` | Digging in muddy blocks leaves mud on the hand. Water clears it. |
| Heat | `enableBurn` | `true` | Holding a hot item leaves a heat mark. |
| Armour sleeves | `renderArmorArmsFP` | `true` | Show your equipped chestplate on visible first-person arms. This works independently of 3D Items. |
| Item particles | `enableParticles` | `true` | Show drops, leaves and petals on supported items. |
| Particle lighting | `enableModelPartsGlow` | `true` | Keep glowing item particles bright in dim light. |
| Glow in the dark | `enableBlurGlowAtDark` | `true` | Show glow effects flagged for low light. |
| Arm flames | `disableEnhancedFireArmEffects` | `false` | Show flames on your arms while burning. Turning the switch off restores the screen overlay. |
