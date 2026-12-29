#pragma once
#include "AcceptedUse.h"

namespace punchy::client::uses {
// Only one accepted action can own both arms. A new action on the
// opposite hand interrupts the previous one. Stay on the source key
// when Bedrock consumes the last item before its first rendered frame.
struct Dispatch {
    struct Hand {
        Selection held{}, drawn{};
        int aux{-1};
    };
    struct Frame {
        UsePlayback::Pose pose{};
        bool left{};
    };
    UsePlayback playback;
    Event source{};
    int last{-1};
    void cancel() {
        playback.cancel();
        source={};
        last=-1;
    }
    static bool matches(Hand const& hand, Event const& event) {
        bool held = (hand.held==event.before && hand.aux==event.aux) ||
                    (hand.held==event.after && hand.aux==event.resultAux);
        return held && (hand.drawn==event.before || hand.drawn==event.after);
    }
    Frame update(clips::Bank const* bank, unsigned slot, Owner owner, int tick, float partial,
                 float rate, Hand const& main, Hand const& off, bool allowed,
                 bool (*potionModel)(std::string_view,bool)=nullptr) {
        auto event=take(slot,main.held,tick);
        auto other=take(slot,off.held,tick,true);
        if (other && (!event || other->input.triggerTick>event->input.triggerTick)) event=std::move(other);
        if (!allowed || !bank || (owner!=Owner::Standalone && owner!=Owner::Build && owner!=Owner::Idle)) {
            if (last>=0) cancel();
            return {};
        }
        if (last>=0 && (tick<last || tick-std::int64_t(last)>4 || source.owner!=owner)) cancel();
        if (event && event->owner==owner && matches(event->input.left?off:main,*event)) {
            if (last>=0 && (event->input.left!=source.input.left || event->before!=source.before))
                playback={};
            source=std::move(*event);
        } else if (last<0) return {};
        observeDropResult(source,main.held,tick);
        bool left=source.input.left;
        if (source.subclient!=slot || !matches(left?off:main,source)) {
            cancel();
            return {};
        }
        last=tick;
        auto pose=playback.update(bank,source.before,source.id,tick,partial,rate,source.input,
                                  potionModel && !potions::throwing(source.id,left).empty() &&
                                  potionModel(source.id,left));
        if (!playback.playing()) cancel();
        return {pose,left};
    }
};
} // namespace punchy::client::uses
