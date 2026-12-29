#pragma once
#include "ArmFrame.h"
#include "Equip.h"
#include <optional>
#include <algorithm>
#include <cmath>

namespace punchy {
// The elytra movement layer uses actual 3D speed in blocks per tick. This is
// independent of the vertical fall pose and acts in the bound shoulder basis.
struct FlightMotion {
    struct Input {
        float speed{};
        bool gliding{}, grounded{}, wet{}, swimming{}, swimTrack{}, suppressWalkSway{}, disabled{};
        bool wings{},flying{},offChanging{};
        float vertical{};
    };
    float blend{};
    bool bare{};
    int contactTick{-1};
    double landing{-1};
    EquipBlend support{};
    void hide() {
        bare=false;
        contactTick=-1;
        landing=-1;
        support.valid=support.active=false;
    }
    // PunchyArmRenderer keeps a revealed empty hand through a midair
    // slowdown. Only a real landing asks for an offhand hand_out.
    std::optional<clips::Hand> emptyArm(clips::Bank const& bank,int tick,float partial,
                                        Input const& in,bool occupied,bool busy) {
        bool active=in.gliding && !in.grounded && !in.wet && !in.swimming &&
                    std::isfinite(in.speed) && in.speed>=.55f;
        if (occupied || in.offChanging || in.suppressWalkSway || in.disabled ||
            in.wet || in.swimming || in.swimTrack || (!active && !in.wings)) {
            hide();
            return {};
        }
        if (active) { bare=true; contactTick=-1; landing=-1; }
        if (!bare) return {};
        if (!in.grounded) {
            if (landing>=0 || contactTick>=0) { hide(); return {}; }
            if (busy) return {};
            auto delta=travel(tick,in,true);
            support.remember({delta,delta});
            return support.last;
        }
        if (in.flying || busy || !support.valid || !std::isfinite(in.vertical) || in.vertical>0) {
            hide();
            return {};
        }
        // Bedrock may still report gliding on the first solid contact tick.
        // Keep the last pose until Java's grounded, no-flight gate opens.
        if (in.gliding) {
            if (contactTick<0) contactTick=tick;
            if (contactTick==tick && landing<0) return support.last;
            hide();
            return {};
        }
        contactTick=-1;
        auto it=bank.clips.find("hand_out");
        if (it==bank.clips.end()) { hide(); return {}; }
        auto const& clip=it->second;
        double now=double(tick)+partial;
        bool first=landing<0;
        if (first) landing=now;
        // First non-neutral key and end threshold from the 3.2d equip controller.
        float t=.0417f+float((now-landing)*.05)*clip.speed;
        if (!clip.renderable || !(clip.speed>0 && now>=landing && t<clip.length-.05f)) {
            hide();
            return {};
        }
        auto const& shoulder=armFrame(true);
        auto palm=glm::vec3(shoulder*glm::vec4{1,8,0,1});
        auto pose=equipFrame(bank.sample(clip,t,true),palm);
        return support.sample(pose,clip,t,first,glm::vec3(shoulder[3]),palm);
    }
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
    float poseAmount() const {
        if (blend<=.001f) return 0;
        float u=std::clamp(blend*1.12f,0.f,1.f)-1.f;
        return std::clamp(1.f+2.9f*u*u*u+1.9f*u*u,0.f,1.f);
    }
    glm::mat4 local(int tick,Input const& in,bool left) const {
        float amount=poseAmount();
        if (!(amount>0)) return glm::mat4{1};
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
