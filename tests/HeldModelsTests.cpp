#include "../src/HeldModels.h"
#include <cassert>
#include <iostream>
#include <set>
#include <sstream>

using namespace punchy::models;

static bool checkBank(std::filesystem::path const& root, char const* name) {
    auto bank = read(root/"config"/name);
    bool potions = bank.contains("minecraft:potion#drink_0");
    size_t defaults{}, quads{}, animated{}, tinted{}, glow{}, translucent{};
    std::set<std::string> textures;
    for (auto const& [id, model] : bank) {
        defaults += id.find('#') == id.npos;
        bool moving = false;
        for (auto const& layer : model) {
            auto path = root/"resource_packs/Punchy"/(layer.texture+".png");
            assert(std::filesystem::is_regular_file(path));
            textures.insert(layer.texture);
            quads += layer.quads.size();
            moving |= layer.frames.period() != 0;
            if (layer.flags & Batch::PotionTint) {
                bool spill = potions && id.starts_with("minecraft:potion#drink_") && layer.quads.size()==24;
                assert(id.find("potion")!=id.npos && (spill || layer.quads.size()==6));
                ++tinted;
            }
            glow += bool(layer.flags & Batch::Emissive);
            translucent += bool(layer.flags & Batch::Blend);
            assert(!layer.frames.needsInterpolation());
            auto uv = layer.frames.at(0);
            assert(uv.u(0)>=0 && uv.v(0)>=0 && uv.u(1)<=1.0001f && uv.v(1)<=1.0001f);
        }
        animated += moving;
    }
    std::cout << defaults << " IDs, " << bank.size() << " models, " << textures.size()
              << " textures, " << quads << " quads, " << animated << " animated models, "
              << tinted << " potion layers, " << glow << " luminous and " << translucent
              << " blended batches\n";
    assert(defaults==671);
    if (potions) {
        assert(bank.size()==841 && animated==40 && tinted==29);
        for (auto id : {"minecraft:potion","minecraft:honey_bottle","minecraft:ominous_bottle"}) {
            std::string item(id);
            auto stem = item == "minecraft:potion" ? "drink_" :
                        item == "minecraft:honey_bottle" ? "drink_honey_" : "omin_drink_";
            assert(!bank.contains(item+"#"+item.substr(10)+"_drink_0"));
            for (int i=0; i<20; ++i) {
                auto const& frame = bank.at(item+"#"+stem+std::to_string(i));
                size_t faces = 0;
                for (auto const& layer : frame)
                    if (layer.flags & Batch::PotionTint) faces += layer.quads.size();
                assert(faces == (item == "minecraft:potion" ? (i>=1 && i<=5 ? 30u : 6u) : 0u));
            }
        }
        auto const& lingering = bank.at("minecraft:lingering_potion");
        assert(std::any_of(lingering.begin(),lingering.end(),[](auto const& layer) {
            return layer.frames.period()==41 && (layer.flags & Batch::PotionTint);
        }));
    } else {
        assert(bank.size()==796 && animated==39 && tinted==8);
    }
    assert(bank.at("minecraft:diamond").front().flags & Batch::Emissive);
    assert(bank.at("minecraft:mace#mace_wind_burst_3d").back().flags & Batch::Emissive);
    assert(!(bank.at("minecraft:diamond_sword").front().flags & Batch::Emissive));
    assert(bank.at("minecraft:iron_sword").front().flags == 0);
    return potions;
}

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    std::filesystem::path root(argv[1]);
    auto potions = checkBank(root,"held.bin");
    if (std::filesystem::exists(root/"config/held_third_right.bin") ||
        std::filesystem::exists(root/"config/held_third_left.bin")) {
        for (auto file : {"held_third_right.bin","held_third_left.bin"})
            if (checkBank(root,file) != potions) return 1;
    }
}
