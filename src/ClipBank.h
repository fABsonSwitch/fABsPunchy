#pragma once
#include "ClipCurve.h"
#include <array>
#include <filesystem>
#include <map>
#include <string>
#include <vector>
#include <glm/gtc/matrix_transform.hpp>

namespace punchy::clips {
enum Bone : unsigned { Camera, RightArm, LeftArm, RightGrip, LeftGrip, Count };
struct Channels {
    std::vector<curve::Key> position, rotation, scale;
    glm::mat4 local(float time, glm::vec3 pivot, glm::vec3 rest = glm::vec3(0)) const;
};
struct Clip {
    float length{}, speed{1};
    bool loop{}, v2{}, renderable{true};
    std::array<Channels, Count> tracks;
    float time(float elapsed) const noexcept;
};
struct Side {
    glm::vec3 shoulder{}, wrist{}, rest{};
};
struct Rig {
    glm::vec3 camera{};
    std::array<Side, 2> sides{};
};
struct Hand {
    glm::mat4 arm{1}, item{1};
};
struct Bank {
    Rig rig;
    std::map<std::string, Clip, std::less<>> clips;
    std::size_t keys{};
    static Bank read(std::filesystem::path const& root);
    // Delta from the bind pose in model pixels. No live matrix is inverted.
    Hand sample(Clip const& clip, float time, bool left) const;
};
} // namespace punchy::clips
