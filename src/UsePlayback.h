#pragma once
#include "Ownership.h"
#include "Traversal.h"
#include "PotionClips.h"
#include "InspectionFrame.h"

namespace punchy {
enum class UseKind { Air, Block, Entity, Drop };

// One instance per rendered hand. Triggered by use results after owner,
// blacklist, continuous-use and slot checks, never raw button state.
class UsePlayback {
    using Name = std::string_view;
public:
    struct Input {
        int triggerTick{-1};
        UseKind kind{UseKind::Air};
        bool left{}, fallback{};
    };
    struct Pose {
        clips::Hand hand{}, support{};
        Name name{};
        float time{}, weight{};
        bool active{}, dual{};
        Name supportItem{};
        bool meshStarted{};
        glm::vec3 scale{1};
    };

    // The base pack switches the empty support hand to a visual flint.
    // Both item transforms have zero rotation and mirrored X pivots.
    static glm::mat4 flintSocket(bool left) {
        auto pose=glm::scale(inspection::socket(left),glm::vec3{.72000027f});
        float x=(left?1.f:-1.f)*(.13999999f+.04f);
        return glm::translate(pose,glm::vec3{x,-.18f-.03f,.01f-.02f}*16.f);
    }

    // The supplied 3.2d tuning has no separate place clip. Block/entity
    // interactions share the generic action unless a useItem entry wins.
    static constexpr Name select(Name id, UseKind kind, bool left = false, bool fallback = false) {
        if (fallback && (kind != UseKind::Block || id != "minecraft:bone_meal")) return {};
        if (id=="minecraft:goat_horn") return kind==UseKind::Air ? "use_horn" : Name{};
        if (gripFor(id) == Grip::Reserved ||
            (!id.empty() && !id.starts_with("minecraft:"))) return {};
        if (id == "minecraft:shears") return left ? "shears_left" : "shears_right";
        if (id == "minecraft:flint_and_steel") return left ? "set_fire_left" : "set_fire_right";
        if (id.ends_with("_shovel")) return "new_mining_use_digging";
        if (id.ends_with("_hoe")) return "mining_use_foward_2";
        if (id.ends_with("_axe")) return "mining_use_foward";
        if (id == "minecraft:egg" || id == "minecraft:snowball" || id == "minecraft:ender_pearl" ||
            id == "minecraft:ender_eye" || id == "minecraft:experience_bottle" ||
            id == "minecraft:splash_potion" || id == "minecraft:lingering_potion" ||
            id == "minecraft:wind_charge") {
            // Mounting or feeding an animal while carrying a projectile
            // is an interaction. Only a separate use can launch the stack.
            return kind==UseKind::Entity ? "interact" : "throw_item";
        }
        return "interact";
    }
private:
    struct Pair { clips::Hand main{}, other{}; };
    struct Action {
        Name name{};
        int start{};
        float speed{}, entrance{};
        bool left{}, dual{};
        Pair from{};
    } action{};
    Selection owner{};
    int last{-1}, seen{-1}, acceptFrom{};

