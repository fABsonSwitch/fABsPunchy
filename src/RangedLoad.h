#pragma once
#include "Ownership.h"
#include <string>

namespace punchy {
// While a hotbar change lowers a crossbow, keep that crossbow's last seen
// projectile. The selected stack may already be a different crossbow.
struct RangedLoad {
    Selection seen{};
    std::string loaded;
    int last{-1};
    Selection finishing{};
    int finishingTick{-1}, finishingStack{};

    // Bedrock clears the use timer one tick before the charged stack arrives.
    // Show the taut string for just that tick. Never infer a projectile or shot.
    bool finalPull(Selection key,int stack,int tick,int remaining,bool active,bool loading) {
        if (!loading || (remaining>0 && (!active || remaining!=1))) {
            finishingTick=-1;
            return false;
        }
        if (active && remaining==1) {
            finishing=key;
            finishingStack=stack;
            finishingTick=tick;
            return false;
        }
        if (finishingTick<0) return false;
        if (key!=finishing || stack!=finishingStack || tick<finishingTick || tick-finishingTick>1) {
            finishingTick=-1;
            return false;
        }
        return tick>finishingTick;
    }
    // shown: item ID being drawn. outgoing: the old main item is still visible.
    // live: projectile in the selected stack. copy: projectile in the drawn stack.
    std::string select(Selection held,int shown,bool outgoing,int tick,
                              std::string const& live,std::string const& copy) {
        if(outgoing && last>=0 && tick>=last && tick-last<=4 && seen.actor==held.actor &&
           seen.dimension==held.dimension && seen.item==shown) {
            last=tick;
            return loaded;
        }
        auto const& value=held.item==shown?live:copy;
        if(outgoing) return value;
        seen=held;
        seen.item=shown;
        loaded=value;
        last=tick;
        return loaded;
    }
};
} // namespace punchy
