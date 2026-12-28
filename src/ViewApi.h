#pragma once
#include <stdint.h>

// Optional Windows x64 ABI. Calls may arrive on render and input threads.
// Read a snapshot only, without calling back into the querying mod.
#ifdef __cplusplus
extern "C" {
#endif

// fABsPunchyMoves.dll can export PunchyMoves_ViewV1 with this signature.
// Return a bit mask for the exact local player and simulation tick.
// Disabled or stale providers return 0. Body and camera are independent.
enum PunchyMovesView {
    PunchyMovesBody = 1,
    PunchyMovesCamera = 2,
    PunchyMovesHandSway = 4,
    PunchyMovesHands = 8
};
typedef uint32_t (*PunchyMovesViewFn)(uint32_t subclient, uint64_t actor, int32_t tick);

// Optional Punchy_AutoPerspectiveV1 returns 1 for rear-view combat,
// 0 to preserve perspective. The combat provider owns the switch.
typedef int (*PunchyAutoPerspectiveFn)(void);

// fABsPunchy.dll exports Punchy_EpicModeV1. A body or camera provider can
// consult this independent query without calling its own view function.
// Negative means the Epic Fight provider is present without a usable signal.
enum PunchyEpicMode {
    PunchyEpicUnknown = -1,
    PunchyEpicInactive = 0,
    PunchyEpicActive = 1
};
typedef int32_t (*PunchyEpicModeFn)(void);

#ifdef __cplusplus
}
#endif
