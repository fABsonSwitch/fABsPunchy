#include "../src/ItemVariants.h"
#include <cstdlib>
#include <iostream>

using punchy::models::variantKey;
using punchy::models::VariantState;

static int checks;
static void expect(std::string_view id, VariantState state, std::string_view stem = {}) {
    auto key = variantKey(id,state);
    auto expected = stem.empty() ? std::string{} : std::string(id) + "#" + std::string(stem);
    if (key != expected) {
        std::cerr << id << " expected [" << expected << "] got [" << key << "]\n";
        std::exit(1);
    }
    ++checks;
}

int main() {
    constexpr std::array colors{
        "black", "red", "green", "brown", "blue", "purple", "cyan", "light_gray",
        "gray", "pink", "lime", "yellow", "light_blue", "magenta", "orange", "white"
    };
    for (int i=0; i<16; ++i) {
        expect("minecraft:banner",{.aux=i},i ? std::string(colors[i]) + "_banner_3d" : "");
        expect("minecraft:bed",{.aux=i},i ? std::string(colors[15-i]) + "_bed_3d" : "");
    }
    expect("minecraft:bed",{.aux=16});
    expect("minecraft:banner",{});
    expect("minecraft:straw_bed",{.aux=2});

    constexpr std::array stews{
        "night_vision_stew_3d", "jump_boost_stew_3d", "weakness_stew_3d", "", "poison_stew_3d",
        "saturation_stew_3d", "saturation_stew_3d", "fire_resistance_stew_3d", "regeneration_stew_3d",
        "wither_stew_3d", "night_vision_stew_3d", "", "nausea_stew_3d"
    };
    for (int i=0; i<13; ++i) expect("minecraft:suspicious_stew",{.aux=i},stews[i]);
    expect("minecraft:suspicious_stew",{.aux=13});
    expect("minecraft:suspicious_stew",{});

    for (auto item : {"potion","ominous_bottle","honey_bottle"}) {
        auto id = std::string("minecraft:") + item;
        bool honey = id == "minecraft:honey_bottle";
        expect(id,{});
        for (int tick=0; tick<=45; ++tick) {
            int t = tick - (honey ? 10 : 0);
            int stage = t >= 25 ? 0 : t >= 20 ? 1 : t >= 15 ? 2 : t >= 10 ? 3 : 4;
            expect(id,{.remaining=tick},std::string(item)+"_drink_"+std::to_string(stage));
        }
    }
    expect("minecraft:splash_potion",{.remaining=20});
    expect("minecraft:fishing_rod",{.aux=1});
    expect("minecraft:fishing_rod",{.cast=true},"fishing_rod_cast_3d");
    for (auto item : {"compass","recovery_compass"}) {
        auto id = std::string("minecraft:") + item;
        for (int i=1; i<=31; ++i) {
            auto stem = std::string(item) + (i < 10 ? "_0" : "_") + std::to_string(i);
            expect(id,{.compassFrame=i},stem);
        }
        expect(id,{.compassFrame=0});
        expect(id,{.compassFrame=32});
        expect(id,{});
    }
    expect("minecraft:axolotl_bucket",{.aux=4});
    expect("minecraft:axolotl_bucket",{.axolotlVariant=0});
    expect("minecraft:axolotl_bucket",{.axolotlVariant=1},"axolotl_bucket_cyan_3d");
    expect("minecraft:axolotl_bucket",{.axolotlVariant=2},"axolotl_bucket_gold_3d");
    expect("minecraft:axolotl_bucket",{.axolotlVariant=3},"axolotl_bucket_wild_3d");
    expect("minecraft:axolotl_bucket",{.axolotlVariant=4},"axolotl_bucket_blue_3d");
    expect("minecraft:axolotl_bucket",{.axolotlVariant=5});
    expect("minecraft:mace",{.aux=1});
    expect("custom:bed",{.aux=11});
    expect("",{});
    std::cout << checks << " variant checks passed\n";
}
