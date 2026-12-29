#pragma once
#include "InspectionFrame.h"
#include <optional>
#include <string_view>

namespace punchy::attachable {
enum class Kind { Trident, Shield };

// Epic Fight batches these vanilla items into the first-person arm draw.
// Match only the supported vanilla identifiers, never a third-party suffix.
constexpr bool handheld(std::string_view id) {
    if (!id.starts_with("minecraft:")) return false;
    id.remove_prefix(10);
    auto split=id.find('_');
    if (split==id.npos) return false;
    auto material=id.substr(0,split), tool=id.substr(split+1);
    return (material=="wooden" || material=="stone" || material=="copper" ||
            material=="iron" || material=="golden" || material=="diamond" || material=="netherite") &&
           (tool=="sword" || tool=="shovel" || tool=="axe" || tool=="hoe" || tool=="pickaxe");
}

// Java 26.4 item/handheld, followed by Punchy 3.2d's per-group tuning.
// A generated sprite already has the source PNG's orientation. The native
// renderer's axe and hoe correction would mirror the cutting edge here.
inline glm::mat4 handheldDisplay(std::string_view id) {
    constexpr glm::vec3 center{-.04f,-.14f,.11f}, offset{-.04f,-.03f,-.02f};
    glm::vec3 pivot{},rotation{};
    if (id.ends_with("_sword")) {
        pivot={0,.03891051f,.019455194f};
        rotation={12.256821f,2.8015594f,0};
    } else if (id.ends_with("_shovel")) {
        pivot={.03f,.049999997f,-.02f};
        rotation={-17,89,-4};
    }
    auto frame=glm::translate(glm::mat4{1},16.f*(pivot+center));
    frame=inspection::xyz(frame,rotation);
    frame=glm::translate(frame,16.f*(offset-center)+glm::vec3{0,4,.5f});
    return glm::scale(inspection::xyz(frame,{0,-90,55}),glm::vec3{.85f});
}

// Epic Fight 21.17.3.1 generated item models. Preserve Java's
// third-person scale and XYZ rotation on Punchy's first-person wrist.
// Grip measurements use the original PNG, counted from the lower left.
struct Weapon {
    std::string_view family;
    int pixels;
    float grip;
    glm::vec3 angles,scale;
};
inline constexpr std::optional<Weapon> epicWeapon(std::string_view id) {
    if (!id.starts_with("epicfight:") || !handItem(id)) return {};
    auto family=id.substr(id.find_last_of(":_")+1);
    if (family=="greatsword") return Weapon{family,32,7,{0,-90,45},{2,2,1}};
    if (family=="longsword") return Weapon{family,24,5,{0,-90,45},{1.5f,1.5f,1}};
    if (family=="tachi") return Weapon{family,30,4.5f,{20,-90,55},{1.875f,1.875f,.85f}};
    if (family=="spear") return Weapon{family,40,18.5f,{0,-90,35},{2.5f,2.5f,1}};
    if (family=="dagger") return Weapon{family,16,4,{0,-90,45},{1,1,1}};
    if (family=="uchigatana") return Weapon{family,32,3.5f,{0,-90,55},{2,2,.85f}};
    if (family=="bokken") return Weapon{family,32,4.5f,{-10,-90,35},{1.7f,1.7f,1}};
    return {};
}
inline glm::mat4 epicDisplay(Weapon const& weapon) {
    // In either socket the palm centre is (0,-2,2) model pixels.
    // The dagger's left display mirrors Y and Z rotations, then Java
    // reverses those signs for the left hand. Both use the same mesh.
    auto frame=glm::translate(glm::mat4{1},{0,-2,2});
    frame=glm::scale(inspection::xyz(frame,weapon.angles),weapon.scale);
    float contact=weapon.grip*16.f/weapon.pixels-8.f;
    return glm::translate(frame,{-contact,-contact,0});
}

inline constexpr std::optional<Kind> kind(std::string_view id) {
    if (id=="minecraft:trident") return Kind::Trident;
    if (id=="minecraft:shield") return Kind::Shield;
    return {};
}

inline constexpr glm::vec3 pivot(Kind k) {
    return k==Kind::Trident ? glm::vec3{0,24,0} : glm::vec3{1,15.5f,3};
}

// Input vertices are relative to the native attachable's pivot in model
// pixels with Y down. The shield handle is 12.5 pixels above its pivot.
// ItemTransform.apply centers the 16-pixel cube before the special renderer.
inline glm::mat4 display(Kind k,bool left,bool usingItem) {
    glm::vec3 position{},rotation{};
    if (k==Kind::Trident) {
        if (usingItem) {
            position = left ? glm::vec3{8,-17,-7} : glm::vec3{8,-17,9};
            rotation = {0,90,180};
        } else {
            position = left ? glm::vec3{3,17,12} : glm::vec3{11,17,-2};
            rotation = {0,60,0};
        }
    } else if (usingItem) {
        position = left ? glm::vec3{11.51f,7,2.5f} : glm::vec3{-3.49f,11,-2};
        rotation = {45,155,0};
    } else {
        position = left ? glm::vec3{10,6,12} : glm::vec3{10,6,-4};
        rotation = {0,90,0};
    }
    if (left) {
        position.x *= -1;
        rotation.y *= -1;
        rotation.z *= -1;
    }
    auto m = inspection::xyz(glm::translate(glm::mat4{1},position),rotation);
    m = glm::scale(glm::translate(m,glm::vec3{-8}),{1,-1,-1});
    return k==Kind::Shield ? glm::translate(m,{0,12.5f,2}) : m;
}

// Punched J3DS supplies a shield offset. Punchy's own trident profile
// applies with or without the optional model pack. The grip's animation
// pivot belongs to Traversal::strikeGrip, not the local item mesh.
inline glm::mat4 first(Kind k,bool left=false,bool usingItem=false,bool companion=true) {
    float side = left ? -1.f : 1.f;
    glm::vec3 c{-.04f*side,-.14f,.11f};
    glm::vec3 shift{-.04f*side,-.03f,-.02f};
    glm::vec3 rotation{},offset{};
    if (k==Kind::Trident) {
        shift.z += .07782102f;
        rotation.y = 51.828796f*side;
        offset = {-.0019454956f*side,.095330715f,-.036964953f};
    } else if (companion) {
        shift += glm::vec3{.073f*side,.03f,0};
    }
    auto m = glm::translate(inspection::socket(left),(offset+c)*16.f);
    m = inspection::xyz(m,rotation);
    return glm::translate(m,(shift-c)*16.f)*display(k,left,usingItem);
}

// Interpolate in the shield display's local coordinates. The surrounding
// socket includes a 1/16 scale and must stay outside the rotation blend.
inline glm::mat4 shield(bool left,bool companion,float weight) {
    auto idle=first(Kind::Shield,left,false,companion);
    if (weight<=0) return idle;
    auto guard=first(Kind::Shield,left,true,companion);
    if (weight>=1) return guard;
    return idle*Traversal::blend(glm::mat4{1},glm::inverse(idle)*guard,weight);
}

// Input uses centered Java model pixels, aligned to the model origin.
// The charge, pull and pack variants inherit the same display and tuning.
// The caller applies inspection::socket(false) outside this transform.
inline glm::mat4 rangedDisplay(bool crossbow) {
    static auto const display=[](bool cross) {
        constexpr glm::vec3 center{-.04f,-.14f,.11f};
        constexpr glm::vec3 offset{-.04f,-.03f,-.02f};
        auto pivot=cross?glm::vec3{0,.049999997f,0}:glm::vec3{-.049999997f,.049999997f,-.01f};
        auto tuning=cross?glm::vec3{0,21,0}:glm::vec3{4,0,-10};
        auto shift=cross?glm::vec3{2,.1f,-3}:glm::vec3{-1,-2,2.5f};
        auto angles=cross?glm::vec3{-90,0,-60}:glm::vec3{-80,260,-40};
        auto frame=glm::translate(glm::mat4{1},16.f*(pivot+center));
        frame=inspection::xyz(frame,tuning);
        frame=glm::translate(frame,16.f*(offset-center)+shift);
        frame=inspection::xyz(frame,angles);
        return glm::scale(frame,glm::vec3{.9f});
    };
    static auto const bow=display(false),cross=display(true);
    return crossbow?cross:bow;
}

// 26.4 item/spear_in_hand inherits generated geometry. Punchy applies its
// third-person view and the default grip offset to the first-person mesh.
// The returned coordinates still need the animated wrist exactly once.
inline glm::mat4 spearDisplay() {
    auto move = glm::vec3{0,2,2} + glm::vec3{-.04f,-.03f,-.02f}*16.f;
    auto view = inspection::xyz(glm::translate(glm::mat4{1},move),{5,270,-40});
    return glm::scale(view,{1.7f,1.7f,.85f});
}

// Supply an observed bone matrix in the same units as the rendered
// vertices. A singular or invalid socket must remain on the native path.
inline std::optional<glm::mat4> beforeBone(glm::mat4 const& desired,glm::mat4 const& observed) {
    auto det=glm::determinant(glm::mat3(observed));
    if (!std::isfinite(det) || std::abs(det)<1.e-8f) return {};
    auto result=desired*glm::inverse(observed);
    for(int i=0;i<4;++i) for(int j=0;j<4;++j) if (!std::isfinite(result[i][j])) return {};
    return result;
}
} // namespace punchy::attachable
