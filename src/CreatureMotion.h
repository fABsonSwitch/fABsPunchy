#pragma once
#include "HeldModels.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <numbers>
#include <optional>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

namespace punchy::models::creature {
struct Spring {
    float value{}, speed{};
    static int sign(float x) noexcept {return (x>0)-(x<0);}
    float step(float target,float stiffness,float damping,float limit) noexcept {
        speed=std::clamp(speed+(target-value)*stiffness,-limit,limit)*damping;
        value+=speed;
        float diff=target-value;
        if (sign(speed)!=sign(diff)) speed*=.25f;
        if (std::abs(diff)<.001f && std::abs(speed)<.001f) {
            value=target;
            speed=0;
        }
        return value;
    }
};

struct Pose {
    float roll{}, lift{};
};

struct Motion {
    Spring roll{}, lift{};
    float lastYaw=std::numeric_limits<float>::quiet_NaN();
    bool grounded=true;
    float landing{};
    Pose current{};
    Pose step(float yaw,float vy,bool ground,float dt) noexcept {
        if (!(dt>0) || !std::isfinite(yaw) || !std::isfinite(vy)) return current;
        if (std::isnan(lastYaw)) lastYaw=yaw;
        float delta=std::fmod(yaw-lastYaw,360.f);
        if (delta>=180.f) delta-=360.f;
        if (delta< -180.f) delta+=360.f;
        lastYaw=yaw;
        float target=float(-delta*(std::numbers::pi/180.0))*.7f;
        float fall=vy<-.05f ? std::clamp(-vy*.6f,0.f,.28f) : 0.f;
        if (ground && !grounded) landing=.2f;
        grounded=ground;
        auto tilt=roll.step(target,.18f,.75f,.18f)*1.4f;
        landing=std::max(0.f,landing-std::min(dt,.1f));
        auto limit=landing>0 && fall==0 ? .06f : .12f;
        current={tilt,lift.step(fall,limit,.8f,limit)+std::abs(tilt)*.15f};
        return current;
    }
};

// The viewer drives both first- and third-person displays. Repeated passes
// within one frame share a sample, even if multiple actors hold the same item.
struct Frame {
    Motion motion{};
    std::uint64_t owner{};
    int tick{};
    float alpha{};
    double stamp{};
    Pose sample(std::uint64_t viewer,int frame,float partial,double now,
                float yaw,float vy,bool ground) noexcept {
        if (stamp==0 || viewer!=owner || frame<tick || now<stamp) {
            motion={};
            owner=viewer;
            stamp=now-.1;
        } else if (frame==tick && partial==alpha) {
            return motion.current;
        }
        tick=frame;
        alpha=partial;
        float dt=float(now-stamp);
        stamp=now;
        return motion.step(yaw,vy,ground,dt);
    }
};

using Display=std::array<float,12>;
struct Layer {
    std::string_view texture;
    Display right;
};
inline constexpr Layer layers[]{
#include "CreatureLayers.inl"
};

inline std::optional<glm::mat4> layerMotion(Hand hand,std::string_view texture,Display const& local,Pose pose) {
    if (hand==Hand::None || (pose.roll==0 && pose.lift==0)) return {};
    for (auto const& layer:layers) {
        if (layer.texture!=texture) continue;
        auto const& a=hand==Hand::ThirdRight ? layer.right : local;
        glm::mat4 display({a[0],a[1],a[2],0},{a[3],a[4],a[5],0},
                          {a[6],a[7],a[8],0},{a[9],a[10],a[11],1});
        if (!(std::abs(glm::determinant(display))>1.e-6f)) return {};
        // Mesh positions are already in display pixels. Apply the extracted
        // creature layer's translation and roll in its original model space.
        return glm::rotate(glm::translate(display,{0,pose.lift,0}),
                           hand==Hand::Left ? -pose.roll : pose.roll,{0,0,1})*glm::inverse(display);
    }
    return {};
}

inline Quad move(Quad q,glm::mat4 const& transform) noexcept {
    for (auto& v:q) {
        auto p=transform*glm::vec4(v.x,v.y,v.z,1.f);
        v.x=p.x;
        v.y=p.y;
        v.z=p.z;
    }
    return q;
}
} // namespace punchy::models::creature
