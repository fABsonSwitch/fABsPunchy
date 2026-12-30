#pragma once
#include "Ownership.h"
#include "StrikeSelection.h"
#include "Traversal.h"

namespace punchy {
// Only explicit Java attack mappings may borrow a reserved native grip.
// This is evaluated after use, offhand ownership and blacklist checks.
inline constexpr bool strikeItem(std::string_view id) {
    return id.starts_with("minecraft:") &&
           (gripFor(id) != Grip::Reserved || id == "minecraft:trident" ||
            id == "minecraft:fishing_rod" || id == "minecraft:shield" || id.ends_with("_spear"));
}

// Bedrock does not expose Java attack-strength attributes. Estimate stock
// recharge per player and per accepted attack, independent of visual playback.
class StrikeRecharge {
    Selection owner{};
    int previous{-1}, observed{-1};
    float sampled{1};
    static constexpr double rate(std::string_view id) {
        // Stock 26.4 adds each float modifier to a double base of 4.
        // Rounding the resulting speed first makes the mace ready a tick early.
        if (id == "minecraft:mace") return 4.0 - 3.4f;
        if (id == "minecraft:trident") return 4.0 - 2.9f;
        if (id.ends_with("_spear")) {
            if (id == "minecraft:wooden_spear") return 1.f/.65f;
            if (id == "minecraft:stone_spear") return 1.f/.75f;
            if (id == "minecraft:copper_spear") return 1.f/.85f;
            if (id == "minecraft:iron_spear" || id == "minecraft:golden_spear") return 1.f/.95f;
            if (id == "minecraft:diamond_spear") return 1.f/1.05f;
            if (id == "minecraft:netherite_spear") return 1.f/1.15f;
        }
        if (id.ends_with("_sword")) return 4.0 - 2.4f;
        if (id.ends_with("_pickaxe")) return 4.0 - 2.8f;
        if (id.ends_with("_shovel")) return 1.f;
        if (id.ends_with("_axe")) {
            if (id == "minecraft:iron_axe") return 4.0 - 3.1f;
            if (id == "minecraft:stone_axe" || id == "minecraft:wooden_axe" ||
                id == "minecraft:copper_axe") return 4.0 - 3.2f;
            return 1.f;
        }
        if (id.ends_with("_hoe")) {
            if (id == "minecraft:wooden_hoe" || id == "minecraft:golden_hoe") return 1.f;
            if (id == "minecraft:stone_hoe" || id == "minecraft:copper_hoe") return 2.f;
            if (id == "minecraft:iron_hoe") return 3.f;
        }
        return 4.f;
    }
public:
    // Player.tick resets the attack ticker on item type changes, even
    // without an attack. Observe the actual carried item, not a lowering model.
    void observe(Selection key, int tick) {
        if (observed < 0 || tick < observed || key.actor != owner.actor || key.dimension != owner.dimension) {
            previous = -1;
            sampled = 1.f;
        } else if (key.item != owner.item) {
            previous = tick;
            sampled = 0.f;
        }
        observed = tick;
        owner = key;
    }
    bool accept(Selection key, std::string_view id, int tick, StrikeSelection::Conditions conditions) {
        observe(key,tick);
        if (previous >= 0 && tick != previous) {
            float delay = float((1.0/rate(id))*20.0);
            sampled = std::min(1.f,(float(tick-previous)+1.f)/delay);
        }
        previous = tick;
        conditions.attackStrength = sampled;
        return StrikeSelection::isCritical(id,conditions);
    }
};

// Visual playback for the supplied first-person attacks. Each track is
// sampled in its own bind space before the item inherits shoulder travel.
namespace motion_stream { struct Access; }
class StrikePlayback {
    friend struct motion_stream::Access;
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
    int last{-1}, acceptFrom{-1};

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
            if (last >= 0) acceptFrom = tick;
        }
        // The renderer can repeat an unseen stale snapshot for many frames.
        if (input.triggerTick < acceptFrom) input.triggerTick = -1;
        owner = key;
        last = tick;
        clips::Clip const* current{};
        if (!action.name.empty()) {
            auto selected=bank->pick(action.name,"attack");
            if (selected && selected->renderable && !selected->v2 && selected->length>0)
                current=selected;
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
