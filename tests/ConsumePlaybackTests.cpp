#include "ConsumePlayback.h"
#include <cstdio>
#include <cstdlib>
#include <limits>

namespace {
using namespace punchy;
using C=ConsumePlayback;
using P=C::Phase;
using Name=std::string_view;
constexpr Selection player{1,0,3,40};
constexpr Name apple="minecraft:apple", potion="minecraft:potion";
constexpr C::Input eat{Use::Eat,true,true}, drink{Use::Drink,true,true};
void check(bool ok,char const* label) {
    std::printf("%s %s\n",ok?"PASS":"FAIL",label);
    if (!ok) std::exit(1);
}
bool close(float a,float b) { return std::abs(a-b)<.0001f; }
bool same(glm::mat4 const& a,glm::mat4 const& b) {
    for (int i=0;i<4;++i) if (!(glm::length(a[i]-b[i])<.00005f)) return false;
    return true;
}
void run(clips::Bank& bank) {
    C s;
    auto at=[&](int tick,C::Input i=eat,Selection key=player,Name id=apple,float rate=1) {
        return s.update(&bank,key,id,tick,0,rate,i);
    };
    check(!at(0,{Use::Eat,true,false}).active && !at(0,{Use::Eat,false,true}).active,
          "use requires key and active stack");
    check(!at(0,drink,player,"minecraft:splash_potion").active &&
          !at(0,drink,player,"minecraft:lingering_potion").active,"throwable exclusions");
    check(at(0).name=="eat_start" && close(at(4).time,.22f),"eat start speed");
    auto loop=at(5);
    check(loop.phase==P::Loop && close(loop.time,.025f),"loop carries overshoot");
    auto wrap=at(26);
    check(wrap.name=="eat_loop" && close(wrap.time,.055f) &&
          same(wrap.hand.arm,Traversal::at(bank.clips.at("eat_loop"),wrap.time,false).arm),
          "loop wraps with authored pose");
    auto old=at(32);
    auto empty=player;
    empty.item=-1;
    C::Input complete{Use::None,false,true};
    auto end=at(32,complete,empty,"");
    check(end.name=="eat_end" && end.time==0 && same(old.hand.arm,end.hand.arm) &&
          end.forceOriginal && end.suppressUse,"hold old display through result replacement");
    check(at(44,complete,empty,"").forceOriginal && at(45,complete,empty,"").sync &&
          !at(46,complete,empty,"").sync,"sync once at end");
    check(!at(50,complete,empty,"").active && at(51,complete,empty,"").suppressUse &&
          !at(52,{},empty,"").suppressUse,"suppression until released");
    check(at(55,drink,player,potion).name=="drink_start" &&
          at(61,drink,player,potion).phase==P::Start &&
          at(62,drink,player,potion).name=="drink_loop","drink loop boundary");
    auto stop=at(64,{},player,potion);
    check(stop.name=="drink_end" && stop.active && !at(87,{},player,potion).sync &&
          !at(92,{},player,potion).active,"early release still plays full end");
    check(at(93).active && at(94,{}).phase==P::End && at(97).phase==P::Start,
          "restart during release");
    auto changed=eat;
    changed.components=4;
    check(at(98,changed).time==0 && close(at(99,changed).time,.055f),"component change restarts");
    changed.left=true;
    check(at(100,changed).sync && at(101,changed).left,"changing hands interrupts");
    changed.swapped=true;
    check(!at(102,changed).active && !s.playing(),"functional swap cancels ownership");
    auto other=player;
    other.slot++;
    check(at(103).active && !at(104,eat,other).active,"slot change ends old source");
    auto blocked=eat;
    blocked.blocked=true;
    check(!at(105,blocked).active,"blacklist");
    check(at(106).active && at(107,{},empty,"").sync && !s.playing(),
          "new stack during early release yields to equip");
    check(at(109,eat,player,apple,.5f).active && close(at(111,eat,player,apple,.5f).time,.055f),
          "normalized animation setting");
    check(!at(112,eat,player,apple,std::numeric_limits<float>::quiet_NaN()).active,
          "invalid rate");
    bank.clips.erase("eat_loop");
    check(!at(113).active,"missing phase stays native");
}
}
int main(int argc,char** argv) {
    if (argc!=2) return 2;
    auto bank=punchy::clips::Bank::read(argv[1]);
    run(bank);
}
