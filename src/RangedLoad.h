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

    // The use timer can clear a tick before the stack update, and the next
    // tick can render before that update lands. Never infer ammo or a shot.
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
        if (key!=finishing || stack!=finishingStack || tick<finishingTick || tick-finishingTick>2) {
            finishingTick=-1;
            return false;
        }
        return tick>finishingTick;
    }
    // F5 has no first-person load clip. Its last two pull stages can
    // identify a finished draw only while the use timer is still live.
    bool worldPull(Selection key,int stack,int tick,int remaining,int frame,bool emptyIcon) {
        bool finishingNow=remaining==1 && (frame==6 || frame==7);
        bool awaiting=remaining==0 && emptyIcon && (frame==4 || frame<0);
        return finalPull(key,stack,tick,remaining,finishingNow,finishingNow || awaiting);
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
