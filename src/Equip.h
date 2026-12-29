#pragma once
#include "ClipBank.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <glm/gtc/quaternion.hpp>

namespace punchy {
// The selected slot and the stack in the first-person pass can disagree
// for several ticks. Never raise a stale stack or edit either inventory.
struct Equip {
    enum Phase { Idle, Lower, Raise };
    Phase phase{Idle};
    using Token=std::int64_t;
    // Preserve signed block IDs. Only an explicitly empty hand gets -1.
    template<class Stack> static Token token(Stack const& stack) {
        if(stack.isNull())return -1;
        auto aux=stack.isDamageableItem()?0:std::uint16_t(stack.getAuxValue());
        return std::uint16_t(stack.getId()) | (Token(aux)<<16);
    }
    int slot{-1}, changed{-1};
    Token previous{-1}, target{-1};
    double origin{};
    float boost{1};
    bool direct{};

    // Absorb only the result of an action that owns this hand. A pending
    // hotbar change on the other hand must survive until use ends.
    void observe(int next,Token shown,Token held) {
        *this={};
        slot=next;
        previous=shown;
        target=held;
    }

    float update(int tick, float partial, int next, Token drawn, Token selected, float rate,
                 bool active, float outSpeed, float inSpeed, float outLength, float inLength,
                 bool exchange=false, bool skipLower=false) {
        if (!active || tick < 0 || next < 0 || !(partial >= 0 && partial <= 1) ||
            !(rate > 0 && std::isfinite(rate)) || !(outSpeed > 0 && inSpeed > 0) ||
            !(outLength > .05f && inLength > 0)) {
            *this = {};
            return 0;
        }
        double now = double(tick) + partial;
        if (slot < 0 || now < origin) {
            *this = {};
            slot = next;
            target = selected;
        } else if (target==-1 && selected==-1 && drawn==-1) {
            slot=next;
        } else if (slot != next || target != selected) {
            target = selected;
            bool rapid = changed >= 0 && tick - changed <= 5;
            changed = tick;
            slot = next;
            direct = skipLower || (phase == Lower && (rapid || exchange));
            if (phase == Lower) {
                // Wait for the actual incoming stack even on a direct
                // raise. Never bring a stale item back up during scrolling.
                origin = now - (now - origin) * boost / 2.6;
                boost = 2.6f;
            } else {
                phase = Lower;
                origin = now;
                boost = rapid ? 2.6f : 1.f;
            }
        }
        if (phase == Lower) {
            float t = .0417f + float((now-origin) * .05) * rate * outSpeed * boost;
            // A stale renderer must never keep the hand down indefinitely.
            if (drawn != selected && tick-changed > 12) {
                *this={};
                return 0;
            }
            // When Bedrock changes both inputs in one frame there is no old
            // stack to draw. Still start with the outgoing motion.
            if (drawn != selected ||
                (!direct && (drawn == previous || tick == changed) && t < outLength - .05f)) {
                previous = drawn;
                return std::min(t, outLength);
            }
            phase = Raise;
            origin = now;
        }
        previous = drawn;
        if (phase == Raise) {
            float t = float((now-origin) * .05) * rate * inSpeed;
            if (t < inLength) return t;
            phase = Idle;
        }
        return 0;
    }
};

// The clips are arm and grip deltas in the exported Y-up rig. Reflect
// depth once and rotate the native item around the actual palm contact.
inline clips::Hand equipFrame(clips::Hand const& raw, glm::vec3 palm) {
    static auto const basis = glm::translate(
        glm::scale(glm::mat4{1},glm::vec3{1,1,-1}/16.f),{0,-28,0});
    static auto const inverse = glm::inverse(basis);
    auto arm = basis * raw.arm * inverse;
    auto item = basis * raw.item * inverse;
    auto contact = glm::vec4(palm,1);
    item[3] += arm*contact - item*contact;
    return {arm,item};
}
// Preserve the offset from the previous frame to the first sample of
// the new clip. Fade the offset, leaving the new clip's motion intact.
// Only the arms are inverted. An incoming spear's grip has zero scale.
struct EquipBlend {
    clips::Hand last{},source{},first{};
    float start{};
    bool valid{},active{};
    void remember(clips::Hand const& pose) {
        last=pose;
        valid=true;
        active=false;
    }
    static float remaining(float start,float t,float length) {
        float u=1.f-std::clamp(1.7f*(t-start)/std::max(.0001f,length-start),0.f,1.f);
        return u*u*u;
    }
    struct Part {
        glm::vec3 scale;
        glm::quat rotation;
        glm::vec3 point;
        Part(glm::mat4 const& m,glm::vec3 center):
            scale{glm::length(m[0]),glm::length(m[1]),glm::length(m[2])},
            rotation{1,0,0,0},point{m*glm::vec4(center,1)} {
            if(glm::all(glm::greaterThan(scale,glm::vec3{.00001f}))) {
                auto axes=glm::mat3(m);
                for(int k=0;k<3;++k)axes[k]/=scale[k];
                rotation=glm::normalize(glm::quat_cast(axes));
            }
        }
    };
    static glm::mat4 offset(glm::mat4 const& previous,glm::mat4 const& initial,glm::mat4 const& current,
                            glm::vec3 pivot,float weight) {
        Part a(previous,pivot),b(initial,pivot),c(current,pivot);
        auto delta=a.rotation*glm::conjugate(b.rotation);
        auto rotation=glm::slerp(glm::quat{1,0,0,0},delta,weight)*c.rotation;
        auto size=glm::max(glm::vec3{0},c.scale+weight*(a.scale-b.scale));
        auto m=glm::scale(glm::mat4_cast(glm::normalize(rotation)),size);
        m[3]+=glm::vec4(c.point+weight*(a.point-b.point),0)-m*glm::vec4(pivot,0);
        return m;
    }
    clips::Hand sample(clips::Hand pose,clips::Clip const& clip,float t,bool changed,
                       glm::vec3 shoulder,glm::vec3 palm) {
        if(changed) {
            active=false;
            if(valid)for(auto const& cue:clip.cues) {
                if(cue.kind!=clips::Cue::Timeline || cue.time>t ||
                   cue.value.find("blend_from_current_origin;")==std::string::npos)continue;
                source=last;
                first=pose;
                start=t;
                active=true;
                break;
            }
        }
        if(active) {
            auto weight=remaining(start,t,clip.length);
            if(weight<=0)active=false;
            else if(weight>=1)pose=source;
            else {
                auto arm=offset(source.arm,first.arm,pose.arm,shoulder,weight);
                auto grip=offset(glm::inverse(source.arm)*source.item,
                                 glm::inverse(first.arm)*first.item,
                                 glm::inverse(pose.arm)*pose.item,palm,weight);
                pose={arm,arm*grip};
            }
        }
        last=pose;
        valid=true;
        return pose;
    }
};

} // namespace punchy
