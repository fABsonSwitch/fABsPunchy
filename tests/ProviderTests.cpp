#include "Providers.h"
#include <cstdio>
#include <cstdlib>
#include <filesystem>

using namespace punchy;
namespace {
void check(bool ok, char const* name) {
    if (!ok) {
        std::fprintf(stderr, "FAIL %s\n", name);
        std::exit(1);
    }
    std::printf("PASS %s\n", name);
}

HMODULE fixture(wchar_t const* path) {
    auto file = std::filesystem::absolute(std::filesystem::path("build/fixtures") / path);
    auto module = LoadLibraryExW(file.c_str(), nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!module) std::exit(2);
    return module;
}
}

int main() {
    auto blade = gripFor("epicfight:iron_longsword"), dagger = gripFor("epicfight:iron_dagger");
    auto bare = gripFor("minecraft:air");
    check(acceptsEpicHands(true, blade, dagger) && acceptsEpicHands(true, blade, bare),
          "supported idle weapons can use Punchy hands");
    check(!acceptsEpicHands(false, blade, dagger) && !acceptsEpicHands(false, blade, bare) &&
          !acceptsEpicHands(false, bare, dagger), "Show arms off keeps held wrists with Epic Fight");
    check(acceptsEpicHands(false, bare, gripFor("")), "Show arms affects held items only");
    check(!acceptsEpicHands(true, gripFor("epicfight:glove"), bare) &&
          !acceptsEpicHands(true, blade, gripFor("minecraft:shield")), "special wrists stay together");
    check(viewFor(1, 44, 22).owner == Owner::Standalone, "both optional modules absent");
    check(mountCameraAvailable(1,44,20),"standalone mount camera");
    auto moves = fixture(L"fABsPunchyMoves.dll");
    auto body = viewFor(1, 44, 20);
    check(body.owner == Owner::Standalone && body.sway, "body and camera leave the hand pass alone");
    check(!mountCameraAvailable(1,44,20) && mountCameraAvailable(1,44,21) &&
          !mountCameraAvailable(1,44,22) && !mountCameraAvailable(1,44,23) &&
          mountCameraAvailable(0,44,20),"Moves camera and hand ownership, unknown flags and slot isolation");
    auto gait = viewFor(1, 44, 21);
    check(gait.owner == Owner::Standalone && !gait.sway, "Moves can suppress duplicate movement sway only");
    check(viewFor(1, 44, 22).owner == Owner::Moves, "Moves hand takeover");
    check(viewFor(1, 44, 23).owner == Owner::Moves, "unknown flags conservatively yield");
    check(viewFor(0, 44, 22).owner == Owner::Standalone && viewFor(1, 45, 22).owner == Owner::Standalone,
          "claims stay with their subclient and actor");
    auto epic = fixture(L"fABsEpicFight.dll");
    auto set = std::bit_cast<void (*)(int)>(GetProcAddress(epic, "SetMode"));
    if (!set) return 3;
    check(viewFor(1, 44, 20).owner == Owner::Build, "Epic Fight loaded later in build mode");
    check(viewFor(1, 44, 22).owner == Owner::Moves, "build mode respects a first-person claim");
    set(1);
    check(viewFor(1, 44, 22).owner == Owner::Combat, "battle wins over simultaneous claims");
    set(3);
    check(!mountCameraAvailable(1,44,21) && mountCameraAvailable(0,44,21),"Epic shoulder camera ownership");
    set(4);
    check(!mountCameraAvailable(0,44,21),"Epic camera editor");
    set(2);
    check(!mountCameraAvailable(1,44,21),"idle combat releases wrists only");
    check(viewFor(1, 44, 20).owner == Owner::Idle, "idle battle restores Punchy");
    check(viewFor(1, 44, 22).owner == Owner::Moves, "idle battle respects Moves hand ownership");
    check(viewFor(0, 44, 20).owner == Owner::Combat && viewFor(1, 54, 20).owner == Owner::Combat,
          "battle handoff matches the active local player");
    set(1);
    FreeLibrary(moves);
    check(!GetModuleHandleW(L"fABsPunchyMoves.dll") && viewFor(1, 44, 21).owner == Owner::Combat,
          "unloading Moves in battle does not release Epic Fight");
    set(0);
    check(viewFor(1, 44, 22).owner == Owner::Build, "build mode resumes immediately");
    moves = fixture(L"fABsPunchyMoves.dll");
    check(viewFor(1, 44, 22).owner == Owner::Moves, "Epic Fight first load order and Moves reload");
    FreeLibrary(epic);
    check(viewFor(1, 44, 20).owner == Owner::Standalone, "no Epic Fight pointer retained after unload");
    FreeLibrary(moves);
    check(mountCameraAvailable(1,44,20),"mount camera resumes after provider unload");
    auto legacy = fixture(L"legacy/fABsEpicFight.dll");
    check(!mountCameraAvailable(1,44,21),"unknown combat mode keeps the camera");
    check(viewFor(1, 44, 21).owner == Owner::Legacy, "legacy Epic Fight DLL leaves hands untouched");
    FreeLibrary(legacy);
    legacy = fixture(L"legacy/fABsPunchyMoves.dll");
    check(viewFor(1, 44, 21).owner == Owner::Moves, "unknown Moves provider leaves hands untouched");
    FreeLibrary(legacy);
    check(viewFor(1, 44, 22).owner == Owner::Standalone, "all providers released");
}
