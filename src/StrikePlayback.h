#pragma once
#include "Ownership.h"
#include "StrikeSelection.h"
#include "Traversal.h"

namespace punchy {
// Visual playback for the supplied first-person attacks. Each track is
// sampled in its own bind space before the item inherits shoulder travel.
class StrikePlayback {
    using Name = std::string_view;
    struct Bone {
        glm::vec3 position{0};
        glm::quat rotation{1,0,0,0};
    };
    struct Local { Bone arm, grip; };
    struct Pair { Local hand, support; };
    struct Action {
        Name name{};
        int start{-1};
        float speed{}, entrance{};
        bool left{}, dual{}, critical{};
        Pair from{};
    } action{};
    StrikeSelection selector{};
    Selection owner{};
    int last{-1};

    static Bone sample(clips::Channels const& track, float time, bool grip) {
        auto p = curve::sampleValidated(track.position,time,glm::vec3{0});
        // Preserve full turns by sampling authored angles before conversion.
        auto r = glm::radians(curve::sampleValidated(track.rotation,time,glm::vec3{0}));
        return {grip ? glm::vec3{-p.x,-p.z,p.y} : glm::vec3{p.x,-p.z,-p.y},
                glm::quat(glm::vec3{r.x,-r.z,r.y})};
    }
    static Bone blend(Bone const& a, Bone const& b, float u) {
        if (u <= 0) return a;
        if (u >= 1) return b;
        return {glm::mix(a.position,b.position,u),glm::normalize(glm::slerp(a.rotation,b.rotation,u))};
    }
    static clips::Hand travel(Local const& pose, bool left) {
        auto const& frame = armFrame(left);
        auto const& bind = Traversal::gripFrame(left);
        static auto const armInverse = std::array{glm::inverse(armFrame()),glm::inverse(armFrame(true))};
        static auto const gripInverse = std::array{glm::inverse(Traversal::gripFrame(false)),
                                                   glm::inverse(Traversal::gripFrame(true))};
        auto arm = glm::translate(frame,pose.arm.position) * glm::mat4_cast(pose.arm.rotation) * armInverse[left];
        auto grip = glm::translate(bind,pose.grip.position) * glm::mat4_cast(glm::conjugate(pose.grip.rotation));
        return {arm,arm * grip * gripInverse[left]};
    }
    static constexpr float release = .25f;
    float elapsed(double tick) const { return float((tick-action.start)*.05); }
    float weight(clips::Clip const& clip, float seconds) const {
        return 1.f-smooth((seconds-clip.length/action.speed)/release);
    }
    Pair sample(clips::Clip const& clip, float seconds) const {
        float t = std::min(clip.length,seconds*action.speed);
        float u = action.entrance > 0 ? smooth(seconds/action.entrance) : 1;
        float w = weight(clip,seconds);
        auto side = [&](Local const& from, bool left) -> Local {
            auto at = [&](Bone const& origin, clips::Bone bone, bool grip) {
                auto value = sample(clip.tracks[bone],t,grip);
                return blend({},blend(origin,value,u),w);
            };
            return {at(from.arm,left ? clips::LeftArm : clips::RightArm,false),
                    at(from.grip,left ? clips::LeftGrip : clips::RightGrip,true)};
        };
        return {side(action.from.hand,action.left),action.dual ? side(action.from.support,!action.left) : Local{}};
    }
public:
    struct Pose {
        clips::Hand hand{}, support{};
        Name name{};
        float time{}, weight{};
        bool active{}, critical{}, dual{};
    };

    // Keep combo and visual cooldown through an interruption. Reset the
    // entire object on a new world/session. No borrowed bank is retained.
    void cancel() {
        action = {};
        selector.cancel();
    }
    bool playing() const { return !action.name.empty(); }
    Pose update(clips::Bank const* bank, Selection key, Name id, int tick, float partial,
                float rate, StrikeSelection::Input input, bool skipBlend = false) {
        if (!bank || !key.actor || tick < 0 || !(partial >= 0 && partial <= 1) ||
            !std::isfinite(rate) || rate <= 0) {
            cancel();
            return {};
        }
        if (owner.actor != key.actor || owner.dimension != key.dimension || tick < last) *this = {};
        if (key != owner || (!action.name.empty() && input.left != action.left)) {
            cancel();
            if (last >= 0 && input.triggerTick < tick) input.triggerTick = -1;
        }
        owner = key;
        last = tick;
        clips::Clip const* current{};
        if (!action.name.empty()) {
            auto it = bank->clips.find(action.name);
            if (it != bank->clips.end() && it->second.renderable && !it->second.v2 && it->second.length > 0)
                current = &it->second;
            else action = {};
        }
        input.playing = current && elapsed(tick)*action.speed < current->length;
        auto choice = selector.update(*bank,id,tick,input);
        if (choice.clip) {
            float speed = choice.clip->speed * choice.multiplier * rate;
            if (!std::isfinite(speed) || !(speed > 0) || choice.clip->v2) {
                cancel();
                return {};
            }
            Pair from{};
            float entrance = .2f/speed;
            if (current && choice.tick >= action.start) {
                auto seconds = elapsed(choice.tick);
                from = sample(*current,seconds);
                // CustomAnimationResolver uses real-time handoffs when a
                // critical interrupts a strike or a dual-hand action exits.
                if (seconds*action.speed < current->length) {
                    if (action.dual && choice.name != action.name) entrance = .12f;
                    else if (choice.critical) entrance = .15f;
                }
            }
            bool dual = choice.name == "shears_right" || choice.name == "shears_left";
            action = {choice.name,choice.tick,speed,skipBlend ? 0.f : entrance,
                      input.left,dual,choice.critical,from};
            current = choice.clip;
        }
        if (!current) return {};
        float seconds = elapsed(double(tick)+partial);
        float w = weight(*current,seconds);
        if (!(w > 0)) {
            if (weight(*current,elapsed(tick)) <= 0) action = {};
            return {};
        }
        auto pose = sample(*current,seconds);
        return {travel(pose.hand,action.left),action.dual ? travel(pose.support,!action.left) : clips::Hand{},
                action.name,std::min(current->length,seconds*action.speed),w,true,action.critical,action.dual};
    }
};
} // namespace punchy
