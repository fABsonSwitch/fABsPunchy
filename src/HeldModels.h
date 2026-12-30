#pragma once
#include "ItemTextureFrames.h"
#include <array>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <map>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

class BaseActorRenderContext;
class Actor;

namespace punchy::models {
namespace creature {
enum class Hand {None, FirstRight, ThirdRight, Left};
inline constexpr Hand handFor(std::string_view id,bool main,bool world) noexcept {
    if (!id.ends_with("_bucket")) return Hand::None;
    if (id=="minecraft:axolotl_bucket" || id=="minecraft:cod_bucket" ||
        id=="minecraft:pufferfish_bucket" || id=="minecraft:salmon_bucket" ||
        id=="minecraft:tropical_fish_bucket" || id=="minecraft:tadpole_bucket")
        return !main ? Hand::Left : world ? Hand::ThirdRight : Hand::FirstRight;
    return Hand::None;
}
} // namespace creature

struct Vertex {
    float x,y,z,u,v;
};
using Quad = std::array<Vertex,4>;
static_assert(sizeof(Quad) == 80);
struct Batch {
    std::string texture;
    ItemTextureFrames frames;
    enum : uint8_t { Blend=1, Emissive=2, PotionTint=4 };
    uint8_t flags{};
    std::vector<Quad> quads;
    // Column-major affine transform for optional first-person item fragments.
    std::array<float,12> display{};
};
using Model = std::vector<Batch>;
using Library = std::map<std::string,Model,std::less<>>;

// Only parse baked local data on enable. Don't permit external texture paths,
// truncated or unbounded geometry, or invalid floating-point coordinates.
using VerifyBank=bool(*)(std::ifstream&,std::array<unsigned char,32> const&);
inline Library read(std::filesystem::path const& source,VerifyBank verify=nullptr) {
    if (std::filesystem::file_size(source) > 64*1024*1024) throw std::runtime_error("Oversized mesh cache");
    std::ifstream f(source,std::ios::binary);
    f.exceptions(std::ios::badbit | std::ios::failbit);
    auto number = [&]<class T>(T value) {
        f.read(reinterpret_cast<char*>(&value),sizeof(value));
        return value;
    };
    auto name = [&] {
        auto length = number(uint16_t{});
        if (!length || length>256) throw std::runtime_error("Invalid mesh identifier");
        std::string s(length,' ');
        f.read(s.data(),length);
        return s;
    };
    auto version=number(uint32_t{});
    if (version<0x314d4850u || version>0x334d4850u || (version&0xffffffu)!=0x4d4850u) throw std::runtime_error("Unknown mesh format");
    auto count = number(uint32_t{});
    if (count > 8192) throw std::runtime_error("Too many items");
    Library out;
    for (unsigned i=0; i<count; ++i) {
        auto [entry,unique] = out.try_emplace(name());
        auto n = number(uint16_t{});
        if (!unique || !n || n>16) throw std::runtime_error("Invalid mesh batches");
        for (unsigned j=0; j<n; ++j) {
            auto id = name();
            auto& batch = entry->second.emplace_back();
            if (version>=0x324d4850u) batch.frames=ItemTextureFrames::read(f);
            if (version>=0x334d4850u) batch.flags=number(uint8_t{});
            if (batch.flags>7) throw std::runtime_error("Unsupported mesh material");
            auto size = number(uint32_t{});
            bool bow=version==0x334d4850u && (entry->first=="minecraft:bow" ||
                entry->first=="minecraft:bow#pulling_0" || entry->first=="minecraft:bow#pulling_1" ||
                entry->first=="minecraft:bow#pulling_2");
            bool native=bow && (id=="blocks/log_oak" || id=="blocks/log_birch_top" ||
                id=="blocks/cactus_side" || id=="blocks/stone" || id=="items/arrow");
            if ((!native && (id.size()!=24 || id.find_first_not_of("0123456789abcdef")!=id.npos)) ||
                !size || size>16384) throw std::runtime_error("Invalid mesh texture or size");
            batch.texture = (native ? "textures/" : "textures/punchy/items/") + id;
            batch.quads.resize(size);
            f.read(reinterpret_cast<char*>(batch.quads.data()),size*sizeof(Quad));
            for (auto const& q : batch.quads) for (auto const& v : q) {
                if (!(std::abs(v.x)<4096 && std::abs(v.y)<4096 && std::abs(v.z)<4096 &&
                      std::abs(v.u)<4096 && std::abs(v.v)<4096)) throw std::runtime_error("Invalid vertex");
            }
        }
    }
    if (f.peek()!=std::char_traits<char>::eof()) throw std::runtime_error("Unexpected mesh data");
    // Older exports have no display metadata and stay fully renderable.
    // Reject a mismatched file as a unit without invalidating the models.
    if (!verify) return out;
    auto meta=source;
    meta.replace_extension(".pose");
    std::ifstream info(meta,std::ios::binary);
    if (info) {
        auto poses=[&]() {
            uint32_t magic{},n{};
            std::array<unsigned char,32> expected{};
            if (!info.read(reinterpret_cast<char*>(&magic),4) || magic!=0x31464850u ||
                !info.read(reinterpret_cast<char*>(expected.data()),expected.size()) ||
                !info.read(reinterpret_cast<char*>(&n),4) || n!=count || !verify(f,expected)) return false;
            for (auto& [id,model]:out) {
                uint16_t size{};
                char key[256];
                auto& matrix=model.front().display;
                if (!info.read(reinterpret_cast<char*>(&size),2) || size!=id.size() ||
                    !info.read(key,size) || std::string_view(key,size)!=id ||
                    !info.read(reinterpret_cast<char*>(matrix.data()),sizeof(matrix))) return false;
                for (auto v:matrix) if (!(std::abs(v)<4096.f)) return false;
            }
            return info.peek()==std::char_traits<char>::eof();
        };
        if (!poses()) for (auto& [_,model]:out) model.front().display={};
    }
    return out;
}
bool requestTextures(BaseActorRenderContext& ctx, Library const& library);
bool drawOverlay(BaseActorRenderContext& ctx, Model const& model, int tick, float alpha);
void requestTextures(BaseActorRenderContext& ctx, Model const& model);
bool draw(BaseActorRenderContext& ctx, Model const& model, int tick, uint32_t tint=0x385dc6,
          Actor* holder=nullptr, bool enchanted=false, creature::Hand hand=creature::Hand::None);
} // namespace punchy::models
