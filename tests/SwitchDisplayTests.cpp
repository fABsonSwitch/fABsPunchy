#include "SwitchDisplay.h"
#include <cassert>
#include <iostream>
using namespace punchy;

int main() {
    int world=0;
    SwitchDisplay state;
    auto show=[&](int t,int sel,int drawn, bool attack=false, bool allowed=true) {
        return state.select({1,0,sel+1,sel},sel,drawn,t,&world,Owner::Standalone,attack,allowed);
    };
    for(int source:{-1,1,2,3,4}) for(int dest:{-1,1,2,3,4}) if(source!=dest) {
        state={};
        assert(!show(20,source,source));
        for(int i=0;i<3;++i) assert(!show(21+i,dest,source));
        assert(show(24,dest,source));
        assert(!show(25,dest,dest));
        assert(!show(26,source,dest));
        assert(show(27,5,dest));
        assert(show(28,6,source));
        assert(show(28,5,dest));
        assert(!show(29,5,5));
        assert(show(30,dest,5,true));
        assert(show(31,dest,5));
        assert(!show(32,dest,dest));
        assert(!show(33,source,dest));
        assert(!show(34,source,source));
        assert(!show(35,5,source));
        assert(!show(36,5,source,true,false));
        assert(!show(37,5,source));
    }
    state={};
    assert(!show(1,1,1));
    assert(show(2,2,1,true));
    assert(!state.select({1,0,3,2},2,1,3,&world,Owner::Combat,true,true));
    assert(!show(4,2,1));
    assert(!show(5,1,2));
    assert(!show(1,1,2));
    assert(!show(12,1,2));
    assert(show(13,1,2,true));
    for(int t=14;t<=25;++t)assert(show(t,1,2));
    assert(!show(26,1,2));
    assert(!show(27,1,2));
    std::cout<<"PASS delayed hand, instant action, rapid selection, empty hand, owner and time reset\n";
}
