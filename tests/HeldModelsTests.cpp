#include "../src/HeldModels.h"
#include "../src/ThirdPerson.h"
#include <cassert>
#include <iostream>
#include <set>
#include <sstream>

using namespace punchy::models;

using Keys = std::set<std::string>;
static Keys checkBank(std::filesystem::path const& root, char const* name,
                      std::string const& vanilla) {
    auto bank = read(root/"config"/name);
    Keys keys, native;
    bool bow = bank.contains("minecraft:bow"), crossbow = bank.contains("minecraft:crossbow");
    bool wings = bank.contains("minecraft:elytra");
    bool lanterns = std::string_view(name).starts_with("lanterns");
    bool potions = bank.contains("minecraft:potion#drink_0");
    size_t defaults{}, quads{}, animated{}, tinted{}, glow{}, translucent{};
    std::set<std::string> textures;
    for (auto const& [id, model] : bank) {
        keys.insert(id);
        if (id.find('#') == id.npos) {
            ++defaults;
            bool ranged = id=="minecraft:bow" || id=="minecraft:crossbow";
            assert(punchy::third::supportsItem(id,false) == !ranged);
            if (lanterns) assert(punchy::third::lantern(id));
            if (ranged || punchy::third::toolAttachment(id) || id=="minecraft:elytra" ||
                id=="minecraft:mace" || id=="minecraft:fishing_rod")
                assert(punchy::third::opaque(model));
        }
        bool moving = false;
        for (auto const& layer : model) {
            auto path = root/"resource_packs/Punchy"/(layer.texture+".png");
            if (layer.texture.starts_with("textures/punchy/")) {
                assert(std::filesystem::is_regular_file(path));
            } else {
                assert(id=="minecraft:bow" || id.starts_with("minecraft:bow#pulling_"));
                native.insert(layer.texture);
                if (!vanilla.empty()) {
                    auto suffix = layer.texture=="textures/blocks/cactus_side" ? ".tga" : ".png";
                    assert(vanilla.find("\""+layer.texture+suffix+"\"") != std::string::npos);
                }
            }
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
    if (lanterns) {
        assert(defaults==10 && bank.size()==10 && animated==10 && native.empty());
        return keys;
    }
    if (bow) {
        Keys expected{"textures/blocks/cactus_side","textures/blocks/log_birch_top",
                      "textures/blocks/log_oak","textures/blocks/stone","textures/items/arrow"};
        assert(native==expected);
    }
    for (auto weapon : {"minecraft:bow","minecraft:crossbow"})
        for (int i=0;i<3;++i)
            assert(bank.contains(std::string(weapon)+"#pulling_"+std::to_string(i)) == bank.contains(weapon));
    assert(bank.contains("minecraft:crossbow#arrow")==crossbow);
    assert(bank.contains("minecraft:crossbow#firework")==crossbow);
    assert(bank.contains("minecraft:elytra#gui")==wings);
    assert(defaults==671u+bow+crossbow+wings);
    auto extra = 4u*bow+6u*crossbow+2u*wings;
    if (potions) {
        assert(bank.size()==841+extra && animated==40 && tinted==29);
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
        assert(bank.size()==796+extra && animated==39 && tinted==8);
    }
    assert(bank.at("minecraft:diamond").front().flags & Batch::Emissive);
    assert(bank.at("minecraft:mace#mace_wind_burst_3d").back().flags & Batch::Emissive);
    assert(!(bank.at("minecraft:diamond_sword").front().flags & Batch::Emissive));
    assert(bank.at("minecraft:iron_sword").front().flags == 0);
    return keys;
}

int main(int argc, char** argv) {
    if (argc != 2 && argc != 3) return 2;
    std::filesystem::path root(argv[1]);
    std::string vanilla;
    if (argc == 3) {
        std::ifstream in(argv[2]);
        vanilla.assign(std::istreambuf_iterator<char>(in),{});
        if (vanilla.empty()) return 2;
    }
    auto first = checkBank(root,"held.bin",vanilla);
    if (std::filesystem::exists(root/"config/held_third_right.bin") ||
        std::filesystem::exists(root/"config/held_third_left.bin")) {
        for (auto file : {"held_third_right.bin","held_third_left.bin"})
            if (checkBank(root,file,vanilla) != first) return 1;
    }
    if (std::filesystem::exists(root/"config/lanterns.bin")) {
        auto lamps = checkBank(root,"lanterns.bin",vanilla);
        for (auto file : {"lanterns_third_right.bin","lanterns_third_left.bin"})
            if (checkBank(root,file,vanilla)!=lamps) return 1;
    }
}
