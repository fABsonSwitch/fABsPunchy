#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <string>
#include <string_view>

namespace punchy::models {
struct VariantState {
    int aux{-1};             // ItemStackBase::getAuxValue()
    int remaining{-1};       // Remaining use ticks, -1 when not drinking this stack
    bool cast{};             // Bedrock fishing rod icon frame 1
    int compassFrame{-1};    // CompassSpriteCalculator's 32-frame atlas index
    int axolotlVariant{-1};  // Bucket entity variant, independent of stack aux
    float elapsed{-1.f};     // Active hand's elapsed use ticks, including partial tick
};

// The empty result tells the renderer to keep the base model. These are
// complete replacements only. Enchanted mace layers require compositing.
inline std::string variantKey(std::string_view bedrockId, VariantState const& state) {
    if (!bedrockId.starts_with("minecraft:")) return {};
    auto item = bedrockId.substr(10);
    auto key = [&](std::string_view stem) {
        std::string result(bedrockId);
        result += '#';
        result += stem;
        return result;
    };

    if (item == "bed" || item == "banner") {
        // Vanilla bed icon order. Banner recipes use the reverse ordering.
        static constexpr std::array colors{
            "white", "orange", "magenta", "light_blue", "yellow", "lime", "pink", "gray",
            "light_gray", "cyan", "purple", "blue", "brown", "green", "red", "black"
        };
        if (state.aux <= 0 || state.aux >= 16) return {};
        int index = item == "bed" ? state.aux : 15-state.aux;
        return key(colors[index]) + (item == "bed" ? "_bed_3d" : "_banner_3d");
    }
    if (item == "suspicious_stew") {
        // Bedrock SuspiciousStewType flower order, matched to the Java
        // recipes for the same flowers. Blindness is the pack fallback.
        static constexpr std::array effects{
            "night_vision", "jump_boost", "weakness", "", "poison", "saturation", "saturation",
            "fire_resistance", "regeneration", "wither", "night_vision", "", "nausea"
        };
        if (state.aux < 0 || state.aux >= 13 || !effects[state.aux][0]) return {};
        return key(effects[state.aux]) + "_stew_3d";
    }
    if (item == "axolotl_bucket") {
        // Bedrock entity component groups use cyan=1 and wild=3.
        static constexpr std::array variants{"lucy", "cyan", "gold", "wild", "blue"};
        if (state.axolotlVariant <= 0 || state.axolotlVariant >= 5) return {};
        return key("axolotl_bucket_") + variants[state.axolotlVariant] + "_3d";
    }
    if (item == "fishing_rod" && state.cast) return key("fishing_rod_cast_3d");
    if (item == "compass" || item == "recovery_compass") {
        // Same atlas order as Java's compass_NN. Frame 00 is the default.
        if (state.compassFrame <= 0 || state.compassFrame >= 32) return {};
        auto result = key(item);
        result += '_';
        result += char('0' + state.compassFrame / 10);
        result += char('0' + state.compassFrame % 10);
        return result;
    }
    if (item == "potion" || item == "ominous_bottle" || item == "honey_bottle") {
        if (state.elapsed >= 0 && std::isfinite(state.elapsed)) {
            // Just 3D Potions 1.2 selects the last elapsed threshold reached.
            static constexpr std::array<float,20> regular{
                .5f,.8f,1.2f,3,4,4.5f,5,9,12,13.5f,15,16.5f,18,19.5f,21,23,25,27,29,32
            };
            static constexpr std::array<float,20> honey{
                .5f,.8f,1.2f,3,4,4.5f,5,9,15,17,20,23,25,28,33,35,37,38,39,40
            };
            bool const isHoney = item == "honey_bottle";
            auto const& times = isHoney ? honey : regular;
            auto frame = std::upper_bound(times.begin(),times.end(),state.elapsed) - times.begin() - 1;
            // Honey's using_item=true fallback is explicitly the last frame.
            // The other bottles keep their resting model until tick 0.5.
            if (frame < 0 && !isHoney) return {};
            return key(isHoney ? "drink_honey_" : item == "potion" ? "drink_" : "omin_drink_")
                + std::to_string(frame < 0 ? 19 : frame);
        }
        if (state.remaining < 0) return {};
        // Java range_dispatch picks the greatest threshold <= remaining.
        // Honey starts at 35, the others at 25. Below the last threshold
        // the fallback remains stage 4 until the use ends.
        int stage = std::clamp((item == "honey_bottle" ? 7 : 5) - state.remaining / 5,0,4);
        return key(item) + "_drink_" + char('0' + stage);
    }
    return {};
}

// An interrupted pack update can leave the first and last stages intact
// while an intermediate mesh is missing. Select one schedule for the sip.
template <class Bank>
inline bool completeDrinkStages(std::string_view id,Bank const& bank) {
    int index=id=="minecraft:potion"?0:id=="minecraft:honey_bottle"?1:id=="minecraft:ominous_bottle"?2:-1;
    if (index<0) return false;
    static auto const names=[] {
        std::array<std::array<std::string,20>,3> keys;
        constexpr std::array stems{"minecraft:potion#drink_","minecraft:honey_bottle#drink_honey_",
                                   "minecraft:ominous_bottle#omin_drink_"};
        for (size_t i=0;i<keys.size();++i)
            for (size_t j=0;j<keys[i].size();++j) keys[i][j]=stems[i]+std::to_string(j);
        return keys;
    }();
    for (auto const& key:names[index]) if (!bank.contains(key)) return false;
    return true;
}

// Older Just 3D Stuffs caches still have the five remaining-time stages.
// Check the hand's own cache so profiles can be replaced independently.
template <class Bank>
inline std::string variantKey(std::string_view id, VariantState state, Bank const& bank) {
    if (state.elapsed>=0 && !completeDrinkStages(id,bank)) state.elapsed=-1.f;
    return variantKey(id,state);
}
} // namespace punchy::models
