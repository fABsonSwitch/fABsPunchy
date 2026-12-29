#pragma once
#include "UsePlayback.h"
#include <array>
#include <atomic>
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
    bool accepted{}, swing{};
};

inline bool sameHand(Selection const& a, Selection const& b) {
    return a.actor && a.actor==b.actor && a.dimension==b.dimension && a.slot==b.slot;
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
    std::mutex lock;
    static constexpr unsigned bit(unsigned slot,bool left){return 1u << (slot*2+unsigned(left));}
public:
    bool record(Event event, bool continuous) {
        auto const& input=event.input;
        if (!event.accepted || continuous || event.subclient>=events.size() || input.triggerTick<0 ||
            !sameHand(event.before,event.after) ||
            (event.id.empty() && (input.kind==UseKind::Air || input.kind==UseKind::Drop)) ||
            UsePlayback::select(event.id,input.kind,input.left,input.fallback).empty()) return false;
        std::lock_guard guard(lock);
        auto& entry=events[event.subclient][input.left];
        if (entry.tick==input.triggerTick && sameHand(entry.last,event.before)) return false;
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
