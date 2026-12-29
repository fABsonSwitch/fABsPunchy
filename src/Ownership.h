#pragma once
#include "Motion.h"
#include "ViewApi.h"

namespace punchy {
enum class Owner { Standalone, Build, Idle, Combat, Legacy, Moves };

// Epic Fight controls the mode in both cases. Punchy still owns the
// same first-person hands in build mode and an idle combat view.
constexpr bool sameEquipProvider(Owner a,Owner b) {
    return a==b || (a==Owner::Build && b==Owner::Idle) || (a==Owner::Idle && b==Owner::Build);
}

// Epic Fight releases both wrists together. Keep its held-item rig
// when Punchy's held hands are disabled. Bare fists still animate.
constexpr bool acceptsEpicHands(bool showArms, Grip main, Grip off) {
    if (main == Grip::Reserved || off == Grip::Reserved) return false;
    return showArms || (main == Grip::Fist && off == Grip::Fist);
}

struct View {
    Owner owner{};
    bool sway{true};
};

struct Selection {
    std::uint64_t actor{};
    int dimension{}, slot{}, item{};
    bool operator==(Selection const&) const = default;
};

using QueryCombat = int (*)();
inline Owner resolve(bool installed, QueryCombat query) {
    if (!installed) return Owner::Standalone;
    if (!query) return Owner::Legacy;
    return query() == 0 ? Owner::Build : Owner::Combat;
}

// Caller serializes a slot's input and render snapshots. Discard the
// previous action when the provider changes or captures the hands.
struct HandState {
    Owner owner{Owner::Standalone};
    Swing swing{};
    Selection selected{};
    int lastTick{-1};
    bool enter(Owner next, Selection now, int tick) {
        if (now != selected || tick < lastTick) swing = {};
        lastTick = tick;
        selected = now;
        return enter(next);
    }
    void accept(Swing event) {
        auto interval = std::int64_t(event.tick) - swing.tick;
        if (event.actor == swing.actor && event.action == Action::Mine &&
            swing.action == Action::Mine && interval >= 0 && interval <= 8)
            event.firstTick = swing.firstTick;
        swing = event;
    }
    bool enter(Owner next) {
        if (next != owner) swing = {};
        owner = next;
        return owner == Owner::Standalone || owner == Owner::Build || owner == Owner::Idle;
    }
};
} // namespace punchy
