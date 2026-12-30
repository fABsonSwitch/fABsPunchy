#pragma once

#include "HeldModels.h"
#include <array>
#include <cstdint>
#include <optional>
#include <string_view>

namespace punchy::armor {
enum class Material : std::uint8_t { None, Leather, Chainmail, Copper, Iron, Golden, Diamond, Netherite };

struct Layer {
    Material material;
    std::string_view item;
    std::string_view texture;
};

// Resolve the standard Bedrock player attachable textures through the active packs.
inline constexpr std::array<Layer,7> layers{{
    {Material::Leather,   "leather_chestplate",   "textures/models/armor/leather_1"},
    {Material::Chainmail, "chainmail_chestplate", "textures/models/armor/chain_1"},
    {Material::Copper,    "copper_chestplate",    "textures/models/armor/copper_1"},
    {Material::Iron,      "iron_chestplate",      "textures/models/armor/iron_1"},
    {Material::Golden,    "golden_chestplate",    "textures/models/armor/gold_1"},
    {Material::Diamond,   "diamond_chestplate",   "textures/models/armor/diamond_1"},
    {Material::Netherite, "netherite_chestplate", "textures/models/armor/netherite_1"},
}};

constexpr Material material(std::string_view id) {
    if (id.starts_with("minecraft:")) id.remove_prefix(10);
    for (auto const& layer : layers) if (id==layer.item) return layer.material;
    return Material::None;
}

constexpr std::uint32_t tint(Material m, std::optional<std::uint32_t> rgb={}) {
    // Black is a valid dye. Only an absent component selects the undyed leather colour.
    return m==Material::Leather ? rgb.value_or(0xa06540u)&0xffffffu : 0xffffffu;
}

namespace detail {
inline models::Model makeModel(Layer const& layer, bool left, bool slim) {
    // Java's humanoid armour sleeve occupies the 4x12x4 arm region of a 64x32
    // atlas. Inflation adds one pixel per side without stretching the UV region.
    // Corner bits select the upper x, y and z bounds respectively.
    struct Face { std::array<unsigned,4> corners; float u, v, endV; };
    constexpr std::array<Face,6> faces{{
        {{5,4,0,1},44,16,20}, {{3,2,6,7},48,20,16},
        {{0,4,6,2},40,20,32}, {{1,0,2,3},44,20,32},
        {{5,1,3,7},48,20,32}, {{4,5,7,6},52,20,32}
    }};
    models::Model result(1);
    auto& batch=result.front();
    batch.texture=layer.texture;
    if (layer.material==Material::Leather) batch.flags=models::Batch::PotionTint;
    batch.quads.reserve(faces.size());
    for (auto const& face : faces) {
        auto& quad=batch.quads.emplace_back();
        for (unsigned i=0;i<4;++i) {
            // Mirror the entire part, including the atlas, and retain outward winding.
            // Punchy 3.2d shifts slim sleeves half a pixel outwards at full width.
            auto j=left ? 3-i : i;
            auto p=face.corners[j];
            float x=(p&1 ? 2.f : -4.f)-(slim ? .5f : 0.f);
            quad[i]={left ? -x : x, p&2 ? 11.f : -3.f, p&4 ? 3.f : -3.f,
                     (face.u+(j==0 || j==3 ? 4.f : 0.f))/64.f, (j<2 ? face.v : face.endV)/32.f};
        }
    }
    return result;
}
} // namespace detail

// All positions are in pixels relative to the arm pivot, before the hand pose.
inline models::Model const& model(Material m, bool left, bool slim) {
    static models::Model const empty;
    auto index=static_cast<unsigned>(m);
    if (!index || index>layers.size()) return empty;
    static auto const cache=[] {
        std::array<std::array<models::Model,4>,layers.size()> result;
        for (auto const& layer : layers)
            for (unsigned pose=0;pose<4;++pose)
                result[static_cast<unsigned>(layer.material)-1][pose]=
                    detail::makeModel(layer,(pose&1)!=0,(pose&2)!=0);
        return result;
    }();
    return cache[index-1][unsigned(left)+2*unsigned(slim)];
}
} // namespace punchy::armor
