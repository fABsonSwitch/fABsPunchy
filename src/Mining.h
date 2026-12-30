#pragma once
#include "ActionClips.h"
#include <array>
#include "MiningInput.h"
#include "SpecialPlayback.h"
#include "Ownership.h"
#include "Traversal.h"

namespace punchy {
namespace motion_stream { struct Access; }
// One main-hand track per local player. Mining changes only the rendered
// pose. The game owns block damage, targeting, input and tool durability.
class Mining {
    friend struct motion_stream::Access;
public:
    enum Phase { None, Start, Loop, End };
    struct Input {
        int triggerTick{-1}; // Most recent block attack start, not a render timestamp.
        bool attackDown{}, destroyingBlock{}, aimingAtBlock{}, fullBlock{};
        bool recentTarget{}, recentChain{};
    };
    struct Pose {
        clips::Hand hand{};
        Phase phase{};
        float time{};
        bool active{};
        clips::Hand support{};
        float brace{};
    };
    // 3.2d item.SPEAR supplies a single named mining clip rather than
    // mining_v2 phases. Only admit the stock kinetic weapon identifiers.
    static constexpr bool spear(std::string_view id) {
        return SpecialPlayback::spearStage(id,0)!=0;
    }
    static constexpr clips::Stroke stroke(std::string_view id, bool fullBlock) {
        // Supplied tuning_template.json, mining_v2 entries and default_animations.
        if (MiningInput::disabled(id)) return {};
        if (id == "minecraft:trident" || id == "minecraft:stick")
            return {"new_mining_st_start","new_mining_st_loop","new_mining_st_end"};
        if (fullBlock)
            return {"full_block_mining_start","full_block_mining_loop","full_block_mining_end"};
        auto names = clips::miningStroke(id);
        return names.start.empty() ? clips::miningStroke({}) : names;
    }

private:
    struct Bone {
        glm::vec3 position{};
        glm::quat rotation{1,0,0,0};
    };
    struct Local { Bone arm, grip; };
    struct Tracks { clips::Clip const *start, *loop, *end; };

    Selection selected{};
    Phase phase{None};
    int last{-1}, trigger{-1}, began{-1}, grace{};
    bool mining{}, held{}, spearLoop{};
    double time{};
    float speed{1}, boost{1};
    Local source{};

