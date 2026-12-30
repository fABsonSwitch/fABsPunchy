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
    int hitX{}, hitY{}, hitZ{};
    unsigned face{6};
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
    // A Creative block or air use can return false with an unchanged stack.
    // It cannot own a pose until a matching, locally owned shot appears.
    std::array<std::optional<Event>,4> shots{};
    std::atomic_uint waiting{};
    std::atomic_uint ready{};
    std::uint64_t order{};
    std::mutex lock;
    static constexpr unsigned bit(unsigned slot,bool left){return 1u << (slot*2+unsigned(left));}
    void forget(unsigned slot) {
        shots[slot].reset();
        waiting.fetch_and(~(1u<<slot));
    }
public:
    bool awaitingShot() const {return waiting.load()!=0;}
    void awaitShot(Event event) {
        auto slot=event.subclient;
        auto const& input=event.input;
        if (input.left) event.before.slot=event.after.slot=0;
        if (slot>=shots.size() || event.accepted || input.fallback || input.triggerTick<0 ||
            (input.kind!=UseKind::Air && input.kind!=UseKind::Block) ||
            UsePlayback::select(event.id,input.kind,input.left)!="throw_item" ||
            !event.before.actor || event.before!=event.after || event.aux!=event.resultAux) return;
        std::lock_guard guard(lock);
        for (auto const& hand:events[slot]) if (hand.tick==input.triggerTick) return;
        // Pointing at a block can yield a block callback followed by an
        // air callback for the very same projectile. Retain a single intent.
        if (shots[slot] && shots[slot]->input.triggerTick==input.triggerTick &&
            shots[slot]->input.left==input.left && shots[slot]->before==event.before &&
            shots[slot]->aux==event.aux) return;
        shots[slot]=std::move(event);
        waiting.fetch_or(1u<<slot);
    }
    bool confirmShot(unsigned slot,int tick,std::string_view id,Selection main,int mainAux,Selection off,int offAux) {
        if (slot>=shots.size() || !(waiting.load()&(1u<<slot))) return false;
        std::lock_guard guard(lock);
        if (!shots[slot] || shots[slot]->id!=id) return false;
        auto event=std::move(*shots[slot]);
        forget(slot);
        off.slot=0;
        auto const& input=event.input;
        if (tick<input.triggerTick || tick-input.triggerTick>3 ||
            (input.left?off:main)!=event.before || (input.left?offAux:mainAux)!=event.aux) return false;
        event.accepted=true;
        return publish(std::move(event));
    }
    bool record(Event event, bool continuous) {
        auto const& input=event.input;
        // The offhand has one physical slot independent of hotbar selection.
        if (input.left) event.before.slot=event.after.slot=0;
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
        // A throw can leave the same stack or an empty hand. A
        // replacement weapon must never inherit its throw and grip scale.
        if (UsePlayback::select(event.id,input.kind,input.left)=="throw_item" && event.after.item!=-1 &&
            (event.after!=event.before || event.resultAux!=event.aux)) return false;
        std::lock_guard guard(lock);
        return publish(std::move(event));
    }
private:
    bool publish(Event event) {
        auto const& input=event.input;
        auto& entry=events[event.subclient][input.left];
        if (entry.tick==input.triggerTick && sameHand(entry.last,event.before) &&
            !(entry.pending && entry.pending->input.fallback && !input.fallback)) return false;
        event.order=++order;
        if (shots[event.subclient]) forget(event.subclient);
        entry.tick=input.triggerTick;
        entry.last=event.before;
        auto present=bit(event.subclient,input.left);
        entry.pending=std::move(event);
        ready.fetch_or(present);
        return true;
    }
public:
    std::optional<Event> take(unsigned subclient, Selection hand, int tick, bool left) {
        if (subclient>=events.size() || (!(ready.load()&bit(subclient,left)) &&
            !(waiting.load()&(1u<<subclient)))) return {};
        std::lock_guard guard(lock);
        if (left) hand.slot=0;
        auto const& shot=shots[subclient];
        if (shot && (tick<shot->input.triggerTick || tick-shot->input.triggerTick>3 ||
            (shot->input.left==left && hand!=shot->before))) forget(subclient);
        if (!(ready.load()&bit(subclient,left))) return {};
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
        forget(slot);
        ready.fetch_and(~(bit(slot,false)|bit(slot,true)));
    }
    void clear() {
        std::lock_guard guard(lock);
        events={};
        shots={};
        waiting=0;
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
