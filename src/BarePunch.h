#pragma once
#include "ArmFrame.h"
#include "ClipBank.h"
#include <glm/gtc/quaternion.hpp>

namespace punchy {
namespace motion_stream { struct Access; }
// Main-hand visual playback only. A repeated trigger may be delayed, but
// the actual player swing and damage are always handled by the game.
class BarePunch {
    friend struct motion_stream::Access;
    struct Local {
        glm::vec3 position{0.f};
        glm::quat rotation{1.f,0.f,0.f,0.f};
    };
    static constexpr double interval = 20. / 3.5;
    std::uint64_t owner{};
    int seen{-1}, lastTick{-1};
    double start{-1}, pending{-1}, next{-1};
    float speed{}, entrance{};
    Local from{};

    static Local blend(Local const& a, Local const& b, float u) {
        return {glm::mix(a.position,b.position,u),glm::normalize(glm::slerp(a.rotation,b.rotation,u))};
    }
    static Local key(clips::Clip const& clip, float t) {
        // Legacy arm channels in PunchyAnimationLoader. The empty-hand track
        // has no grip, scale or camera keys. Rotate in shoulder-local axes.
        auto const& track = clip.tracks[clips::RightArm];
        auto p = curve::sampleValidated(track.position,t,glm::vec3{0});
        auto r = glm::radians(curve::sampleValidated(track.rotation,t,glm::vec3{0}));
        return {{p.x,-p.z,-p.y},glm::quat(glm::vec3{r.x,-r.z,r.y})};
    }
    Local local(clips::Clip const& clip, double tick) const {
        float elapsed = float((tick-start)/20.);
        auto value = key(clip,std::min(clip.length,elapsed*speed));
        if (elapsed < entrance) return blend(from,value,smooth(elapsed/entrance));
        return value;
    }
    void play(clips::Clip const& clip, double tick, float rate, bool skipBlend) {
        bool const handoff = start >= 0 && (tick-start)*speed < 20.*clip.length;
        from = handoff ? local(clip,tick) : Local{};
        start = tick;
        speed = clip.speed * rate;
        entrance = skipBlend ? 0.f : handoff ? .15f : .2f/speed;
        // Maintain the fractional deadline across repeated presses.
        next = (next < 0 || tick >= next + interval ? tick : next) + interval;
    }
public:
    struct Pose {
        glm::mat4 travel{1.f};
        float time{}, weight{};
        bool active{};
    };

    // Pass the most recent accepted bare swing, or {} on cancellation.
    // Repeated renders of the same tick must not restart the clip.
    Pose update(clips::Bank const* bank, Swing event, std::uint64_t actor, int tick,
                float partial, float rate, bool skipBlend = false) {
        if (!bank || !actor || actor != event.actor || event.action != Action::Swing ||
            event.tick < 0 || event.tick > tick || !(partial >= 0 && partial <= 1) ||
            !std::isfinite(rate) || rate <= 0) {
            *this = {};
            return {};
        }
        auto selected=bank->pick("new_punch_attack","attack");
        if (!selected || !selected->renderable || !(selected->length>0) || !(selected->speed>0)) {
            *this = {};
            return {};
        }
        auto const& clip=*selected;
        if (owner != actor || tick < lastTick || event.tick < seen) *this = {};
        owner = actor;
        lastTick = tick;
        if (event.tick != seen) {
            seen = event.tick;
            // AttackActionTracker holds one pending input. Consume any older
            // due attack before processing a new one after missed frames.
            if (pending >= 0 && pending < seen) {
                play(clip,pending,rate,false);
                pending = -1;
            }
            pending = std::max(double(seen),std::ceil(next));
        }
        if (pending >= 0 && pending <= tick) {
            play(clip,pending,rate,skipBlend);
            pending = -1;
        }
        if (start < 0) return {};
        return render(clip,double(tick) + partial);
    }
private:
    Pose render(clips::Clip const& clip, double now) const {
        float elapsed = float((now-start)/20.);
        float tail = elapsed - clip.length/speed;
        if (tail >= .25f) return {};
        float weight = 1.f - smooth(tail/.25f);
        auto pose = local(clip,now);
        if (tail > 0) pose = blend({},pose,weight);
        static auto const inverse = glm::inverse(armFrame());
        auto travel = glm::translate(armFrame(),pose.position) * glm::mat4_cast(pose.rotation) * inverse;
        return {travel,std::min(clip.length,elapsed*speed),weight,true};
    }
};
} // namespace punchy
