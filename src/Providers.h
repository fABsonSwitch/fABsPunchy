#pragma once

#include "Ownership.h"
#include <Windows.h>
#include <bit>

namespace punchy {
// GetModuleHandleEx increments the loaded module's reference count until
// the query returns. Do not load optional mods or hold their entry points.
class LoadedModule {
    HMODULE module{};
public:
    explicit LoadedModule(wchar_t const* name) { GetModuleHandleExW(0, name, &module); }
    ~LoadedModule() { if (module) FreeLibrary(module); }
    LoadedModule(LoadedModule const&) = delete;
    LoadedModule& operator=(LoadedModule const&) = delete;
    explicit operator bool() const { return module != nullptr; }
    template <typename Fn>
    Fn find(char const* name) const {
        return module ? std::bit_cast<Fn>(GetProcAddress(module, name)) : nullptr;
    }
};

// Actor zero asks Epic Fight which editor or selection wheel owns
// keyboard input. A visible wheel can leave native gameplay focused.
inline bool epicModal() {
    LoadedModule epic(L"fABsEpicFight.dll");
    using Query=std::uint32_t (*)(std::uint32_t,std::uint64_t);
    auto active=epic.find<Query>("EpicFight_CameraV1");
    return active && (active(0,0)&2u);
}

inline Owner epicOwner() {
    LoadedModule epic(L"fABsEpicFight.dll");
    return resolve(bool(epic), epic.find<QueryCombat>("EpicFight_InCombatV1"));
}

inline View viewFor(std::uint32_t slot, std::uint64_t actor, int tick) {
    LoadedModule epic(L"fABsEpicFight.dll");
    auto owner = resolve(bool(epic), epic.find<QueryCombat>("EpicFight_InCombatV1"));
    if (owner == Owner::Combat) {
        using QueryView = int (*)(std::uint32_t, std::uint64_t);
        auto view = epic.find<QueryView>("EpicFight_OwnsViewV1");
        if (view && view(slot, actor) == 0) owner = Owner::Idle;
    }
    if (owner == Owner::Combat || owner == Owner::Legacy) return {owner};
    LoadedModule moves(L"fABsPunchyMoves.dll");
    if (!moves) return {owner};
    auto query = moves.find<PunchyMovesViewFn>("PunchyMoves_ViewV1");
    if (!query) return {Owner::Moves};
    auto flags = query(slot, actor, tick);
    if ((flags & PunchyMovesHands) || (flags & ~std::uint32_t{15})) return {Owner::Moves};
    return {owner, (flags & PunchyMovesHandSway) == 0};
}

// A combat view can release the wrists without releasing the camera.
// Match the optional Epic Fight and Moves queries independently of the
// first-person hand decision. Never call a provider under the swing lock.
inline bool mountCameraAvailable(std::uint32_t slot,std::uint64_t actor,int tick) {
    LoadedModule epic(L"fABsEpicFight.dll");
    if (epic) {
        using CameraQuery=std::uint32_t (*)(std::uint32_t,std::uint64_t);
        auto mode=epic.find<QueryCombat>("EpicFight_InCombatV1");
        auto query=epic.find<CameraQuery>("EpicFight_CameraV1");
        if (!mode || mode()!=0 || (query && query(slot,actor))) return false;
    }
    LoadedModule moves(L"fABsPunchyMoves.dll");
    if (!moves) return true;
    auto query=moves.find<PunchyMovesViewFn>("PunchyMoves_ViewV1");
    if (!query) return false;
    constexpr std::uint32_t allow=PunchyMovesBody | PunchyMovesHandSway;
    return (query(slot,actor,tick)&~allow)==0;
}
} // namespace punchy