    static Bone bone(clips::Channels const& track, float t, bool grip) {
        auto p = curve::sampleValidated(track.position,t,glm::vec3{0});
        auto r = glm::radians(curve::sampleValidated(track.rotation,t,glm::vec3{0}));
        return {grip ? glm::vec3{-p.x,-p.z,p.y} : glm::vec3{p.x,-p.z,-p.y},
                glm::quat(glm::vec3{r.x,-r.z,r.y})};
    }
    // A custom mining clip plays as a single loop in 3.2d. Release
    // requests the end of the current cycle rather than a mining_v2 outro.
    Pose single(clips::Clip const& clip, int tick, float partial, float rate, Input input, bool pressed) {
        if (pressed) trigger = input.triggerTick;
        if (phase == None || (phase == End && (pressed || input.destroyingBlock))) {
            phase = Loop;
            began = pressed ? trigger : tick;
            grace = 0;
            time = 0;
            last = began;
        }
        speed = clip.speed * rate;
        time += (tick-last)*.05*speed;
        if (phase == Loop) {
            time = std::fmod(time,clip.length);
            if (pressed || input.destroyingBlock) grace = 0;
            else if (tick-began >= 2) {
                grace += tick-std::max(last,began+1);
                if (!input.attackDown || grace>2 || !(input.aimingAtBlock || input.recentChain ||
                    (input.recentTarget && grace<=1))) phase = End;
            }
        }
        last = tick;
        return singlePose(clip,tick,partial);
    }
    Pose singlePose(clips::Clip const& clip, int tick, float partial) {
        auto t = time + partial*.05*speed;
        if (phase == Loop) t = std::fmod(t,clip.length);
        auto elapsed = float((double(tick-began) + partial)*.05);
        float u = smooth(elapsed*speed/.2f);
        if (phase == End && t > clip.length) {
            u *= 1.f-smooth(float((t-clip.length)/speed)/.25f);
            if (u <= 0) {
                if (time >= clip.length + speed*.25f) phase = None;
                return {};
            }
            t = clip.length;
        }
        auto pose = [&](bool left) {
            auto part = [&](clips::Bone side, bool grip) {
                auto b = bone(clip.tracks[side],float(t),grip);
                if (u >= 1) return b;
                return Bone{b.position*u, glm::normalize(glm::slerp(glm::quat{1,0,0,0},b.rotation,u))};
            };
            return travel({part(left ? clips::LeftArm : clips::RightArm,false),
                           part(left ? clips::LeftGrip : clips::RightGrip,true)},left);
        };
        // Only shears carry the dual_handed timeline event. The mirrored
        // tracks on a spear serve the other main-arm preference.
        if (spearLoop) return {pose(false),phase,float(t),true};
        return {pose(false),phase,float(t),true,pose(true),u};
    }
    static Local sample(clips::Clip const& clip, float t) {
        return {bone(clip.tracks[clips::RightArm],t,false),bone(clip.tracks[clips::RightGrip],t,true)};
    }
    static clips::Hand travel(Local const& p, bool left = false) {
        static auto const armInverse = std::array{glm::inverse(armFrame()),glm::inverse(armFrame(true))};
        static auto const gripInverse = std::array{glm::inverse(Traversal::gripFrame(false)),
                                                   glm::inverse(Traversal::gripFrame(true))};
        auto arm = glm::translate(armFrame(left),p.arm.position) * glm::mat4_cast(p.arm.rotation) * armInverse[left];
        auto grip = glm::translate(Traversal::gripFrame(left),p.grip.position);
        return {arm,arm * grip * glm::mat4_cast(glm::conjugate(p.grip.rotation)) * gripInverse[left]};
    }
    static Bone rebase(Bone const& from, Bone const& first, Bone const& now, float u) {
        // PoseHandler.rebaseSample then blend back onto the authored path.
        auto q = from.rotation * glm::inverse(first.rotation) * now.rotation;
        return {now.position + (from.position - first.position) * (1-u),
                glm::normalize(glm::slerp(q,now.rotation,u))};
    }
    Pose render(Tracks const& tracks, float partial) const {
        if (phase == None) return {};
        auto part = phase;
        double t = time + .05 * partial * speed;
        if (part == Start && t >= tracks.start->length) {
            t -= tracks.start->length;
            part = Loop;
        }
        if (part == Loop) t = std::fmod(t,tracks.loop->length);
        if (part == End && t >= tracks.end->length) return {};
        auto clip = part == Start ? tracks.start : part == Loop ? tracks.loop : tracks.end;
        auto local = sample(*clip,float(t));
        if (part == End) {
            float remain = std::max(0.f,1.f - 4.5f * float(t) / clip->length);
            if (remain > 0) {
                float u = 1 - remain*remain*remain;
                auto first = sample(*clip,0);
                local.arm = rebase(source.arm,first.arm,local.arm,u);
                local.grip = rebase(source.grip,first.grip,local.grip,u);
            }
        }
        return {travel(local),part,float(t),true};
    }
    void advance(Tracks const& tracks, int ticks, float rate) {
        // Recover an early tap correctly even if no frame was rendered on
        // the first tick inside the last quarter-second of the windup.
        if (phase == Start && (!held || !mining) && ticks > 1) {
            double until = std::max(1.,std::ceil((tracks.start->length-.25-time) / (.05*speed)));
            if (until < ticks) {
                time = std::min(double(tracks.start->length),time + until * .05 * speed);
                release(tracks,rate);
                ticks -= int(until);
            }
        }
        if (phase == Start) {
            // handoffToLoopAtCurrentTick carries excess in clip seconds.
            // Only the crossing tick uses the old rate when frames are skipped.
            double crossing = std::ceil((tracks.start->length-time) / (.05*speed));
            if (crossing <= ticks) {
                time = std::max(0.,time + .05 * crossing * speed - tracks.start->length);
                phase = Loop;
                speed = tracks.loop->speed * rate;
                ticks -= int(crossing);
            }
        }
        time += .05 * ticks * speed;
        if (phase == Loop) time = std::fmod(time,tracks.loop->length);
        if (phase == End && time >= tracks.end->length) {
            phase = None;
            boost = 1.f;
        }
    }
    void release(Tracks const& tracks, float rate) {
        source = sample(phase == Start ? *tracks.start : *tracks.loop,float(time));
        phase = End;
        time = 0;
        speed = tracks.end->speed * rate;
    }

public:
    bool playing() const { return phase != None; }
    // Call with the live input snapshot through release. Pass a null bank
    // on interruption (item use, inspect, provider change or another action).
    Pose update(clips::Bank const* bank, Selection key, std::string_view id, int tick,
                float partial, float rate, Input input) {
        if (!bank || !key.actor || tick < 0 || MiningInput::disabled(id) || !(partial >= 0 && partial <= 1) ||
            !(rate > 0 && std::isfinite(rate))) {
            *this = {};
            return {};
        }
        if (key != selected || tick < last) {
            *this = {};
            selected = key;
        }
        bool pressed = input.triggerTick > trigger && input.triggerTick <= tick &&
                       input.triggerTick >= (last < 0 ? tick-1 : last);
        bool active = input.destroyingBlock && input.attackDown;
        if (phase == None && !pressed && !active) {
            last = tick;
            return {};
        }
        auto names = stroke(id,input.fullBlock);
        auto find = [&](std::string_view name) -> clips::Clip const* {
            auto selected=bank->pick(name,"mining");
            if (!selected) return nullptr;
            auto const& c=*selected;
            if (c.v2 || !c.renderable || !(c.length > 0 && c.speed > 0)) return nullptr;
            return &c;
        };
        spearLoop = spear(id);
        if (spearLoop || id == "minecraft:shears") {
            if (auto clip = find(spearLoop ? "attack_spear_v2" : "shears_right"))
                return single(*clip,tick,partial,rate,input,pressed);
            *this = {};
            return {};
        }
        Tracks tracks{find(names.start),find(names.loop),find(names.end)};
        if (!tracks.start || !tracks.loop || !tracks.end) {
            *this = {};
            return {};
        }
        if (tick == last && !pressed && phase != None) return render(tracks,partial);
        if (phase != None && tick > last) advance(tracks,tick-last,rate);
        if (pressed) {
            // Only a new start speeds up the windup. Holding never accelerates the loop.
            float u = trigger < 0 || phase == None ? 0 :
                std::clamp((6.f-float(input.triggerTick-trigger)) / 5.f,0.f,1.f);
            boost = std::lerp(boost,1.f + 1.35f*u*u,.45f);
            trigger = input.triggerTick;
        }
        held = input.attackDown;
        if (active || pressed) {
            mining = true;
            grace = 0;
        } else if (mining && held && tick-began >= 2) {
            // Java allows two ticks while aiming or chaining, one for a
            // cached target alone. Recency comes from mining, not redraws.
            grace += tick-std::max(last,began+1);
            mining = grace <= 2 && (input.aimingAtBlock || input.recentChain ||
                                    (input.recentTarget && grace <= 1));
        } else if (!held) mining = false;
        last = tick;
        if ((phase == None || phase == End) && (pressed || active)) {
            phase = Start;
            began = pressed ? trigger : tick;
            time = 0;
            speed = tracks.start->speed * rate * boost;
            if (began < tick) advance(tracks,tick-began,rate);
        } else if (phase == Start) {
            speed = tracks.start->speed * rate * boost;
            if ((!held || !mining) && time >= tracks.start->length - .25f) release(tracks,rate);
        } else if (phase == Loop && (!held || !mining)) {
            release(tracks,rate);
        }
        return phase == None ? Pose{} : render(tracks,partial);
    }
};
} // namespace punchy
