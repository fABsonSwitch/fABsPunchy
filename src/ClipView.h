#pragma once
#include "ClipBank.h"
#include "Transform.h"
#include <glm/gtc/quaternion.hpp>

namespace punchy::clips {
// Map each authored bind wrist to the player's corresponding first-person wrist.
// Keep unit conversion outside the bone chain so translations are scaled once.
inline glm::mat4 toView(Side const& side, bool left) {
    auto const rest = Channels{}.local(0, side.shoulder, side.rest);
    auto const bind = glm::vec3(rest * glm::vec4(side.wrist, 1.f));
    glm::vec3 wrist{left ? .675f : -.675f, -.55f, .96f};
    constexpr float unit = .05859375f;
    auto view = glm::scale(glm::translate(glm::mat4(1), wrist), {unit, unit, -unit});
    return glm::translate(view, -bind);
}

inline Hand rebase(Hand const& pose, Side const& side, bool left) {
    auto view = toView(side, left);
    auto inverse = glm::inverse(view);
    return {view * pose.arm * inverse, view * pose.item * inverse, pose.itemVisible};
}
// The Bedrock arm is a single rigid sleeve. Its visible end must remain
// attached to the same wrist even when the grip rolls through a full turn.
// Correct only the direction of the sleeve, never the item or the wrist.
inline glm::mat4 anchorSleeve(glm::mat4 const& arm) {
    constexpr glm::vec3 wrist{-.675f, -.55f, .96f};
    constexpr glm::vec3 elbow{-.90f, -.99f, .42f};
    auto target = glm::vec3(arm * glm::vec4(wrist, 1));
    auto from = glm::mat3(arm) * (elbow - wrist);
    auto toward = elbow - target;
    if (glm::dot(toward, toward) < 1.e-7f || glm::dot(from, from) < 1.e-7f) return arm;
    auto correction = glm::mat4_cast(glm::quat(glm::normalize(from), glm::normalize(toward)));
    return glm::translate(glm::mat4(1), target) * correction * glm::translate(glm::mat4(1), -target) * arm;
}
// The player's original hand model has a different arm length and projection.
// Limit excess wrist travel smoothly. Preserve roll and the relative grip
// transform by translating both matrices together, including during a spin.
inline Hand frameInspection(Hand pose) {
    constexpr glm::vec3 wrist{-.675f, -.55f, .96f};
    auto source = glm::vec3(pose.arm * glm::vec4(wrist, 1));
    auto delta = source - wrist;
    auto reach = [](float x, float range) { return range * std::tanh(x / range); };
    auto target = wrist + glm::vec3{
        reach(delta.x, delta.x > 0 ? .74f : .14f),
        reach(delta.y, .36f),
        reach(delta.z, delta.z > 0 ? .31f : .12f)
    };
    auto shift = glm::translate(glm::mat4(1), target - source);
    auto arm = shift * pose.arm;
    auto sleeve = anchorSleeve(arm);
    // The sleeve turns around the wrist, so the palm moves with it. Move
    // the item by the same amount to keep the clip's grip on the hilt.
    static auto const palm = glm::vec4{palmPosition(armModelFrame()),1.f};
    auto follow = glm::translate(glm::mat4{1}, glm::vec3(sleeve * palm - arm * palm));
    return {sleeve, follow * shift * pose.item, pose.itemVisible};
}
// Player sprites are children of rightitem. Resolve the grip rotation
// relative to the arm in the first-person render controller's bone space.
inline glm::mat3 boneBasis(glm::vec3 degrees) {
    auto a = glm::radians(degrees);
    auto m = glm::rotate(glm::mat4(1), -a.z, {0,0,1});
    m = glm::rotate(m, a.y, {0,1,0});
    return glm::mat3(glm::rotate(m, -a.x, {1,0,0}));
}
struct ItemBonePose {
    glm::vec3 turn{}, shift{};
    float scale{1.f};
};

// The actor variables are read before the model draw. This is the unanimated
// first-person model frame, recovered from the player pass on Windows.
inline glm::mat3 firstPersonFrame() {
    auto pitch = glm::rotate(glm::mat4{1}, glm::radians(5.f), {1,0,0});
    return glm::mat3(glm::scale(pitch, {-1, -1, 1}));
}

// Frame the two hands together. The second wrist must receive the same
// camera correction as the first, even when the sword crosses the screen.
inline Hand frameSupport(Hand const& raw, Hand const& framed, Hand const& off) {
    constexpr glm::vec4 wrist{-.675f,-.55f,.96f,1.f};
    auto delta = glm::vec3(framed.arm * wrist - raw.arm * wrist);
    auto shift = glm::translate(glm::mat4{1}, delta);
    return {shift * off.arm, shift * off.item, off.itemVisible};
}

inline glm::mat4 alignSupport(glm::mat4 const& off, glm::mat3 player = firstPersonFrame(),
                              glm::vec3 origin = {0.f, -.206f, -.018f}) {
    // Rest position of the centre of the palm, in player-model pixels.
    // Reflect Y on both sides of the authored rotation for model axes.
    static auto const palm = glm::vec3{-8.5f,12,12} +
        glm::vec3{1,-1,1} * (boneBasis({95,48,-115}) * glm::vec3{1,-8,0});
    auto actual = origin + player * palm * .05859375f;
    return glm::translate(off, glm::vec3{.675f,-.55f,.96f} - actual);
}

// Native extruded sprites use pixel coordinates from the upper-left
// corner, while the block renderer uses a centred unit cube.
inline glm::mat4 supportProp(Hand const& off, bool block) {
    auto grip = glm::translate(off.item, {.675f,-.55f,.96f});
    if (block) return glm::scale(grip, {-.31f,-.31f,.31f});
    constexpr float pixel = .24f / 16.f;
    return glm::translate(glm::scale(grip, {-pixel,-pixel,pixel}), {-8.f,8.f,0.f});
}

inline glm::vec3 boneAngles(glm::mat3 const& r) {
    float horizontal = std::hypot(r[0][0], r[0][1]);
    bool locked = horizontal < 1.e-6f;
    float roll = locked ? std::atan2(-r[1][0], r[1][1]) : std::atan2(r[0][1], r[0][0]);
    return glm::degrees(glm::vec3{locked ? 0.f : -std::atan2(r[1][2], r[2][2]),
                                  std::atan2(-r[0][2], horizontal), -roll});
}

// Both sleeves inherit the main arm transform on the player draw. Undo it
// at the shoulder pivot and in the local axes of the rigid support sleeve.
// The pack takes an absolute position and a rotation offset from its rest pose.
inline ItemBonePose supportBonePose(glm::mat4 const& main, glm::mat4 const& off,
                                    glm::mat3 player = firstPersonFrame(),
                                    glm::vec3 origin = {0.f, -.206f, -.018f}) {
    constexpr float unit = .05859375f;
    constexpr glm::vec3 pivot{5.f, 2.f, 0.f};
    constexpr glm::vec3 position{-13.5f, -10.f, 12.f};
    constexpr glm::vec3 rest{95.f, 48.f, -115.f};
    static auto const bind = boneBasis(rest);
    auto const local = pivot + position * glm::vec3{1.f, -1.f, 1.f};
    auto const shoulder = glm::vec4(origin + player * local * unit, 1.f);
    player[1] = -player[1]; // Animation Y is up. Player-joint Y is down.
    auto const parent = glm::transpose(glm::mat3(main) * player);
    auto const delta = parent * glm::vec3(off * shoulder - main * shoulder);
    auto const rotation = parent * glm::mat3(off) * player * bind;
    return {boneAngles(rotation) - rest, position + delta / unit};
}

inline ItemBonePose itemBonePose(Hand const& pose, glm::mat3 player = firstPersonFrame()) {
    // Bedrock stores player joints with Y down. The animation's bone axes
    // have Y up, so cross that boundary once before the view transform.
    constexpr float unit = .05859375f;
    static auto const joint = glm::mat3(glm::scale(glm::mat4{1}, {1,-1,1})) * boneBasis({95,-45,115});
    auto const basis = player * joint;
    // Classic inspections stretch the arm briefly. Its transpose is only
    // the inverse when all three axes have unit scale.
    auto const parent = glm::mat3(pose.arm) * basis;
    if (std::abs(glm::determinant(parent)) < 1.e-6f) return {};
    auto const armInverse = glm::inverse(parent);
    auto const r = armInverse * glm::mat3(pose.item) * basis;
    constexpr glm::vec4 wrist{-.675f, -.55f, .96f, 1.f};
    auto const delta = glm::vec3(pose.item * wrist - pose.arm * wrist);
    auto const shift = armInverse * delta / unit;
    return {boneAngles(r), shift};
}

inline glm::vec3 itemBoneRotation(Hand const& pose) {
    return itemBonePose(pose).turn;
}

// The empty-hand animation offsets the sprite socket in front of the
// wrist. Keep the hilt centred on the palm when the socket rotates.
inline ItemBonePose mountedPose(Hand const& pose, bool tool, glm::mat3 player = firstPersonFrame(),
                                float itemScale = 1.f) {
    auto result = itemBonePose(pose, player);
    result.scale = itemScale;
    if (tool) {
        constexpr glm::vec3 palmFromSocket{-.35f,-1.75f,1.45f};
        result.shift += palmFromSocket - boneBasis(result.turn) * palmFromSocket * itemScale;
    }
    return result;
}
} // namespace punchy::clips
