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
} // namespace punchy::clips
