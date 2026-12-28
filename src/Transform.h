#pragma once

#include "Motion.h"
#include <glm/gtc/matrix_transform.hpp>

namespace punchy {

inline glm::mat4 wristMatrix(Pose const& p, bool left = false) {
    // The first-person matrix is mirrored along X and looks along positive Z.
    // Convert the complete local pose, including the wrist pivot, together.
    glm::vec3 const wrist{left ? .675f : -.675f, -.55f, .96f};
    auto transform = glm::translate(glm::mat4{1.f}, wrist + glm::vec3{-p.x, p.y, -p.z});
    transform = glm::rotate(transform, glm::radians(-p.roll), {0.f, 0.f, 1.f});
    transform = glm::rotate(transform, glm::radians(p.yaw), {0.f, 1.f, 0.f});
    transform = glm::rotate(transform, glm::radians(-p.pitch), {1.f, 0.f, 0.f});
    return glm::translate(transform, -wrist);
}

// Both arms share the player matrix. Anchor the free shoulder below
// the view while the weapon turns around the opposite wrist.
inline glm::vec3 supportOffset(Pose const& p, float brace) {
    auto local = glm::inverse(wristMatrix(p)) *
        glm::vec4{.38f - .20f * brace, -1.48f + .57f * brace, .70f, 1.f};
    constexpr float unit = .05859375f;
    return {-local.x / unit - 5.f, 2.f + (local.y + .205f) / unit, local.z / unit};
}

// The arm mesh and separately drawn items rotate around the same point.
// Nested geometry already inherits the parent's matrix. The stack scope
// restores the previous matrix even when a nested draw exits early.
template <typename Stack, typename Draw>
void drawWithMatrix(Stack& stack, glm::mat4 const& delta, bool& applied, Draw draw) {
    if (applied || stack.stack->empty()) return draw();
    auto scope = stack.push(false);
    auto& matrix = *stack.getTop()._m;
    matrix = delta * matrix;
    struct Reset {
        bool& applied;
        ~Reset() { applied = false; }
    } reset{applied};
    applied = true;
    draw();
}
template <typename Stack, typename Draw>
void drawWithMotion(Stack& stack, Pose const& p, bool& applied, Draw draw, bool left = false) {
    if (p == Pose{}) return draw();
    drawWithMatrix(stack, wristMatrix(p, left), applied, draw);
}
} // namespace punchy
