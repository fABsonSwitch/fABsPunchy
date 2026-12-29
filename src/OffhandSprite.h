#pragma once
#include "AttachablePose.h"
#include "Offhand.h"
#include "Ownership.h"

namespace punchy::attachable {
// Plain single-layer sprites only. Leave maps, charged, dyed, tipped,
// animated and unrecognised items with their own renderers.
constexpr bool flatLeft(std::string_view id,int aux) {
    if (handheld(id)) return true;
    if (!id.starts_with("minecraft:")) return false;
    id.remove_prefix(10);
    if (id=="arrow") return aux==0;
    return id=="goat_horn" || id=="golden_dandelion" || id=="totem_of_undying" || id=="totem" ||
           id=="firework_rocket" || id=="fireworks" || id=="nautilus_shell" || id=="apple" ||
           id=="bread" || id=="potato" || id=="carrot" || id=="beetroot" || id=="wheat" ||
           id=="emerald" || id=="coal" || id=="charcoal" || id=="amethyst_shard" ||
           id=="iron_ingot" || id=="gold_ingot" || id=="shears" || id=="diamond";
}

constexpr bool flatOwner(Owner owner,bool registered,bool equipped) {
    return !registered && equipped &&
        (owner==Owner::Standalone || owner==Owner::Build || owner==Owner::Idle);
}

inline std::string leftTexture(std::string_view id) {
    if (!flatLeft(id,0)) return {};
    if (id=="minecraft:golden_dandelion") return "textures/blocks/golden_dandelion";
    auto name=std::string{id.substr(10)};
    if (name=="totem_of_undying") name="totem";
    if (name=="firework_rocket") name="fireworks";
    if (name=="nautilus_shell") name="nautilus";
    if (name.starts_with("wooden_") || name.starts_with("golden_")) name.erase(4,2);
    return "textures/items/"+name;
}

// Java 26.4 thirdperson_lefthand, including ItemTransform's two sign
// reversals. Punchy masks the vanilla tooting model throughout use_horn.
// Bake in local pixels. drawAttachment supplies the animated socket once.
inline glm::mat4 leftDisplay(std::string_view id) {
    std::array<float,10> values{1};
    if (id.ends_with("_sword"))
        values={1,0,0,0,12.256821f,-2.8015594f,0,0,.03891051f,.019455194f};
    else if (id.ends_with("_shovel"))
        values={1,0,0,0,-17,-89,4,-.03f,.049999997f,-.02f};
    else if (id=="minecraft:arrow")
        values={1,.14999999f,-.13999997f,.059999995f,-132,-89,1,.06999999f,.089999974f,-.059999995f};
    else if (id=="minecraft:golden_dandelion")
        values={1.2622569f,.09338522f,.07782102f,.019455194f,0,17.15953f,0,0,0,0};
    else if (id=="minecraft:diamond")
        values={1,0,-.26459146f,.070038795f,3.8521423f,14.357971f,0,.11284047f,.22178984f,-.029182851f};
    auto view=glm::inverse(inspection::socket(true))*offhand::attach(values);
    if (handheld(id)) {
        view=glm::translate(view,{0,4,.5f});
        return glm::scale(inspection::xyz(view,{0,-90,55}),glm::vec3{.85f});
    }
    return glm::scale(glm::translate(view,{0,3,1}),glm::vec3{.55f});
}
inline constexpr std::string_view leftKey="#left_sprite";
} // namespace punchy::attachable
