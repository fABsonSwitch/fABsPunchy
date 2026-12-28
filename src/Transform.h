#pragma once

#include "Motion.h"
#include <glm/gtc/matrix_transform.hpp>

namespace punchy {

// The arm mesh and separately drawn items rotate around the same point.
// Nested geometry already inherits the parent's matrix. The stack scope
// restores the previous matrix even when a nested draw exits early.
template <typename Stack, typename Draw>
void drawWithMotion(Stack& stack, Pose const& p, bool& applied, Draw draw) {
    if (applied || stack.stack->empty() || p == Pose{}) return draw();
    auto scope = stack.push(false);
    auto& matrix = *stack.getTop()._m;
    constexpr glm::vec3 wrist{.38f, -.36f, -.56f};
    auto transform = glm::translate(glm::mat4{1.f}, wrist + glm::vec3{p.x, p.y, p.z});
    transform = glm::rotate(transform, glm::radians(p.roll), {0.f, 0.f, 1.f});
    transform = glm::rotate(transform, glm::radians(p.yaw), {0.f, 1.f, 0.f});
    transform = glm::rotate(transform, glm::radians(p.pitch), {1.f, 0.f, 0.f});
    matrix = glm::translate(transform, -wrist) * matrix;
    struct Reset {
        bool& applied;
        ~Reset() { applied = false; }
    } reset{applied};
    applied = true;
    draw();
}
} // namespace punchy
