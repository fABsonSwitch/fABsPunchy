#include "Mining.h"
#include <cstdio>
#include <cstdlib>
#include <limits>

using namespace punchy;
namespace {
void check(bool ok, char const* name) {
    std::printf("%s %s\n",ok ? "PASS" : "FAIL",name);
    if (!ok) std::exit(1);
}
bool close(float a,float b) { return std::abs(a-b) < .00005f; }
bool same(glm::mat4 const& a,glm::mat4 const& b) {
    for (int i=0; i<4; ++i)
        if (!(glm::length(a[i]-b[i]) < .00005f)) return false;
    return true;
}
bool same(clips::Hand const& a,clips::Hand const& b) {
    return same(a.arm,b.arm) && same(a.item,b.item);
}
constexpr Selection player{42,0,1,34};
constexpr auto pick = "minecraft:diamond_pickaxe";
constexpr Mining::Input held{100,true,true,true,false};
constexpr Mining::Input released{100,false,false,false,false};
}

int main(int argc,char** argv) {
    if (argc != 2) {
        std::fprintf(stderr,"Supply the extracted Punchy 3.2d first directory\n");
        return 2;
    }
    auto bank = clips::Bank::read(argv[1]);
    struct Example { char const *item,*start; bool full{}; };
    constexpr Example cases[]{
        {"","new_punch_start"}, {"minecraft:diamond","new_punch_start"},
        {"minecraft:iron_sword","new_mining_st_start"}, {"minecraft:stick","new_mining_st_start"},
        {"minecraft:trident","new_mining_st_start"}, {"minecraft:cobblestone","full_block_mining_start",true},
        {pick,"new_mining_forward_start"}, {"minecraft:mace","new_mining_forward_start"},
        {"minecraft:wooden_hoe","new_mining_forward_start"}, {"minecraft:iron_axe","new_mining_sideways_start"},
        {"minecraft:golden_shovel","new_mining_digging_start"}
    };
    for (auto q : cases) {
        auto names = Mining::stroke(q.item,q.full);
        auto const& first = bank.clips.at(q.start);
        auto const& loop = bank.clips.find(names.loop)->second;
        auto const& end = bank.clips.find(names.end)->second;
        Mining m;
        auto input = held;
        input.fullBlock = q.full;
        auto sample = [&](int tick,float partial=0.f) {
            return m.update(&bank,player,q.item,tick,partial,1.f,input);
        };
        auto start = sample(100,.5f);
        auto repeat = sample(100,.5f);
        auto rolling = sample(110,.6f);
        auto prior = sample(110,1);
        input.attackDown = input.destroyingBlock = false;
        auto stop = sample(111);
        auto exit = sample(111,.5f);
        auto returned = sample(118);
        check(names.start == q.start && start.phase == Mining::Start && same(start.hand,repeat.hand) &&
              close(start.time,.025f*first.speed) && same(start.hand,Traversal::at(first,start.time,false)) &&
              rolling.phase == Mining::Loop && same(rolling.hand,Traversal::at(loop,rolling.time,false)) &&
              stop.phase == Mining::End && stop.time == 0 && same(stop.hand,prior.hand) &&
              exit.phase == Mining::End && close(exit.time,.025f*end.speed) &&
              returned.phase == Mining::End && same(returned.hand,Traversal::at(end,returned.time,false)) &&
              !sample(145).active,q.item[0] ? q.item : "empty hand");
    }
    Mining m;
    auto sample = [&](int tick,Mining::Input input,float alpha=0,float rate=1.f) {
        return m.update(&bank,player,pick,tick,alpha,rate,input);
    };
    check(!sample(99,{-1,true,false,true}).active,"aim without mining does nothing");
    check(sample(100,{-1,true,true,true}).active && m.playing() &&
          sample(107,{}).phase == Mining::End && m.playing() &&
          !sample(150,{}).active && !m.playing(),"destruction without a swing event completes recovery");
    m = {};
    sample(100,held);
    auto wind = sample(101,held);
    auto handoff = sample(104,held);
    check(wind.phase == Mining::Start && close(wind.time,.075f) &&
          handoff.phase == Mining::Loop && close(handoff.time,.3f-.2917f),"carry start overlap in clip seconds");
    auto repeated = sample(110,{110,true,true,true});
    check(repeated.phase == Mining::Loop && close(repeated.time,.0083f+.78f-.75f),"ordinary repeated swings preserve loop phase");
    auto stop = sample(111,released);
    check(stop.phase == Mining::End && close(stop.time,0),"loop release on first unheld tick");
    auto restart = sample(112,{112,true,true,true},.5f);
    check(restart.phase == Mining::Start && close(restart.time,.0375f*(1+.45f*1.35f*.64f)),
          "rapid re-press during end restarts faster");
    m = {};
    sample(100,held);
    check(same(repeated.hand,sample(110,held).hand),"skipped handoff frames preserve loop clock");
    sample(111,held);
    check(sample(112,{100,true,false,true}).phase == Mining::Loop &&
          sample(113,{100,true,false,true}).phase == Mining::Loop &&
          sample(114,{100,true,false,true}).phase == Mining::End,"two tick target grace");
    m = {};
    auto tap = sample(100,released,1);
    auto early = sample(101,released);
    check(tap.phase == Mining::Start && early.phase == Mining::End && same(tap.hand,early.hand),
          "tap can release during last quarter-second of start");
    auto skipped = sample(109,released);
    m = {};
    sample(100,released);
    check(same(skipped.hand,sample(109,released).hand),"skipped tap frames preserve release clock");
    m = {};
    check(close(sample(100,held,.5f,2).time,.075f),"configured rate");
    check(!m.update(&bank,{42,0,2,34},pick,103,0,1,released).active,"slot switch cancels stale gesture");
    check(!sample(101,{},0).active,"rewind without event clears motion");
    sample(100,held);
    check(!m.update(nullptr,player,pick,104,0,1,held).active && !sample(105,released).active,
          "interruption clears phase and stale trigger");
    check(!sample(100,held,0,std::numeric_limits<float>::quiet_NaN()).active &&
          !sample(100,held,1.1f).active,"invalid timing");
    bank.clips.erase("new_mining_forward_end");
    check(!sample(100,held).active,"missing end rejects entire stroke");
}
