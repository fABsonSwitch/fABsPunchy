#pragma once
#include "UsePlayback.h"
#include <array>
#include <atomic>
#include <cstdint>
#include <mutex>
#include <optional>
#include <string>

namespace punchy::client::uses {
struct Event {
    Selection before{}, after{};
    std::string id;
    UsePlayback::Input input{};
    unsigned subclient{};
    int aux{-1}, resultAux{-1};
    Owner owner{};
    bool accepted{}, swing{}, lastStack{};
    std::uint64_t order{};
};

inline bool sameHand(Selection const& a, Selection const& b) {
    return a.actor && a.actor==b.actor && a.dimension==b.dimension && a.slot==b.slot;
}

// A drop, last projectile or last placed block can leave the client hand
// a few ticks after success. Never accept a replacement item or slot.
inline void observeEmptyResult(Event& event,Selection hand,int tick) {
    bool drop=event.input.kind==UseKind::Drop && !event.input.left;
    if ((drop || event.lastStack) && event.accepted &&
        event.before==event.after && event.aux==event.resultAux && sameHand(hand,event.before) &&
        hand.item==-1 && tick>=event.input.triggerTick && tick-event.input.triggerTick<=3) {
        event.after=hand;
        event.resultAux=-1;
    }
}

// Bound the lifetime of undelivered events, including across camera changes.
// Store IDs only. Neither player pointers nor mutable stacks survive the call.
class Mailbox {
    struct Entry {
        std::optional<Event> pending;
        Selection last{};
        int tick{-1};
    };
    std::array<std::array<Entry,2>,4> events{};
    std::atomic_uint ready{};
    std::uint64_t order{};
    std::mutex lock;
    static constexpr unsigned bit(unsigned slot,bool left){return 1u << (slot*2+unsigned(left));}
public:
    bool record(Event event, bool continuous) {
        auto const& input=event.input;
        // The base pack keeps one pre-use bone meal snapshot for a block
        // hit even when the client returns no success. No other failed
        // action may play, and this visual exception cannot change stacks.
        bool meal=input.fallback && input.kind==UseKind::Block && event.id=="minecraft:bone_meal" &&
                  event.before.item!=-1 && event.before==event.after && event.aux==event.resultAux;
        if ((input.fallback ? !meal : !event.accepted) || continuous ||
            event.subclient>=events.size() || input.triggerTick<0 ||
            !sameHand(event.before,event.after) ||
            (event.id.empty() && (input.kind==UseKind::Air || input.kind==UseKind::Drop)) ||
            UsePlayback::select(event.id,input.kind,input.left,input.fallback).empty()) return false;
        if (input.kind==UseKind::Drop && (input.left ||
            (event.after.item!=-1 && (event.after!=event.before || event.aux!=event.resultAux)))) return false;
        // A thrown bottle can leave the same stack or an empty hand. A
        // replacement weapon must never inherit its throw and grip scale.
        if (!potions::throwing(event.id,input.left).empty() && event.after.item!=-1 &&
            (event.after!=event.before || event.resultAux!=event.aux)) return false;
        std::lock_guard guard(lock);
        auto& entry=events[event.subclient][input.left];
        if (entry.tick==input.triggerTick && sameHand(entry.last,event.before) &&
            !(entry.pending && entry.pending->input.fallback && !input.fallback)) return false;
        event.order=++order;
        entry.tick=input.triggerTick;
        entry.last=event.before;
        auto present=bit(event.subclient,input.left);
        entry.pending=std::move(event);
        ready.fetch_or(present);
        return true;
    }
    std::optional<Event> take(unsigned subclient, Selection hand, int tick, bool left) {
        if (subclient>=events.size() || !(ready.load()&bit(subclient,left))) return {};
        std::lock_guard guard(lock);
        ready.fetch_and(~bit(subclient,left));
        auto& entry=events[subclient][left];
        if (tick<entry.tick || !sameHand(entry.last,hand)) {
            entry={};
            return {};
        }
        if (!entry.pending) return {};
        observeEmptyResult(*entry.pending,hand,tick);
        if (tick-entry.tick>3 || (entry.pending->before!=hand && entry.pending->after!=hand)) {
            entry.pending.reset();
            return {};
        }
        auto event=std::move(entry.pending);
        entry.pending.reset();
        return event;
    }
    void discard(unsigned slot) {
        if (slot>=events.size()) return;
        std::lock_guard guard(lock);
        events[slot]={};
        ready.fetch_and(~(bit(slot,false)|bit(slot,true)));
    }
    void clear() {
        std::lock_guard guard(lock);
        events={};
        ready=0;
    }
};
inline Mailbox mailbox;
inline auto take(unsigned subclient, Selection hand, int tick, bool left=false) {
    return mailbox.take(subclient,hand,tick,left);
}

// SurvivalMode delegates to GameMode. Publish only the outermost result.
// A successful inner call does not override a rejected outer action.
struct Invocation {
    inline static thread_local unsigned depth{};
    bool outer;
    Invocation() : outer(depth++==0) {}
    Invocation(Invocation const&)=delete;
    ~Invocation() { --depth; }
};
} // namespace punchy::client::uses
