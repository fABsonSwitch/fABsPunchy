#include "RidePlayback.h"
#include <cstdio>
#include <cstdlib>

namespace {
using namespace punchy;
using R=RidePlayback;
using enum R::Kind;
constexpr Selection key{1,0,0,1};
void check(bool ok,char const* label) {
    std::printf("%s %s\n",ok?"PASS":"FAIL",label);
    if (!ok) std::exit(1);
}
bool same(glm::mat4 const& a,glm::mat4 const& b) {
    for (int i=0;i<4;++i) if (!(glm::length(a[i]-b[i])<.0001f)) return false;
    return true;
}
void run(clips::Bank& bank) {
    R state;
    auto at=[&](int tick,R::Input q,float alpha=0) {return state.update(&bank,key,tick,alpha,q);};
    R::Input horse{Horse,1};
    check(at(0,horse).mounting && at(24,horse).mounting && !at(28,horse).mounting,"horse mount transition");
    auto idle=at(30,horse);
    auto const& c=bank.clips.at("newhorse_riding_idle");
    auto direct=clips::rebase(bank.sample(c,c.time(1.5f),false),bank.rig.sides[0],false);
    check(idle.motion==0 && same(idle.main.arm,direct.arm),"horse idle from v2 bank");
    horse.speed=.02f;
    check(at(31,horse).motion==0,"horse movement threshold");
    horse.speed=.03f;
    auto move=at(46,horse,.5f);
    check(move.motion>.99f && !same(idle.main.arm,move.main.arm),"horse movement smoothing");
    check(same(at(46,horse,.5f).main.arm,move.main.arm),"repeat frame stable");
    horse.speed=0;
    horse.mainBusy=true;
    check(!at(47,horse).animateMain && at(70,horse).animateOff && at(70,horse).motion<.001f,
          "foreground blocks its arm, horse returns to rest");
    R::Input boat{Boat,2};
    auto still=at(71,boat);
    check(still.oars && still.phase==0 && same(still.main.arm,Traversal::at(bank.clips.at("oar_rest"),0,false).arm),
          "oar rest");
    boat.forward=1;
    auto next=at(72,boat,1);
    check(next.leftReach>0 && next.leftReach<1 && next.phase>0 && next.phase<.0625f,
          "rowing phase approaches 1.25 cycles/sec");
    auto pull=at(93,boat);
    check(pull.leftReach>.99f && pull.rightReach>.99f && pull.reverse==0 &&
          !same(pull.main.arm,still.main.arm),"full stroke");
    boat.forward=-1;
    auto back=at(124,boat);
    check(back.reverse>.99f && std::abs(back.leftReach-.35f)<.001f,"reverse reduced stroke");
    boat.forward=0;
    boat.side=1;
    auto turn=at(155,boat);
    check(turn.leftReach<.001f && turn.rightReach>.99f && turn.reverse<.001f,"one paddle turn");
    boat.mainItem=true;
    auto occupied=at(180,boat);
    check(!occupied.animateMain && occupied.animateOff && occupied.leftReach>.99f,"single free hand rows");
    boat.offItem=true;
    check(at(182,boat).stowOff,"stow off item under effort");
    boat.side=0;
    auto settle=at(217,boat);
    check(!settle.stowOff && !settle.oars,"unstow after effort drops");
    boat={Boat,3};
    boat.hasPaddles=boat.paddleLeft=true;
    boat.phaseLeft=.75f;
    auto lock=at(218,boat,1);
    check(std::abs(lock.phase-.75f)<.0001f,"optional paddle marker lock");
    check(!at(219,{}).oars,"dismount resets");
    bool rigid=true;
    for (int i=0;i<360;++i) {
        auto p=at(220+i,i<180 ? R::Input{Horse,1,.1f} : R::Input{Boat,2,0,1},.5f);
        rigid &= p.animateMain && p.animateOff && same(p.main.item,p.main.arm) &&
                 same(p.off.item,p.off.arm) && std::abs(glm::determinant(p.main.arm)-1)<.001f &&
                 std::abs(glm::determinant(p.off.arm)-1)<.001f;
    }
    check(rigid,"360 rigid overlay samples");
    bank.clips.erase("oar_row");
    check(!at(580,boat).oars,"missing row clip");
}
}
int main(int argc,char** argv) {
    if (argc!=2) return 2;
    auto bank=punchy::clips::Bank::read(argv[1]);
    run(bank);
}
