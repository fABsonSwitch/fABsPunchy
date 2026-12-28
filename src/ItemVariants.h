#pragma once
#include <algorithm>
#include <array>
#include <string>
#include <string_view>

namespace punchy::models {
struct VariantState {
    int aux{-1};             // ItemStackBase::getAuxValue()
    int remaining{-1};       // Remaining use ticks, -1 when not drinking this stack
    bool cast{};             // Bedrock fishing rod icon frame 1
    int compassFrame{-1};    // CompassSpriteCalculator's 32-frame atlas index
    int axolotlVariant{-1};  // Bucket entity variant, independent of stack aux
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
    if (state.remaining >= 0 && (item == "potion" || item == "ominous_bottle" || item == "honey_bottle")) {
        // Java range_dispatch picks the greatest threshold <= remaining.
        // Honey starts at 35, the others at 25. Below the last threshold
        // the fallback remains stage 4 until the use ends.
        int stage = std::clamp((item == "honey_bottle" ? 7 : 5) - state.remaining / 5,0,4);
        return key(item) + "_drink_" + char('0' + stage);
    }
    return {};
}
} // namespace punchy::models
