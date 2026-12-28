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
    return {view * pose.arm * inverse, view * pose.item * inverse};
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
    return {anchorSleeve(shift * pose.arm), shift * pose.item};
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
};

// The actor variables are read before the model draw. This is the unanimated
// first-person model frame, recovered from the player pass on Windows.
inline glm::mat3 firstPersonFrame() {
    auto pitch = glm::rotate(glm::mat4{1}, glm::radians(5.f), {1,0,0});
    return glm::mat3(glm::scale(pitch, {-1, -1, 1}));
}

// Bedrock applies the main arm matrix to the whole player draw. Undo
// that motion before positioning the left sleeve in player coordinates.
inline glm::vec3 supportShoulder(glm::mat4 const& main, glm::mat4 const& off) {
    constexpr float unit = .05859375f;
    constexpr glm::vec4 wrist{.675f, -.55f, .96f, 1.f};
    auto const frame = firstPersonFrame();
    auto const local = glm::inverse(main) * off * wrist;
    auto const delta = glm::transpose(frame) * glm::vec3(local - wrist) / unit;
    return glm::vec3{-13.5f, -10.f, 12.f} + delta * glm::vec3{1.f,-1.f,1.f};
}

inline ItemBonePose itemBonePose(Hand const& pose, glm::mat3 player = firstPersonFrame()) {
    // Bedrock stores player joints with Y down. The animation's bone axes
    // have Y up, so cross that boundary once before the view transform.
    constexpr float unit = .05859375f;
    static auto const joint = glm::mat3(glm::scale(glm::mat4{1}, {1,-1,1})) * boneBasis({95,-45,115});
    auto const basis = player * joint;
    auto const armInverse = glm::transpose(glm::mat3(pose.arm) * basis);
    auto const r = armInverse * glm::mat3(pose.item) * basis;
    constexpr glm::vec4 wrist{-.675f, -.55f, .96f, 1.f};
    auto const delta = glm::vec3(pose.item * wrist - pose.arm * wrist);
    auto const shift = armInverse * delta / unit;
    float horizontal = std::hypot(r[0][0], r[0][1]);
    bool locked = horizontal < 1.e-6f;
    float roll = locked ? std::atan2(-r[1][0], r[1][1]) : std::atan2(r[0][1], r[0][0]);
    auto turn = glm::degrees(glm::vec3{locked ? 0.f : -std::atan2(r[1][2], r[2][2]),
                                  std::atan2(-r[0][2], horizontal), -roll});
    return {turn, shift};
}

inline glm::vec3 itemBoneRotation(Hand const& pose) {
    return itemBonePose(pose).turn;
}
} // namespace punchy::clips