    static clips::Clip const* find(clips::Bank const& bank, Name name,bool left=false) {
        if (name.empty()) return nullptr;
        auto selected=bank.pick(name,name.starts_with("throw_fishing") || name.starts_with("pull_fishing")?"fishingrod":"useitem",left);
        if (!selected) return nullptr;
        auto const& c=*selected;
        return c.renderable && c.v2==(name=="use_horn") && c.length > 0 && std::isfinite(c.length) &&
            c.speed > 0 && std::isfinite(c.speed) ? &c : nullptr;
    }
    // Mix translation and rotation at the two local pivots. Interpolating
    // the final matrices directly would pull the tool out of the palm.
    static clips::Hand mix(clips::Hand const& a, clips::Hand const& b, bool left, float u) {
        if (u <= 0) return a;
        if (u >= 1) return b;
        auto const& arm = armFrame(left);
        auto const& grip = Traversal::gripFrame(left);
        auto ai = glm::inverse(arm), gi = glm::inverse(grip);
        auto main = arm * Traversal::blend(ai*a.arm*arm,ai*b.arm*arm,u) * ai;
        auto local = [&](clips::Hand const& h) { return gi * glm::inverse(h.arm) * h.item * grip; };
        return {main,main * grip * Traversal::blend(local(a),local(b),u) * gi};
    }
    Pose sample(clips::Bank const& bank,clips::Clip const& clip,double tick,
                potions::Ready::Pose const* idle=nullptr) const {
        float elapsed = float((tick-action.start)*.05);
        float weight = 1.f-smooth((elapsed-clip.length/action.speed)/.25f);
        if (!(weight > 0)) return {};
        float time = std::min(clip.length,elapsed*action.speed);
        float u = smooth(elapsed/action.entrance);
        auto side = [&](clips::Hand const& from, bool left) {
            auto target = clip.v2 ?
                clips::rebase(bank.sample(clip,time,left),bank.rig.sides[left],left) :
                Traversal::at(clip,time,left);
            auto rest=idle ? (left ? idle->support : idle->hand) : clips::Hand{};
            return mix(rest,mix(from,target,left,u),left,weight);
        };
        bool fire = action.name.starts_with("set_fire_");
        bool shears = action.name.starts_with("shears_");
        Pose pose{side(action.from.main,action.left),
                action.dual ? side(action.from.other,!action.left) : clips::Hand{},
                action.name,time,idle?1.f:weight,true,action.dual,
                fire ? Name{"minecraft:flint"} : Name{},shears && time >= .2917f};
        if (action.name.starts_with("throw_potions_"))
            pose.scale=potions::gripScale(clip,time,action.left);
        return pose;
    }
public:
    void cancel() { action = {}; }
    bool playing() const { return !action.name.empty(); }

    // rate is the normalized animation setting (5.5 gives 1). Clips with
    // no speed cue run at the global rate. The interact cue takes precedence
    // over the manager's ordinary clip multiplier.
    Pose update(clips::Bank const* bank, Selection key, Name id, int tick, float partial,
                float rate, Input input, bool potionMesh=false,potions::Ready::Pose const* idle=nullptr) {
        if (!potionMesh || input.left || input.kind==UseKind::Drop ||
            (idle && (!idle->active || idle->left || idle->transfer)))
            idle=nullptr;
        if (!key.actor || tick < 0 || !(partial >= 0 && partial <= 1) ||
            !(rate > 0) || !std::isfinite(rate) || !bank) {
            cancel();
            return {};
        }
        if (last >= 0 && (key != owner || tick < last)) {
            cancel();
            acceptFrom = tick;
            seen = -1;
        }
        last = tick;
        owner = key;
        auto clip = find(*bank,action.name,action.left);
        if (action.name.starts_with("throw_potions_") &&
            (!potionMesh || !potions::find(*bank,action.name))) clip = nullptr;
        if (!clip || action.left != input.left) {
            cancel();
            clip = nullptr;
        }
        if (input.triggerTick >= acceptFrom && input.triggerTick > seen && input.triggerTick <= tick) {
            seen = input.triggerTick;
            auto name = select(id,input.kind,input.left,input.fallback);
            if (name=="throw_item" && input.kind!=UseKind::Drop && potionMesh) {
                auto alternate=potions::throwing(id,input.left);
                if (potions::find(*bank,alternate)) name=alternate;
            }
            auto next = find(*bank,name,input.left);
            if (next && tick-seen <= (input.fallback ? 18 : 25)) {
                auto previous = clip ? sample(*bank,*clip,seen,idle) : Pose{};
                if (!previous.active && idle && name=="throw_potions_right") {
                    previous.hand=idle->hand;
                    previous.support=idle->support;
                }
                float speed = name == "interact" ? next->speed :
                    name.starts_with("throw_potions_") ? next->speed*potions::speed(rate) :
                    (name == "throw_item" || name.starts_with("set_fire_") || name == "mining_use_foward_2")
                        ? 5.5f*rate : next->speed*rate;
                if (!std::isfinite(speed) || speed <= 0) { cancel(); return {}; }
                float entrance = .2f/speed;
                if (previous.active && previous.name == name) entrance = .15f;
                else if (previous.dual) entrance = .12f;
                action = {name,seen,speed,entrance,input.left,
                    name.starts_with("shears_") || name.starts_with("set_fire_") || name.starts_with("throw_potions_"),
                    {previous.hand,previous.support}};
                clip = next;
            }
        }
        if (!clip) return {};
        auto result = sample(*bank,*clip,double(tick)+partial,
                             action.name=="throw_potions_right"?idle:nullptr);
        if (!result.active && !sample(*bank,*clip,tick).active) cancel();
        return result;
    }
};
} // namespace punchy
