#pragma once
#include <stdint.h>

// Optional Windows x64 exports. Resolve from the already loaded fABsPunchy.dll.
// All strings are null-terminated ASCII. No callbacks or game objects cross DLLs.
#ifdef __cplusplus
extern "C" {
#endif

enum PunchyItemStyle {
    PunchyItemAuto, PunchyItemGeneral, PunchyItemBlade, PunchyItemHammer,
    PunchyItemPick, PunchyItemShovel
};
typedef struct PunchyGripV1 {
    uint32_t size, style;
    float offset[3];       // Local sixteenths of a block
    float degrees[3];      // X, Y, Z, applied as T * Rz * Ry * Rx * S
    float scale;           // Uniform, 1 for full size
} PunchyGripV1;

typedef struct PunchyItemPoseV1 {
    uint32_t size, subclient;
    uint64_t actor;
    int32_t tick;
    uint32_t inspecting;
    float socket[16];      // Animated item pivot including the player's editor adjustments
    float model[16];       // Socket times the registered model transform
} PunchyItemPoseV1;

// First registration wins. The same provider can update it. Return 1 on success.
typedef int32_t (*PunchyRegisterGripFn)(const char* provider, const char* item, const PunchyGripV1*);
// Returns the number of removed grips. Call before unloading the provider.
typedef uint32_t (*PunchyRemoveGripsFn)(const char* provider);
// Main-hand render thread only. Check actor, subclient and tick before drawing.
// Initialise size first. On failure the output is untouched. Never cache a pose.
typedef int32_t (*PunchyItemPoseFn)(const char* provider, const char* item, PunchyItemPoseV1*);

#ifdef __cplusplus
}
#endif
