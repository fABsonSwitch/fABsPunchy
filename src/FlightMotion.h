#pragma once
#include "ArmFrame.h"
#include <algorithm>
#include <cmath>

namespace punchy {
// The elytra movement layer uses actual 3D speed in blocks per tick. This is
// independent of the vertical fall pose and acts in the bound shoulder basis.
struct FlightMotion {
    struct Input {
        float speed{};
        bool gliding{}, grounded{}, wet{}, swimming{}, swimTrack{}, suppressWalkSway{}, disabled{};
    };
    float blend{};
    static float speedFactor(Input const& in) {
        if (!std::isfinite(in.speed)) return 0;
        return std::clamp(in.gliding ? (in.speed-.55f)/1.2f : (in.speed-.16f)/.69000006f,0.f,1.f);
    }
    static float target(Input const& in) {
        if (!in.gliding || in.grounded || in.wet || in.swimming || in.swimTrack ||
            in.suppressWalkSway || in.disabled) return 0;
        return speedFactor(in);
    }
    void step(float dt,Input const& in) {
        if (!(dt>0 && std::isfinite(dt))) return;
        auto wanted=target(in);
        blend=std::clamp(blend+(wanted-blend)*(dt/(wanted>blend?.52f:.24f)),0.f,1.f);
    }
    glm::mat4 local(int tick,Input const& in,bool left) const {
        if (blend<=.001f) return glm::mat4{1};
        float u=std::clamp(blend*1.12f,0.f,1.f)-1.f;
        float amount=std::clamp(1.f+2.9f*u*u*u+1.9f*u*u,0.f,1.f);
        float speed=speedFactor(in);
        float smooth=speed*speed*(3.f-2.f*speed);
        float wave=amount*smooth*smooth*smooth;
        float phase=float(tick)*1.15f;
        float side=left ? -1.f : 1.f;
        auto frame=glm::rotate(glm::mat4{1},glm::radians(-35.f)*side*amount,{0,1,0});
        return glm::translate(frame,{std::sin(phase)*.12f*side*wave,5.8f*amount,
                              -.55f*amount+std::sin(phase*.25f+.6f)*.012f*wave});
    }
    glm::mat4 travel(int tick,Input const& in,bool left) const {
        if (blend<=.001f) return glm::mat4{1};
        auto const& bind=armFrame(left);
        return bind*local(tick,in,left)*glm::inverse(bind);
    }
};
} // namespace punchy
