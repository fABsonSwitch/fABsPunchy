#include "../src/HeldModels.h"
#include <cassert>
#include <iostream>
#include <set>
#include <sstream>

using namespace punchy::models;

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    std::filesystem::path root(argv[1]);
    auto bank = read(root/"config/held.bin");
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
                assert(id.find("potion")!=id.npos && layer.quads.size()==6);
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
    assert(defaults==671 && bank.size()==796 && animated==39 && tinted==8);
    assert(bank.at("minecraft:diamond").front().flags & Batch::Emissive);
    assert(bank.at("minecraft:mace#mace_wind_burst_3d").back().flags & Batch::Emissive);
    assert(!(bank.at("minecraft:diamond_sword").front().flags & Batch::Emissive));
    assert(bank.at("minecraft:iron_sword").front().flags == 0);
}
