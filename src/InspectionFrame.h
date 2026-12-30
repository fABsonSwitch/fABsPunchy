#pragma once
#include "Gesture.h"
#include "Traversal.h"

namespace punchy::inspection {
inline clips::Clip const* findClip(clips::Bank const* bank,std::string_view name,bool left=false) {
    if (!bank || name.empty()) return nullptr;
    auto selected=bank->pick(name,name.starts_with("sword_inspect")?"triggerable":"inspect",left);
    if (!selected || !selected->renderable || !(selected->length>0)) return nullptr;
    auto const& arm=selected->tracks[left ? clips::LeftArm : clips::RightArm];
    return arm.position.empty() && arm.rotation.empty() ? nullptr : selected;
}

// Native items and baked models share the same shoulder and wrist. Leave
// custom renderer callbacks and unattached items on their existing path.
constexpr bool direct(bool model,bool show,bool bound,Mount mount,std::string_view id) {
    return model || (show && !bound && mount!=Mount::Native && id.starts_with("minecraft:"));
}

// 3.2d's directV2 adds the channels to the shoulder rest transform before
// rotation. Its legacy path rotates a delta in the already bound axes.
inline glm::mat4 shoulder(glm::vec3 p, glm::vec3 r, bool left) {
    float side = left ? -1.f : 1.f;
    auto frame = glm::scale(glm::mat4{1},glm::vec3{1,-1,-1}/16.f);
    frame = glm::translate(frame,glm::vec3{-11*side,11.4f,-7}+p*glm::vec3{1,-1,1});
    r = glm::radians(r+glm::vec3{-100.03983f,-6.46188f*side,-8.56324f*side});
    frame = glm::rotate(frame,r.z,{0,0,1});
    frame = glm::rotate(frame,r.y,{0,1,0});
    return glm::rotate(frame,r.x,{1,0,0});
}

inline glm::mat4 socket(bool left) {
    return glm::translate(Traversal::gripFrame(left),glm::vec3{left ? -.04f : .04f,.14f,-.11f}*16.f);
}

inline glm::mat4 xyz(glm::mat4 pose,glm::vec3 angles) {
    auto r = glm::radians(angles);
    pose = glm::rotate(pose,r.x,{1,0,0});
    pose = glm::rotate(pose,r.y,{0,1,0});
    return glm::rotate(pose,r.z,{0,0,1});
}

// Keep the grip pivot in pre-display space. In v2 the grip rotation is
// conjugated by Rx(-90) Ry(180), then scale applies about the item origin.
inline clips::Hand at(clips::Clip const& clip,float t,bool left,bool ore=false) {
    if (!clip.v2) return Traversal::at(clip,t,left,true);
    auto const& a = clip.tracks[left ? clips::LeftArm : clips::RightArm];
    auto sample = [t](auto const& track) { return curve::sampleValidated(track,t,glm::vec3{0}); };
    auto arm = shoulder(sample(a.position),sample(a.rotation),left) * glm::inverse(armFrame(left));
    auto const& g = clip.tracks[left ? clips::LeftGrip : clips::RightGrip];
    auto p = sample(g.position);
    auto r = glm::radians(sample(g.rotation));
    auto s = curve::sampleValidated(g.scale,t,glm::vec3{1});
    static auto const axes = xyz(glm::mat4{1},{-90,180,0});
    auto turn = glm::rotate(glm::mat4{1},r.z,{0,0,1});
    turn = glm::rotate(turn,r.y,{0,1,0});
    turn = glm::rotate(turn,r.x,{1,0,0});
    auto origin = socket(left);
    auto pivot = glm::vec3{left ? .04f : -.04f,-.14f,.11f};
    if (ore) pivot += glm::vec3{left ? .00999999f : -.00999999f,-.029999971f,.18871593f};
    pivot *= 16.f;
    auto item = glm::translate(arm * origin,glm::vec3{-p.x,-p.z,p.y}+pivot);
    item = item * glm::transpose(axes) * turn * axes;
    item = glm::scale(glm::translate(item,-pivot),{s.x,s.z,s.y});
    return {arm,item*glm::inverse(origin)};
}

// 3.2d blends every inspection in over .2 seconds. The classic sword clip
// needs it: its first key is already away from the idle hand.
inline clips::Hand enter(clips::Hand const& pose,float seconds,bool left) {
    float u = smooth(seconds/.2f);
    if (u >= 1.f) return pose;
    auto grip = armFrame(left);
    auto arm = grip*Traversal::blend(glm::mat4{1},glm::inverse(grip)*pose.arm*grip,u)*glm::inverse(grip);
    auto origin = socket(left);
    auto local = glm::inverse(origin)*glm::inverse(pose.arm)*pose.item*origin;
    return {arm,arm*origin*Traversal::blend(glm::mat4{1},local,u)*glm::inverse(origin)};
}

// The 3D gem uses its left display bank. The ore uses the centered native
// block. The profiles are Punched J3DS DIAMOND and Punchy FULL_BLOCK.
inline glm::mat4 propFrame(glm::mat4 const& item,bool ore,bool left=true) {
    if (!left) {
        // The right-hand profiles are exact mirrors of the left ones.
        static auto const mirror = glm::scale(glm::mat4{1},glm::vec3{-1,1,1});
        return mirror*propFrame(mirror*item*mirror,ore)*mirror;
    }
    auto pose = item * socket(true);
    auto pivot = glm::vec3{.04f,-.14f,.11f};
    if (ore) {
        auto offset = glm::vec3{.00999999f,-.029999971f,.18871593f};
        pose = glm::scale(pose,glm::vec3{.95758754f});
        pose = glm::translate(pose,offset*16.f);
    }
    pose = glm::translate(pose,pivot*16.f);
    pose = xyz(pose,ore ? glm::vec3{4.0000153f,24,-3} : glm::vec3{4.090912f,19.090912f,-9.886368f});
    auto translation = ore ? glm::vec3{.23000006f,.23f,.01999996f} :
                             glm::vec3{.070303001f,.004090996f,-.02f};
    pose = glm::translate(pose,(translation-pivot)*16.f);
    if (!ore) return pose;
    pose = glm::translate(pose,{0,2.5f,0});
    return glm::scale(xyz(pose,{75,-45,0}),glm::vec3{6.f});
}

// The flower clip leaves its support arm away from idle. Bring an occupied
// hand back over the last .28 seconds, the length of the 3.2d blend out.
inline clips::Hand settle(clips::Hand const& pose,float remaining) {
    float u = smooth(remaining/.28f);
    if (u >= 1.f) return pose;
    auto grip = armFrame(true), origin = socket(true);
    auto arm = grip*Traversal::blend(glm::mat4{1},glm::inverse(grip)*pose.arm*grip,u)*glm::inverse(grip);
    auto local = glm::inverse(origin)*glm::inverse(pose.arm)*pose.item*origin;
    return {arm,arm*origin*Traversal::blend(glm::mat4{1},local,u)*glm::inverse(origin)};
}

// An offhand inspection swaps the roles of both hands. The left arm belongs
// to the inspected item. The main arm follows dual-handed clips only.
struct Offhand {
    clips::Hand held{}, main{};
    bool movesMain{}, showsMain{true};
    std::string_view prop{};
};
inline Offhand offhand(clips::Clip const& clip,Inspection const& inspect,float u,bool mainItem) {
    float const time = u*clip.length, entered = u*inspect.seconds();
    Offhand out{enter(at(clip,time,true),entered,true)};
    out.movesMain = inspect.movesOffhand(time,true);
    if (!out.movesMain) return out;
    out.prop = inspect.prop(time);
    out.main = enter(at(clip,time,false,out.prop=="minecraft:diamond_ore"),entered,false);
    out.showsMain = mainItem && inspect.showsOffhandItem(time);
    // The clips hide an empty main hand outside its own part. Both sleeves
    // share one draw, so keep that arm below the view instead.
    if (!mainItem && !inspect.usesSupport(time)) {
        out.main.arm = glm::translate(glm::mat4{1},glm::vec3{0,-3,0})*out.main.arm;
        out.main.item = out.main.arm;
    }
    return out;
}
} // namespace punchy::inspection
