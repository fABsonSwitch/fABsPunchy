#include "ViewApi.h"

#ifdef TEST_EPIC
static int mode{};
extern "C" __declspec(dllexport) int EpicFight_InCombatV1() { return mode == 1 || mode == 2; }
extern "C" __declspec(dllexport) uint32_t EpicFight_CameraV1(uint32_t slot,uint64_t actor) {
    return (mode==3 && slot==1 && actor==44) ? 1u : mode==4 ? 2u : 0u;
}
extern "C" __declspec(dllexport) int EpicFight_OwnsViewV1(uint32_t slot, uint64_t actor) {
    return mode == 2 && slot == 1 && actor == 44 ? 0 : 1;
}
extern "C" __declspec(dllexport) void SetMode(int next) { mode = next; }
#elif defined(TEST_MOVES)
extern "C" __declspec(dllexport) uint32_t PunchyMoves_ViewV1(uint32_t slot, uint64_t actor, int32_t tick) {
    if (slot != 1 || actor != 44) return 0;
    if (tick == 21) return PunchyMovesHandSway;
    if (tick == 22) return PunchyMovesHands;
    if (tick == 23) return 0x100;
    return PunchyMovesBody | PunchyMovesCamera;
}
#else
extern "C" __declspec(dllexport) int LegacyOnly() { return 1; }
#endif
