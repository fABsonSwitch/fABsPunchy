#include "ItemBridge.h"
#include "ProviderControls.h"
#include <cassert>
#include <iostream>
#include <thread>
#include <windows.h>

int main(int argc,char** argv) {
    using namespace punchy::items;
    assert(argc == 2);
    auto dll = LoadLibraryA(argv[1]);
    assert(dll);
    auto proc = GetProcAddress(dll,"RunProvider");
    assert(proc);
    void (*test)(int);
    std::memcpy(&test,&proc,sizeof(test));
    test(0);
    auto model = lookup("example:tools/hammer");
    assert(model && model->grip == punchy::Grip::Hammer && !lookup("other:tools/hammer"));
    auto stick = lookup("minecraft:stick");
    assert(punchy::providers::rows.contains("example_models"));
    punchy::providers::filter.store([](std::string_view id) noexcept { return id!="example_models"; });
    assert(!lookup(model->id));
    punchy::providers::filter.store(nullptr);
    assert(lookup(model->id)==model);
    auto socket = glm::translate(glm::mat4(1),glm::vec3{1,2,3});
    {
        Draw outer(*model,2,0x100000002ULL,145,true,socket,socket*model->transform);
        test(1);
        PunchyItemPoseFn query;
        auto get = GetProcAddress(GetModuleHandleW(nullptr),"Punchy_ItemPoseV1");
        std::memcpy(&query,&get,sizeof(query));
        auto hidden = [&] {
            PunchyItemPoseV1 p{};
            p.size = sizeof(p);
            assert(!query(model->provider.c_str(),model->id.c_str(),&p));
        };
        std::thread(hidden).join();
        {
            Draw nested(*stick,0,3,145,false,socket,socket*stick->transform);
            hidden();
        }
        test(1);
    }
    test(2);
    assert(FreeLibrary(dll));
    assert(!lookup(model->id) && !lookup(stick->id));
    std::cout << "PASS external C provider, grip transform, isolation, nested draws and unload\n";
}
