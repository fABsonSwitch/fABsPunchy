#pragma once
#include "AcceptedUse.h"
#include "AnimationMix.h"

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
    bool hornLatched{};
    void cancel() {
        // This dispatch owns single-delivery events. Keeping the previous
        // selection here would reject a new event first rendered a tick late.
        playback={};
        source={};
        last=-1;
    }
    static bool matches(Hand const& hand, Event const& event) {
        bool held = (hand.held==event.before && hand.aux==event.aux) ||
                    (hand.held==event.after && hand.aux==event.resultAux);
        return held && (hand.drawn==event.before || hand.drawn==event.after);
    }
    Frame update(clips::Bank const* bank, unsigned slot, Owner owner, int tick, float partial,
                 float rate, Hand const& main, Hand off, bool allowed,
                 bool (*potionModel)(std::string_view,bool)=nullptr,
                 std::optional<bool> activeHornLeft=std::nullopt,bool useHeld=false,
                 potions::Ready const* ready=nullptr,mix::Scope const* mixFrame=nullptr) {
        if (!useHeld) hornLatched=false;
        off.held.slot=off.drawn.slot=0;
        auto event=take(slot,main.held,tick);
        auto other=take(slot,off.held,tick,true);
        // Punchy consumes the most recent confirmed use first. Client
        // ticks can contain both hands, so retain callback order on ties.
        if (other && (!event || (other->input.fallback!=event->input.fallback ?
            !other->input.fallback : other->order>event->order))) event=std::move(other);
        if (!allowed || !bank || (owner!=Owner::Standalone && owner!=Owner::Build && owner!=Owner::Idle)) {
            if (last>=0) cancel();
            return {};
        }
        if (last>=0 && (tick<last || tick-std::int64_t(last)>4 || source.owner!=owner)) cancel();
        // A real native horn use can start without a successful air callback.
        // Only a matching in-use stack and held input can fill in that event.
        // One press owns one note even when the clip ends before release.
        constexpr auto horn="minecraft:goat_horn";
        if (hornLatched && event && event->id==horn) event.reset();
        if (activeHornLeft && useHeld && !hornLatched) {
            bool left=*activeHornLeft;
            auto const& hand=left?off:main;
            if (hand.held.actor && hand.held.item!=-1 && hand.held==hand.drawn &&
                (!event || event->id!=horn || event->input.left!=left)) {
                event.emplace();
                event->before=event->after=hand.held;
                event->id=horn;
                event->input={tick,UseKind::Air,left,false};
                event->subclient=slot;
                event->aux=event->resultAux=hand.aux;
                event->owner=owner;
                event->accepted=true;
            }
        }
        if (event && event->owner==owner && matches(event->input.left?off:main,*event)) {
            if (last>=0 && (event->input.left!=source.input.left || event->before!=source.before))
                playback={};
            source=std::move(*event);
            if (source.id==horn && useHeld) hornLatched=true;
        } else if (last<0) return {};
        bool left=source.input.left;
        observeEmptyResult(source,left?off.held:main.held,tick);
        if (source.subclient!=slot || !matches(left?off:main,source) ||
            (activeHornLeft && (left!=*activeHornLeft || source.id!="minecraft:goat_horn"))) {
            cancel();
            return {};
        }
        last=tick;
        // The last projectile may leave the hand before its first frame.
        // Java resolves the throw from the used or dropped stack snapshot.
        // Restore that hand's pack only for this use, never for a new slot.
        std::optional<mix::Scope> lastThrow;
        if (mixFrame && mixFrame->catalogue && mixFrame->bank==bank && source.before.item!=-1 &&
            (left?off:main).drawn.item==-1 &&
            UsePlayback::select(source.id,source.input.kind,left)=="throw_item") {
            auto& original=lastThrow.emplace(mixFrame->catalogue,mixFrame->prefs,bank);
            original.hands[!left]=mixFrame->hands[!left];
            original.use(source.id,left,false);
        }
        bool potion=potionModel && !potions::throwing(source.id,left).empty() && potionModel(source.id,left);
        // The right-hand bottle raise holds its final grip. Blend from and
        // back to that item-specific pose only while the bottle remains.
        // A final throw, occupied support hand or drop still returns to rest.
        potions::Ready::Pose idle;
        if (potion && !left && ready && ready->owner==source.before && ready->aux==source.aux &&
            main.held==source.before && off.held.item==-1 && off.drawn.item==-1 &&
            source.input.kind!=UseKind::Drop) {
            auto preview=*ready;
            idle=preview.update(bank,source.before,source.aux,source.id,false,tick,partial,rate,true);
        }
        auto pose=playback.update(bank,source.before,source.id,tick,partial,rate,source.input,potion,
                                  idle.active?&idle:nullptr);
        if (!playback.playing()) cancel();
        return {pose,left};
    }
};
} // namespace punchy::client::uses
