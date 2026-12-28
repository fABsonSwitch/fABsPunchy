#pragma once
#include "Motion.h"

namespace punchy {
enum class Owner { Standalone, Build, Combat, Legacy };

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
    bool enter(Owner next) {
        if (next != owner) swing = {};
        owner = next;
        return owner == Owner::Standalone || owner == Owner::Build;
    }
};
} // namespace punchy
