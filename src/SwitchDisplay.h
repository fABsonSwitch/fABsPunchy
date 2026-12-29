#pragma once
#include "Ownership.h"

namespace punchy {
// Bedrock normally updates its first-person model after the third tick.
// A second scroll during lowering or an accepted action can bring the
// selected item forward. This decision never changes the inventory.
struct SwitchDisplay {
    using Token = std::int64_t;
    Selection target{};
    Token token{-1};
    int last{-1}, since{-1};
    bool forced{};
    Owner provider{};
    void const* world{};

    bool select(Selection held, Token selected, Token rendered, int tick,
                void const* level, Owner owner, bool action, bool allowed) {
        if (!allowed || !held.actor || !level || tick<0 || held.slot<0 ||
            (owner!=Owner::Standalone && owner!=Owner::Build && owner!=Owner::Idle)) {
            *this={};
            return false;
        }
        bool reset=last<0 || tick<last || tick-last>4 || !sameEquipProvider(provider,owner) ||
            world!=level || held.actor!=target.actor || held.dimension!=target.dimension;
        bool changed=!reset && (target.slot!=held.slot || token!=selected);
        if(reset) {
            since=-1;
            forced=false;
        } else if(changed) {
            // Only skip lowering if the preceding selection hasn't reached
            // the hand. A change during raising starts a fresh lower.
            forced=since>=0 && tick-since<=5 && rendered!=token;
            since=tick;
        }
        target=held;
        token=selected;
        provider=owner;
        world=level;
        last=tick;
        if(rendered==selected) {
            forced=false;
            since=-1;
            return false;
        }
        if(action) {
            forced=true;
            since=tick;
        }
        if (since<0 || tick-since>12) {
            since=-1;
            forced=false;
            return false;
        }
        return forced || tick-since>=3;
    }
};
} // namespace punchy
