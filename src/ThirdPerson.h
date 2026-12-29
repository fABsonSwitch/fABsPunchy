#pragma once
#include <cmath>
#include <glm/gtc/matrix_transform.hpp>
#include <optional>
#include <string_view>
#include "Ownership.h"

namespace punchy::third {
struct Scope {
    unsigned& depth;
    bool outer;
    explicit Scope(unsigned& n, bool active = true) : depth(n), outer(!n) { if (active) ++depth; else active_ = false; }
    ~Scope() { if (active_) --depth; }
    Scope(Scope const&) = delete;
private:
    bool active_{true};
};
inline thread_local unsigned first{}, ui{}, item{};

enum class Hand { None, Main, Off };

constexpr Hand select(bool main, bool matchesMain, bool matchesOff) noexcept {
    return main ? (matchesMain ? Hand::Main : Hand::None)
                : (matchesOff ? Hand::Off : Hand::None);
}

// These values are checked against the linked client headers in Client.cpp.
// Some world callers supply InHand before WorldPass is added by the renderer.
constexpr bool worldPass(unsigned flags, bool firstPass, bool uiPass, bool nested) noexcept {
    return !firstPass && !uiPass && !nested && (flags & (2u | 32u)) && !(flags & (1u | 4u | 64u));
}

constexpr bool supportsItem(std::string_view id, bool usingItem) noexcept {
    if (!id.starts_with("minecraft:")) return false;
    auto grip = gripFor(id);
    if (grip != Grip::Reserved) return grip != Grip::Fist;
    // Static third-person models only. Zoom, attacks and map drawing remain native.
    if (usingItem) return false;
    return id=="minecraft:empty_map" || id=="minecraft:spyglass" || id=="minecraft:fishing_rod" ||
           id=="minecraft:wooden_spear" || id=="minecraft:stone_spear" || id=="minecraft:copper_spear" ||
           id=="minecraft:iron_spear" || id=="minecraft:golden_spear" || id=="minecraft:diamond_spear" ||
           id=="minecraft:netherite_spear";
}
constexpr bool allowed(bool enabled, bool items3D, Owner owner, bool blocked,
                       bool provider, std::string_view id, bool usingItem = false) noexcept {
    return enabled && items3D && !blocked && !provider &&
           (owner == Owner::Standalone || owner == Owner::Build || owner == Owner::Idle) &&
           supportsItem(id,usingItem);
}

inline bool finite(glm::mat4 const& m) {
    for (int col=0; col!=4; ++col) for (int row=0; row!=4; ++row)
        if (!std::isfinite(m[col][row])) return false;
    return true;
}

// Client 26.60.5 supplies a player root in blocks and item-bone translations
// in model pixels. Accept the known stock sprite and cube offsets only.
// A different root, owner-adjusted frame, or a custom socket stays native.
inline std::optional<glm::mat4> socketFrame(glm::mat4 const& root, glm::mat4 const& top,
                                            glm::mat4 bone, Hand hand, bool block,
                                            glm::mat4 const& arm, glm::mat4 const& body,
                                            glm::vec3 rest, size_t size, std::string_view id = {}) {
    if (hand == Hand::None || !finite(root) || !finite(top) || !finite(bone) ||
        !finite(arm) || !finite(body) || (size!=17 && size!=22 && size!=26)) return {};
    float side = hand == Hand::Main ? -1.f : 1.f;
    float z = size==17 ? 1.f : 0.f;
    auto close = [](glm::vec3 a, glm::vec3 b) {
        return glm::all(glm::lessThan(glm::abs(a-b),glm::vec3(.001f)));
    };
    bool slim = close(rest,{side*5.f,-2.5f,0});
    if (!slim && !close(rest,{side*5.f,-2.f,0})) return {};
    // The live arm and item axes coincide on standard player rigs. Exclude
    // independently posed, reparented and articulated provider sockets.
    for (int i=0;i<3;++i)
        if (!close(glm::vec3(bone[i]),glm::vec3(arm[i]))) return {};
    if (!close(glm::vec3(bone[3]),glm::vec3(arm * glm::vec4{side,7,z,1}))) return {};
    for (int i=0; i<3; ++i) bone[3][i] *= 1.f / 16.f;
    auto socket = root * bone;
    auto det = glm::determinant(glm::mat3(socket));
    if (!std::isfinite(det) || std::abs(det) < 1.e-7f) return {};
    auto display = glm::inverse(socket) * top;
    if (!finite(display)) return {};
    glm::vec3 expected = block ? glm::vec3{0,3,-5}
        : hand == Hand::Main ? glm::vec3{5,3,-3} : glm::vec3{3.5f,2,-4};
    // Native right-hand tools and the fishing rod have separate binds.
    // Discard that bind after verifying it, just like ordinary sprites.
    auto translation = glm::vec3(display[3]);
    bool tool = hand == Hand::Main && !block &&
                close(translation,glm::vec3{-1.6f,4.24f,0.f}/16.f);
    bool rod = hand == Hand::Main && !block && id=="minecraft:fishing_rod" &&
               close(translation,glm::vec3{1.6f,-.745744f,1.23509f}/16.f);
    if (!tool && !rod && !close(translation,expected/16.f)) return {};
    // ItemInHandLayer expects (side,10,-2) in shoulder pixels. The stock
    // socket includes (side,7,z), so translate the difference in arm axes.
    socket = glm::translate(socket,glm::vec3{0,3,-2.f-z}/16.f);
    // PlayerModel.translateToHand adjusts slim shoulder X before arm rotation.
    if (slim) socket[3] += root * (body[0] * (-side*.5f/16.f));
    auto orient = glm::rotate(socket, glm::radians(-90.f), {1,0,0});
    orient = glm::rotate(orient, glm::radians(180.f), {0,1,0});
    return glm::scale(orient, glm::vec3{1.f / 16.f});
}
} // namespace punchy::third
