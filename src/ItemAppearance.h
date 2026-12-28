#pragma once

#include <cstdint>
#include <variant>
#if __has_include("mc/world/item/ItemStack.h")
#include "mc/deps/nbt/CompoundTagVariant.h"
#include "mc/world/item/ItemStack.h"
#endif

namespace punchy::models {

// Use only on a potion's tintindex 0 overlay. Bedrock potion stack aux
// values differ from PotionVariant ordinals. RGB comes from Java 26.4
// MobEffects, with the pack's minecraft:potion default for effectless potions.
[[nodiscard]] constexpr std::uint32_t potionRgb(int aux) noexcept {
    switch (aux) {
    case 5: case 6: return 0xC2FF66;             // night vision
    case 7: case 8: return 0xF6F6F6;             // invisibility
    case 9: case 10: case 11: return 0xFDFF84;   // jump boost
    case 12: case 13: return 0xFF9900;           // fire resistance
    case 14: case 15: case 16: return 0x33EBFF;  // speed
    case 17: case 18: case 42: return 0x8BAFE0;  // slowness
    case 19: case 20: return 0x98DAC0;           // water breathing
    case 21: case 22: return 0xF82423;           // instant health
    case 23: case 24: return 0xA9656A;           // instant damage
    case 25: case 26: case 27: return 0x87A363;  // poison
    case 28: case 29: case 30: return 0xCD5CAB;  // regeneration
    case 31: case 32: case 33: return 0xFFC700;  // strength
    case 34: case 35: return 0x484D48;           // weakness
    case 36: return 0x736156;                    // Bedrock decay, use Java wither
    case 37: case 38: return 0x8D82E6;           // turtle master, slowness IV + resistance III
    case 39: return 0x8D85E6;                    // strong turtle master, VI + IV
    case 40: case 41: return 0xF3CFB9;           // slow falling
    case 43: return 0xBDC9FF;                    // wind charged
    case 44: return 0x78695A;                    // weaving
    case 45: return 0x99FFA3;                    // oozing
    case 46: return 0x8C9B8C;                    // infested
    case 47: case 48: return 0x9EEEEE;           // experimental freezing
    default: return 0x385DC6;
    }
}

namespace appearance {
template <class Int, class Short, class Byte, class Compound>
[[nodiscard]] int bucketVariant(Compound const* root) noexcept {
    if (!root) return -1;
    // Check the captured entity first. Allow a direct Variant when no
    // saved compound is present. Never substitute item aux for entity data.
    auto const saved = root->mTags.find("BucketSaveData");
    if (saved != root->mTags.end()) {
        root = std::get_if<Compound>(&saved->second.mTagStorage);
        if (!root) return -1;
    }
    auto const field = root->mTags.find("Variant");
    if (field == root->mTags.end()) return -1;
    auto const* tag = &field->second.mTagStorage;
    int value = -1;
    if (auto i = std::get_if<Int>(tag)) value = i->data;
    else if (auto s = std::get_if<Short>(tag)) value = s->data;
    else if (auto b = std::get_if<Byte>(tag)) value = b->data;
    return value >= 0 && value <= 4 ? value : -1;
}
} // namespace appearance

#if __has_include("mc/world/item/ItemStack.h")
// Caller checks minecraft:axolotl_bucket. Missing data retains the base model.
[[nodiscard]] inline int axolotlVariant(::ItemStack const& stack) noexcept {
    return appearance::bucketVariant<::IntTag, ::ShortTag, ::ByteTag>(stack.mUserData.get());
}
#endif

} // namespace punchy::models
