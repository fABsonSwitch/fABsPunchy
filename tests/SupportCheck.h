#pragma once
#include "ClipView.h"

namespace support_test {
// Reconstruct a player bone in model space with Y down. The rest angles
// and position here are those read by the pack's leftarm animation.
inline glm::mat3 playerBone(glm::vec3 degrees) {
    auto a = glm::radians(degrees);
    auto rotation = glm::rotate(glm::mat4{1}, a.z, {0,0,1});
    rotation = glm::rotate(rotation, a.y, {0,1,0});
    return glm::mat3(glm::rotate(rotation, a.x, {1,0,0}));
}

inline bool follows(glm::mat4 const& main, glm::mat4 const& off,
                    glm::mat3 player = punchy::clips::firstPersonFrame(),
                    glm::vec3 origin = {0.f, -.206f, -.018f}) {
    using namespace punchy::clips;
    constexpr glm::vec3 rest{95.f,48.f,-115.f};
    constexpr glm::vec3 position{-13.5f,-10.f,12.f};
    auto const sleeve = supportBonePose(main, off, player, origin);
    auto point = [&](glm::vec3 shift, glm::vec3 angles, glm::vec3 local) {
        auto offset = glm::vec3{5.f,2.f,0.f} + glm::vec3{shift.x,-shift.y,shift.z};
        auto model = offset + playerBone(angles) * local;
        return glm::vec4(origin + player * model * .05859375f, 1.f);
    };
    // The pivot, wrist and two corners detect both swing and axial roll.
    for (glm::vec3 local : {glm::vec3{0.f}, glm::vec3{1,8,0}, glm::vec3{-1,10,2}, glm::vec3{3,0,-2}}) {
        auto expected = off * point(position, rest, local);
        auto actual = main * point(sleeve.shift, rest + sleeve.turn, local);
        if (!(glm::length(actual - expected) < .00001f)) return false;
    }
    return true;
}
} // namespace support_test
