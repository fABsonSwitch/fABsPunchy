#pragma once
#include "Motion.h"
#include <glm/gtc/matrix_transform.hpp>

namespace punchy {
// Offset between the local player pass and the first-person camera on
// Bedrock 26.60. Apply it to the arm and held geometry together.
inline glm::mat4 const& cameraOrigin() {
    static auto const offset = glm::translate(glm::mat4{1},{-.018f,-.030f,0.f});
    return offset;
}

// The renderer submits first-person geometry in world axes. Remove the
// active view rotation, retaining Bedrock's right (-X) and forward (+Z).
// Never add the world position to this camera-relative draw.
inline glm::mat4 armToWorld(glm::mat4 const& view) {
    auto basis = glm::mat3(view);
    auto determinant = glm::determinant(basis);
    if (!std::isfinite(determinant) || std::abs(determinant) < 1.e-7f) return cameraOrigin();
    auto inverse = glm::mat4(glm::inverse(basis));
    return glm::scale(inverse,{-1.f,1.f,-1.f}) * cameraOrigin();
}

// Punchy 3.2d's shoulder in camera space, including the model root.
// Inputs below the shoulder are in model pixels, with Y down and Z back.
inline glm::mat4 const& armFrame(bool left = false) {
    static auto const make = [](float side) {
        auto m = glm::scale(glm::mat4{1}, glm::vec3{1,-1,-1}/16.f);
        m = glm::translate(m, {-11.f*side,11.4f,-7.f});
        m = glm::rotate(m,glm::radians(-8.56324f*side),{0,0,1});
        m = glm::rotate(m,glm::radians(-6.46188f*side),{0,1,0});
        return glm::rotate(m,glm::radians(-100.03983f),{1,0,0});
    };
    static auto const rightFrame = make(1), leftFrame = make(-1);
    return left ? leftFrame : rightFrame;
}

// PunchyArmRenderer.applyArmOffsetsBase translates in parent pixels,
// then applies the emptyHand profile in the animated shoulder axes.
// Keep this out of armFrame: a shovel and an empty hand have different binds.
inline glm::mat4 emptyArmTravel(glm::mat4 const& travel, float weight, bool left=false) {
    if (!(weight > 0.f)) return travel;
    weight = std::min(weight,1.f);
    static auto const rightInverse = glm::inverse(armFrame());
    static auto const leftInverse = glm::inverse(armFrame(true));
    float side = left ? -1.f : 1.f;
    auto arm = travel * armFrame(left);
    arm[3] += glm::vec4{-.02000001f*side,-.18f,.2f,0.f} * weight;
    arm = glm::rotate(arm,glm::radians(-76.f*weight*side),{0,1,0});
    arm = glm::rotate(arm,glm::radians(36.f*weight*side),{0,0,1});
    return arm * (left ? leftInverse : rightInverse);
}

// Cancel the pack's empty-hand transform once, keeping the player's
// geometry, skin and sleeve. The item and the skin then share one frame.
inline glm::mat4 const& armModelFrame() {
    static auto const frame = [] {
        auto bind = glm::translate(glm::mat4{1},{8.5f,12.f,12.f});
        bind = glm::rotate(bind,glm::radians(115.f),{0,0,1});
        bind = glm::rotate(bind,glm::radians(-45.f),{0,1,0});
        bind = glm::rotate(bind,glm::radians(95.f),{1,0,0});
        return armFrame() * glm::inverse(bind);
    }();
    return frame;
}

inline glm::mat4 armTravel(Pose const& p, float lateral, float forward, bool left) {
    if (p == Pose{} && lateral == 0 && forward == 0) return glm::mat4{1};
    static auto const rightInverse = glm::inverse(armFrame());
    static auto const leftInverse = glm::inverse(armFrame(true));
    auto m = glm::translate(armFrame(left),{lateral,forward,0});
    m = glm::rotate(m,p.pitch,{1,0,0});
    m = glm::rotate(m,p.yaw,{0,1,0});
    m = glm::rotate(m,p.roll,{0,0,1});
    return glm::translate(m,{p.x,p.y,p.z}) * (left ? leftInverse : rightInverse);
}
} // namespace punchy
