// Independent consumer. Includes only the public header and Windows SDK.
#include "../include/fABsPunchy/ItemApi.h"
#include <windows.h>
#include <assert.h>
#include <math.h>
#include <string.h>

static PunchyRegisterGripFn bindItem;
static PunchyRemoveGripsFn removeItems;
static PunchyItemPoseFn readPose;

__declspec(dllexport) void RunProvider(int stage) {
    const char* owner = "example_models";
    const char* id = "example:tools/hammer";
    PunchyItemPoseV1 pose = {0};
    pose.size = sizeof(pose);
    if (stage == 0) {
        HMODULE mod = GetModuleHandleW(NULL);
        FARPROC reg = GetProcAddress(mod,"Punchy_RegisterGripV1");
        FARPROC del = GetProcAddress(mod,"Punchy_RemoveGripsV1");
        FARPROC get = GetProcAddress(mod,"Punchy_ItemPoseV1");
        assert(reg && del && get);
        memcpy(&bindItem,&reg,sizeof(reg));
        memcpy(&removeItems,&del,sizeof(del));
        memcpy(&readPose,&get,sizeof(get));
        PunchyGripV1 spec = {sizeof(spec),PunchyItemHammer,{4,0,-8},{0,0,90},2};
        assert(!bindItem(owner,"hammer",&spec));
        assert(!bindItem(owner,"minecraft:shield",&spec));
        assert(!bindItem(owner,"minecraft:air",&spec));
        assert(!bindItem(owner,"example:*",&spec));
        assert(bindItem(owner,id,&spec));
        assert(!bindItem("different_mod",id,&spec));
        assert(bindItem(owner,"minecraft:stick",&spec));
        spec.scale = NAN;
        assert(!bindItem(owner,id,&spec));
        spec.scale = 1;
        spec.size--;
        assert(!bindItem(owner,id,&spec));
        assert(!readPose(owner,id,&pose));
    } else if (stage == 1) {
        assert(!readPose("different_mod",id,&pose));
        assert(!readPose(owner,"minecraft:stick",&pose));
        pose.size--;
        assert(!readPose(owner,id,&pose));
        pose.size++;
        assert(readPose(owner,id,&pose));
        assert(pose.actor == 0x100000002ULL && pose.subclient == 2 && pose.tick == 145);
        assert(pose.inspecting && pose.socket[12] == 1 && pose.model[12] == 1.25f);
        assert(pose.model[14] == 2.5f && fabsf(pose.model[1]-2) < .0001f);
    } else {
        assert(!readPose(owner,id,&pose));
        assert(removeItems("different_mod") == 0);
        assert(removeItems(owner) == 2);
        assert(removeItems(owner) == 0);
    }
}
