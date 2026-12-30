#include "FlameOverlay.h"
#include <cassert>
#include <cstdio>
int main() {
    int first{},other{},screen{},split{};
    for(int mask=0;mask<128;++mask){
        punchy::flames::ScreenPass pass{&first,&screen};
        assert(pass.onFire(&first,true));
        pass.enter(mask&1?&first:&other,mask&2?&screen:&split);
        assert(pass.onFire(&first,true));
        if(mask&4)pass.submitted(mask&8?&first:&other,mask&16?&screen:&split);
        assert(pass.onFire(&first,true));
        if(mask&32)pass.finish();
        assert(pass.onFire(&other,true));
        bool burning=bool(mask&64);
        assert(pass.onFire(&first,burning)==(burning && mask!=127));
        assert(pass.onFire(&first,true));
    }
    punchy::flames::ScreenPass nested{&first,&screen};
    nested.enter(&first,&screen);
    nested.submitted(&first,&screen);
    nested.enter(&first,&screen);
    nested.submitted(&first,&screen);
    nested.finish();
    nested.finish();
    assert(nested.onFire(&first,true));
    std::puts("128 scope combinations and nested hand fallback passed");
}
