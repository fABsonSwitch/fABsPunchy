#pragma once
#include "Traversal.h"
#include "Ownership.h"
#include <string_view>

namespace punchy::potions {
using Name = std::string_view;
constexpr Name drink(Name id, bool left) {
    if (id=="minecraft:potion" || id=="minecraft:ominous_bottle")
        return left ? "use_drink_left" : "use_drink_right";
    if (id=="minecraft:honey_bottle") return left ? "drink_honey_left" : "drink_honey_right";
    return {};
}
constexpr Name throwing(Name id, bool left) {
    if (id=="minecraft:experience_bottle" || id=="minecraft:splash_potion" || id=="minecraft:lingering_potion")
        return left ? "throw_potions_left" : "throw_potions_right";
    return {};
}
constexpr Name equip(Name id,bool left) {
    if (id=="minecraft:splash_potion")
        return left ? "throwing_pose_splash_potion_left" : "throwing_pose_splash_potion_right";
    if (id=="minecraft:lingering_potion")
        return left ? "throwing_pose_lingering_potion_left" : "throwing_pose_lingering_potion_right";
    if (id=="minecraft:experience_bottle")
        return left ? "throwing_pose_experience_bottle_left" : "throwing_pose_experience_bottle_right";
    return {};
}
inline float speed(float rate) { return std::clamp(rate,.01f/5.5f,7.f/5.5f); }
template<class Stack>
bool readySource(Stack const& drawn,Stack const& held,Stack const& other,bool left) {
    return !drawn.isNull() && !held.isNull() && (left || other.isNull()) &&
           drawn.sameItemAndAuxAndBlockData(held) && drawn.hasSameUserData(held);
}
// Ordinary J3DS has the same IDs but only five remaining-time stages.
// Check the actual hand bank, including the corresponding bottle mesh.
template <class Library> bool matched(Library const& bank, Name id) {
    if (!bank.contains(id)) return false;
    if (id=="minecraft:honey_bottle") return bank.contains("minecraft:honey_bottle#drink_honey_19");
    if (id=="minecraft:ominous_bottle") return bank.contains("minecraft:ominous_bottle#omin_drink_19");
    return (id=="minecraft:potion" || !throwing(id,false).empty()) &&
           bank.contains("minecraft:potion#drink_19");
}

inline clips::Clip const* find(clips::Bank const& bank, Name name) {
    if (name.empty()) return nullptr;
    auto i = bank.clips.find(name);
    if (i==bank.clips.end()) return nullptr;
    auto const& c = i->second;
    return c.potionSource && c.renderable && !c.v2 && c.length>0 && std::isfinite(c.length) &&
           c.speed>0 && std::isfinite(c.speed) ? &c : nullptr;
}

// Punchy's getGeoItemScale uses the lengths of the three grip columns.
// Apply scale after pose blending so zero scale never enters a rotation
// interpolation or matrix inverse.
inline glm::vec3 gripScale(clips::Clip const& clip,float time,bool left) {
    auto const& track=clip.tracks[left ? clips::LeftGrip : clips::RightGrip];
    auto s=glm::abs(curve::sampleValidated(track.scale,time,glm::vec3{1}));
    return {s.x,s.z,s.y};
}
inline glm::mat4 scaleItem(glm::mat4 const& item, glm::vec3 scale, bool left) {
    auto socket=glm::translate(Traversal::gripFrame(left),glm::vec3{left?-.04f:.04f,.14f,-.11f}*16.f);
    return glm::scale(item*socket,scale)*glm::inverse(socket);
}

struct Ready {
    struct Pose {
        clips::Hand hand{},support{};
        glm::vec3 scale{1},supportScale{1};
        bool active{},left{},transfer{};
        float time{};
    };
    Selection owner{};
    int aux{-1};
    double started{};
    int last{-1};
    Pose update(clips::Bank const* bank,Selection key,int value,Name id,bool left,
                int tick,float partial,float rate,bool visible) {
        auto clip=bank ? find(*bank,equip(id,left)) : nullptr;
        if (!clip || !key.actor || tick<0 || !(partial>=0 && partial<=1) ||
            !(rate>0 && std::isfinite(rate))) {
            *this={};
            return {};
        }
        double now=double(tick)+partial;
        if (key!=owner || value!=aux || tick<last || tick-std::int64_t(last)>4) {
            owner=key;
            aux=value;
            started=now;
        }
        last=tick;
        if (!visible) return {};
        // Only the short left raise has an anim_speed cue. The right pose
        // stays at its last key while the same bottle remains selected.
        auto time=float((now-started)*.05)*(left ? speed(rate) : 1.f);
        if (!clip->holdLast && time>=clip->length) return {};
        time=std::clamp(time,0.f,clip->length);
        Pose p;
        p.active=true;
        p.left=left;
        p.time=time;
        p.hand=Traversal::at(*clip,time,left);
        p.scale=gripScale(*clip,time,left);
        if (!left) {
            p.support=Traversal::at(*clip,time,true);
            p.supportScale=gripScale(*clip,time,true);
            for (auto const& cue : clip->cues)
                if (cue.kind==clips::Cue::Timeline && cue.value.find("swap_end;")!=Name::npos)
                    p.transfer=time<cue.time;
        }
        return p;
    }
};
} // namespace punchy::potions
