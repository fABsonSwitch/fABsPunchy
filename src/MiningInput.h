#pragma once
#include "Ownership.h"
#include <chrono>
#include <string_view>

namespace punchy {
// Convert Bedrock's repeating swing observations into mining starts,
// continuations and visual attack triggers. No gameplay inputs are sent.
class MiningInput {
    using Clock = std::chrono::steady_clock;
    Selection owner{};
    Clock::time_point lastRecord{}, lastTarget{};
    int last{-1}, seen{-1}, combo{-1};
    bool destroying{}, pendingStart{}, inGesture{}, recorded{}, targeted{};

public:
    struct Input {
        int swingTick{-1}, attackTick{-1};
        bool held{}, digging{}, target{}, disabled{};
    };
    struct Events {
        int start{-1}, strike{-1};
        bool recentTarget{}, recentChain{};
    };

    // Stock item.SWORD explicitly overrides its mining_v2 animation.
    static constexpr bool disabled(std::string_view id) {
        return id.starts_with("minecraft:") && id.ends_with("_sword");
    }

    Events update(Selection key, int tick, Clock::time_point now, Input input) {
        using namespace std::chrono_literals;
        if (!key.actor || tick < 0) {
            *this = {};
            return {};
        }
        if (owner != key || tick < last) {
            *this = {};
            owner = key;
        }
        bool fresh = input.swingTick > seen && input.swingTick <= tick &&
                     input.swingTick >= (last < 0 ? tick-1 : last);
        if (fresh) seen = input.swingTick;
        bool began = input.digging && !destroying;
        // Mine may arrive just before the flag. Count them as one start,
        // even if the block is gone by the next render tick.
        bool trigger = !pendingStart && ((began && input.target) || (fresh && !destroying));
        pendingStart = input.held && !input.digging && (pendingStart || trigger);
        if (fresh || (input.digging && (began || tick != last))) {
            recorded = true;
            lastRecord = now;
            if (input.target) {
                targeted = true;
                lastTarget = now;
            }
        }
        Events result;
        result.recentTarget = targeted && now-lastTarget <= 90ms;
        result.recentChain = recorded && now-lastRecord <= 180ms;
        if (input.disabled) {
            // A real attack already owns its tick. Do not enqueue a second
            // strike for the same press when a destruction flag follows it.
            if (input.attackTick > combo && input.attackTick <= tick && input.attackTick >= tick-1) {
                combo = input.attackTick;
                inGesture = true;
            }
            bool repeat = input.digging && input.held && input.target &&
                          (combo < 0 || tick-combo >= 6);
            if (combo != tick && ((trigger && !inGesture) || repeat)) {
                result.strike = combo = tick;
                inGesture = true;
            }
        } else if (trigger) {
            result.start = fresh ? input.swingTick : tick;
        }
        if (!input.held) inGesture = false;
        destroying = input.digging;
        last = tick;
        return result;
    }
};
} // namespace punchy
