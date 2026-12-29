#pragma once
#include "RidePlayback.h"
#include "ArmFrame.h"
#include <glm/gtc/quaternion.hpp>
#include <optional>
#include "Settings.h"

namespace punchy::mount {
// Observe the actual mount edge on simulation ticks even if a third-person
// view, menu or another hand provider skips the first-person render pass.
struct Clock {
    std::uint64_t actor{},vehicle{};
    int dimension{},start{-1},last{-1};
    void observe(Selection key,std::uint64_t id,int tick) {
        if (!id || !key.actor || tick<0) { *this={}; return; }
        if (actor!=key.actor || dimension!=key.dimension || vehicle!=id || tick<last) {
            actor=key.actor;
            dimension=key.dimension;
            vehicle=id;
            start=tick;
        }
        last=tick;
    }
    int begin(Selection key,std::uint64_t id,int tick) const {
        return actor && actor==key.actor && dimension==key.dimension && vehicle==id &&
               tick>=last && tick-last<=1 ? start : -1;
    }
};

inline bool eligible(settings::Config const& cfg, bool localCamera,int perspective) {
    return localCamera && perspective==0 && cfg.enableMod && cfg.showArms && cfg.enableCameraAnimations;
}

// For the supplied mount track the position is always zero. Only rotation
// belongs in the view. CameraAnimationState swaps Y/Z, negates all three
// Euler angles and rebuilds a ZYX rotation. The arm root already follows
// this clip through RidePlayback even when camera animations are disabled.
inline std::optional<glm::mat4> rotation(clips::Bank const& bank,int start,int tick,float partial) {
    if (start<0 || tick<start || tick-start>40 || !(partial>=0 && partial<=1)) return {};
    auto* source=RidePlayback::mountTrack(bank);
    if (!source || !source->v2) return {};
    auto const& clip=*source;
    auto const& track=clip.tracks[clips::Camera];
    if (track.rotation.empty()) return {};
    auto elapsed=(float(tick-start)+partial)*.05f;
    if (elapsed>=clip.length+.18f) return {};
    auto pose=RidePlayback::mountAngles(clip,elapsed);
    if (!curve::detail::finite(pose) || glm::any(glm::greaterThan(glm::abs(pose),glm::vec3{90.f}))) return {};
    auto r=-glm::radians(pose);
    auto q=glm::rotate(glm::mat4{1},r.y,{0,0,1});
    q=glm::rotate(q,r.z,{0,1,0});
    q=glm::rotate(q,r.x,{1,0,0});
    auto unit=glm::quat_cast(q);
    if (std::max({std::abs(unit.x),std::abs(unit.y),std::abs(unit.z),std::abs(unit.w-1.f)})<=.0001f) return {};
    return q;
}

// One render-thread record per local subclient. The hand projection is
// compensated only for the camera rotation that was actually submitted.
struct Applied {
    std::uint64_t actor{},vehicle{};
    int dimension{},tick{-1};
    glm::mat4 turn{1};
    bool matches(Selection key,std::uint64_t id,int now) const {
        return actor && actor==key.actor && vehicle==id && dimension==key.dimension && tick==now;
    }
    glm::mat4 toWorld(glm::mat4 const& view) const {
        return armToWorld(actor ? turn*view : view);
    }
};
} // namespace punchy::mount
