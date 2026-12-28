#pragma once
#include "ClipBank.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <string_view>

namespace punchy {
// Stock Punchy 3.2d tuning. Selects visual attacks only, never damage or
// gameplay cooldown. Keep one instance per player across hotbar changes.
class StrikeSelection {
    using Name = std::string_view;
    struct Entry {
        Name first, second{}, third{}, critical{};
        int size() const { return third.empty() ? (second.empty() ? 1 : 2) : 3; }
    };
    static constexpr Entry entry(Name id, bool fullBlock, bool left) {
        // A specific item wins over its kind. Keep unsupported namespaces
        // with their owner unless the caller supplies an explicit adapter.
        if (id.empty() || id == "minecraft:air") return {"new_punch_attack"};
        if (!id.starts_with("minecraft:")) return {};
        id.remove_prefix(10);
        if (id == "trident") return {"attack_3"};
        if (id == "stick") return {"attack_1","attack_3"};
        if (id == "shears") return {left ? "shears_left" : "shears_right"};
        if (id == "mace") return {"attack_mace",{},{},"attack_mace"};
        if (id == "fishing_rod") return {"attack_1"};
        if (id.ends_with("_spear")) return {"attack_spear_v2"};
        if (id.ends_with("_sword") || id.ends_with("_hoe"))
            return {"attack_1","attack_2","attack_3","attack_critical"};
        if (id.ends_with("_axe") || id.ends_with("_pickaxe") || id.ends_with("_shovel"))
            return {"attack_1","attack_2",{},"attack_critical"};
        if (id == "egg" || id == "snowball" || id == "ender_pearl" || id == "ender_eye" ||
            id == "experience_bottle" || id == "splash_potion" || id == "lingering_potion" ||
            id == "wind_charge") return {"throw_item"};
        if (fullBlock) return {"interact"};
        return {"new_punch_attack"};
    }

    static clips::Clip const* find(clips::Bank const& bank, Name name) {
        auto it = bank.clips.find(name);
        if (it == bank.clips.end()) return nullptr;
        auto const& clip = it->second;
        return clip.renderable && clip.length > 0 && clip.speed > 0 ? &clip : nullptr;
    }

    // AttackStateMachine.nextComboIndexBase tracks the size of the variation
    // list. A single-clip attack leaves both the clock and index alone.
    int comboTick{-1}, comboSize{}, index{};
    Name next(Entry const& e, int tick, bool critical) {
        int size = e.size();
        if (size == 1) return e.first;
        if (comboTick < 0 || tick < comboTick || (!critical && tick-comboTick > 30) || comboSize != size)
            index = 0;
        auto name = std::array{e.first,e.second,e.third}[index];
        index = (index+1)%size;
        comboTick = tick;
        comboSize = size;
        return name;
    }

    static constexpr double interval = 20. / 3.5;
    double deadline{-1};
    int seen{-1}, last{-1};
    double pending{-1};
    bool queuedCritical{}, throttled{}, airborneAttack{};

public:
    struct Conditions {
        float attackStrength{1}, fallDistance{};
        bool onGround{}, water{}, lava{}, climbing{}, passenger{}, sprinting{}, blind{}, fallFlying{};
    };
    struct Input {
        int triggerTick{-1}; // Latest accepted swing. Supply -1 while only advancing a queue.
        bool critical{}, fullBlock{}, left{}, onGround{true}, playing{};
    };
    struct Choice {
        Name name{};
        clips::Clip const* clip{}; // Borrowed from the supplied bank.
        bool critical{}; // Dedicated critical path, including a qualifying mace smash.
        int tick{-1};
        float multiplier{1};
    };

    // AttackActionTracker.isCriticalHit accepts air swings too. MaceItem's
    // smash predicate is checked before the normal strength and state tests.
    static constexpr bool isCritical(Name id, Conditions c) {
        if (id == "minecraft:mace" && c.fallDistance > 1.5f && !c.fallFlying) return true;
        return c.attackStrength >= .9f && !c.onGround && c.fallDistance > 0 &&
               !c.water && !c.lava && !c.climbing && !c.passenger && !c.sprinting && !c.blind;
    }

    // Use once per attack if the caller already owns visual scheduling.
    Choice select(clips::Bank const& bank, Name id, int tick, bool critical,
                  bool fullBlock = false, bool left = false) {
        auto e = entry(id,fullBlock,left);
        if (tick < 0 || e.first.empty()) return {};
        if (critical && !e.critical.empty()) {
            if (auto clip = find(bank,e.critical)) return {e.critical,clip,true,tick};
        }
        Name name = next(e,tick,critical);
        auto clip = find(bank,name);
        if (!clip) {
            name = "attack";
            clip = find(bank,name);
            if (!clip) return {};
            Name special = id == "minecraft:trident" ? "attack_trident" :
                           id == "minecraft:mace" ? "attack_mace" : "";
            if (!special.empty()) {
                if (auto replacement = find(bank,special)) return {special,replacement,false,tick};
            }
        }
        return {name,clip,false,tick};
    }

    void cancel() {
        pending = -1;
        queuedCritical = throttled = false;
    }

    // Alternatively call every rendered frame. Only a new playback returns
    // a clip. Save its name/start tick and sample with the retained bank.
    Choice update(clips::Bank const& bank, Name id, int tick, Input input) {
        if (tick < last) *this = {};
        if (tick < 0) return {};
        last = tick;
        if (input.onGround) airborneAttack = false;
        bool fresh = input.triggerTick > seen && input.triggerTick <= tick;
        auto queue = [&] {
            seen = input.triggerTick;
            if (pending < 0) pending = std::max(double(seen),std::ceil(deadline));
            throttled |= seen < deadline;
            queuedCritical |= input.critical;
        };
        bool later = fresh && pending >= 0 && pending < input.triggerTick;
        if (fresh && !later) queue();
        if (pending < 0 || tick < pending) return {};
        int start = int(pending);
        bool critical = queuedCritical, delayed = throttled;
        cancel();
        // The original suppresses a repeated airborne critical with no
        // critical clip when this fall already has a playing attack.
        bool suppress = critical && airborneAttack && input.playing && entry(id,input.fullBlock,input.left).critical.empty();
        auto choice = suppress ? Choice{} : select(bank,id,start,critical,input.fullBlock,input.left);
        if (choice.clip) {
            choice.multiplier = delayed ? 1.12f : 1.f;
            airborneAttack = !input.onGround;
            deadline = (deadline < 0 || start >= deadline+interval ? double(start) : deadline) + interval;
        }
        if (later) queue();
        return choice;
    }
};
} // namespace punchy
