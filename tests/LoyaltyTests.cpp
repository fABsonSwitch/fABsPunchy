#include "SpecialRoute.h"
#include <cstdio>
#include <cstdlib>
#include <cmath>

namespace {
using namespace punchy;
using enum SpecialPlayback::Action;
constexpr auto loyalty="use_trident_throw_loyalty";
void check(bool ok, char const* why){
    if (!ok) {std::fprintf(stderr,"FAIL %s\n",why); std::exit(1);}
}
bool same(glm::mat4 const& a, glm::mat4 const& b) {
    for(int i=0;i<4;++i)if(!(glm::length(a[i]-b[i])<1e-4f))return false;
    return true;
}
void replay(clips::Bank const& bank,float speed,int scenario) {
    constexpr int launch=100;
    SpecialRoute route;
    SpecialRoute::Input in;
    in.key={1,0,5,400};
    in.id="minecraft:trident";
    in.off="minecraft:goat_horn";
    in.offId=460;
    in.loyalty=true;
    in.useHeld=in.usingItem=true;
    auto frame=[&](int age,float t=.3f){return route.update(&bank,in,launch+age,t,speed);};
    for(int a=-20;a<0;++a){
        in.elapsed=a+21;
        check(frame(a).action==Aim,"charge");
    }
    in.useHeld=in.usingItem=in.loyalty=false;
    if (scenario>0) {in.id={};in.key.item=-1;}
    // Java holds the final key from 3 s until the 8 s non-looping clip ends.
    auto reference=frame(0);
    for (int a=0;a<165;++a) {
        if (a==33 && scenario>0) {
            if(scenario==1){in.id="minecraft:trident";in.key.item=400;}
            if(scenario==2){in.key.slot=6;}
            if(scenario==3){in.id="minecraft:diamond_sword";in.key.item=401;}
            for(;a<=175;++a)check(!frame(a).active,"stop on return, empty slot change or item replacement");
            return;
        }
        auto p=frame(a);
        check(p.name==loyalty && p.action==Throw && p.active,"non-looping throw duration");
        check(!p.hideItem && !p.dual,"does not suppress retained stack or claim the off hand");
        check(std::abs(p.time-std::min(8.f,(a+.3f)/20))<1e-4f,"throw time independent of user animation speed");
        if(a==60) reference=p;
        if(a>=60 && a<160)check(same(p.hand.arm,reference.hand.arm) && same(p.hand.item,reference.hand.item),"held terminal pose");
        if(a>=160) check(p.weight<1 && p.weight>0,"fade");
    }
    check(!frame(165).active && !frame(185).active,"expired clip stays idle");
}
}
int main(int argc,char**argv){
    if(argc!=2)return 2;
    auto bank=punchy::clips::Bank::read(argv[1]);
    auto& clip=bank.clips.at(loyalty);
    check(clip.length==8.f && clip.speed==1.f,"original eight second track");
    for(float speed:{.09f,1.f,1.27f,2.f})for(int s=0;s<4;++s)replay(bank,speed,s);
    std::puts("PASS Loyalty retained hand, actual return, slot switch and replacement, 4 rates");
}
