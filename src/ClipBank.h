#pragma once
#include "ClipCurve.h"
#include <array>
#include <cstdint>
#include <filesystem>
#include <map>
#include <string>
#include <string_view>
#include <vector>
#include <glm/gtc/matrix_transform.hpp>

namespace punchy::clips {
enum Bone : unsigned { Camera, RightArm, LeftArm, RightGrip, LeftGrip, Count };
struct Channels {
    std::vector<curve::Key> position, rotation, scale;
    glm::mat4 local(float time, glm::vec3 pivot, glm::vec3 rest = glm::vec3(0)) const;
};
struct Cue {
    float time{};
    enum Kind { Timeline, Sound } kind{};
    std::string value;
};
struct Clip {
    float length{}, speed{1};
    bool loop{}, v2{}, renderable{true}, holdLast{}, offscreenGrip{};
    std::vector<Cue> cues;
    std::array<Channels, Count> tracks;
    bool potionSource{}, legacyXYZ{};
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
    bool itemVisible{true};
};
struct Bank;
// Limit optional animation choices to the current first-person draw.
// Other threads, pointer owners and stock-only calls use the original bank.
struct MixLookup {
    inline static thread_local MixLookup const* active{};
    Bank const* bank{};
    virtual Clip const* trigger(std::uint32_t,bool) const { return nullptr; }
    virtual Clip const* lookup(std::string_view,std::string_view,bool) const=0;
protected:
    ~MixLookup()=default;
};
struct Bank {
    Rig rig;
    std::map<std::string, Clip, std::less<>> clips;
    std::map<std::string, Clip, std::less<>> eventsOnly;
    std::size_t keys{};
    static Bank read(std::filesystem::path const& root);
    Clip const* pick(std::string_view name,std::string_view type={},bool off=false) const {
        auto mix=MixLookup::active;
        if (mix && mix->bank==this)
            if (auto clip=mix->lookup(name,type,off)) return clip;
        auto found=clips.find(name);
        return found==clips.end()?nullptr:&found->second;
    }
    // Delta from the bind pose in model pixels. No live matrix is inverted.
    Hand sample(Clip const& clip, float time, bool left) const;
};
} // namespace punchy::clips
