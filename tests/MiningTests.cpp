#include "Mining.h"
#include "StrikePlayback.h"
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
    {
        auto const& clip = bank.clips.at("attack_spear_v2");
        check(close(clip.speed,1.9f),"spear mining source speed");
        for (auto id : {"minecraft:wooden_spear","minecraft:stone_spear","minecraft:copper_spear",
                        "minecraft:iron_spear","minecraft:golden_spear","minecraft:diamond_spear",
                        "minecraft:netherite_spear"}) {
            Mining spear;
            bool exact=true;
            for(int i=0; i<100; ++i) {
                auto s = spear.update(&bank,player,id,100+i,.25f,1,held);
                exact &= s.active && s.phase==Mining::Loop && s.brace==0 &&
                    close(s.time,std::fmod((i+.25f)*.05f*clip.speed,clip.length));
            }
            check(exact,id);
            auto end=spear.update(&bank,player,id,201,0,1,released);
            check(end.active && end.phase==Mining::End && end.brace==0,"spear finishes the captured cycle");
            check(!spear.update(&bank,player,id,257,0,1,released).active,"spear exits after release");
        }
        auto missing=bank;
        missing.clips.erase("attack_spear_v2");
        Mining absent;
        check(!absent.update(&missing,player,"minecraft:iron_spear",100,.5f,1,held).active,
              "missing named clip does not substitute a punch");
        check(!Mining::spear("epicfight:iron_spear") && !Mining::spear("minecraft:unknown_spear") &&
              !Mining::spear("minecraft:trident"),"native identifiers only");
    }
    {
        Mining cut;
        constexpr auto shears = "minecraft:shears";
        auto const& clip = bank.clips.at("shears_right");
        auto first = cut.update(&bank,player,shears,100,.5f,1,held);
        check(first.phase == Mining::Loop && close(first.time,.06f) && first.brace > 0,
              "shears use 3.2d legacy mining at 2.4x");
        for (int i=1; i<=64; ++i) {
            auto frame = cut.update(&bank,player,shears,100+i,.75f,1,held);
            auto t = std::fmod((i+.75f)*.05f*clip.speed,clip.length);
            if (!frame.active || !close(frame.time,t) || frame.brace!=1 ||
                !same(frame.hand,Traversal::at(clip,t,false)) || !same(frame.support,Traversal::at(clip,t,true))) {
                check(false,"both shears arms follow loop");
            }
        }
        check(true,"both shears arms follow four loop crossings");
        auto stop = cut.update(&bank,player,shears,165,0,1,released);
        check(stop.phase==Mining::End && stop.active && stop.time>1,"release finishes the current shears loop");
        check(!cut.update(&bank,player,shears,176,0,1,released).active,"shears returns to rest");
        auto bankNoShears=bank;
        bankNoShears.clips.erase("shears_right");
        check(!cut.update(&bankNoShears,player,shears,177,0,1,held).active,"missing shears does not substitute punches");
    }
    struct Example { char const *item,*start; bool full{}; };
    constexpr Example cases[]{
        {"","new_punch_start"}, {"minecraft:diamond","new_punch_start"},
        {"minecraft:stick","new_mining_st_start"},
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
    constexpr auto sword = "minecraft:iron_sword";
    check(Mining::stroke(sword,false).start.empty() &&
          !m.update(&bank,player,sword,100,0,1,held).active &&
          !MiningInput::disabled("other:iron_sword"),"only stock swords bypass mining");
    MiningInput controller;
    using namespace std::chrono_literals;
    auto epoch = std::chrono::steady_clock::time_point{};
    auto observe = [&](int tick, MiningInput::Input in) {
        return controller.update(player,tick,epoch+50ms*(tick-100),in);
    };
    check(observe(100,{100,-1,true,true,true}).start == 100 &&
          observe(100,{100,-1,true,true,true}).start < 0 &&
          observe(101,{101,-1,true,true,true}).start < 0,
          "accepted swings during continuous destruction do not retrigger");
    check(controller.update(player,102,epoch+140ms,{}).recentTarget &&
          !controller.update(player,103,epoch+141ms,{}).recentTarget &&
          controller.update(player,104,epoch+230ms,{}).recentChain &&
          !controller.update(player,105,epoch+231ms,{}).recentChain,
          "90 ms target and 180 ms chain expire independently of redraws");
    check(observe(106,{-1,-1,true,true,true}).start == 106 &&
          observe(107,{}).start < 0 && observe(108,{108}).start == 108,
          "destruction edge without swing and an accepted tap both start");
    check(observe(109,{109,-1,true,false,true}).start == 109 &&
          observe(110,{110,-1,true,true,true}).start < 0 &&
          observe(111,{110,-1,true,false,true}).start < 0 &&
          observe(112,{112,-1,true,true,true}).start == 112,
          "delayed destruction flag counts once and a new block starts again");
    controller = {};
    StrikePlayback combat;
    auto strike = [&](int tick,bool target=true) {
        auto events = observe(tick,{tick,-1,true,true,target,true});
        return combat.update(&bank,player,sword,tick,0,1,{events.strike});
    };
    check(strike(100).name == "attack_1" && strike(100).name == "attack_1" &&
          strike(105).name == "attack_1" && strike(106).name == "attack_2" &&
          strike(112,false).name == "attack_2" && strike(113).name == "attack_3",
          "sword gesture uses stock attack combo and six-tick live target cadence");
    check(observe(114,{114,-1,true,false,true,true}).strike < 0 &&
          observe(115,{115,-1,true,true,true,true}).strike < 0 &&
          observe(116,{}).strike < 0 &&
          observe(117,{117,-1,false,false,false,true}).strike == 117,
          "held target change keeps cadence and released tap starts another gesture");
    controller = {};
    check(observe(100,{-1,100,true,false,true,true}).strike < 0 &&
          observe(100,{100,-1,true,true,true,true}).strike < 0 &&
          observe(101,{101,-1,true,true,true,true}).strike < 0 &&
          observe(106,{106,-1,true,true,true,true}).strike == 106,
          "native attack and mining in one gesture never queue two hits");
    check(controller.update({42,0,2,17},110,epoch,{106,-1,true,false,true,true}).strike < 0 &&
          observe(90,{106,-1,true,false,true,true}).strike < 0,
          "slot change and rewind ignore stale mining swings");
    controller = {};
    check(observe(100,{-1,-1,true,true,false,true}).strike < 0 &&
          observe(101,{-1,100,true,true,true,true}).strike < 0 &&
          observe(106,{-1,100,true,true,true,true}).strike == 106,
          "a missing target cannot start a held combo and delayed native attacks own their gesture");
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
    sample(100,held);
    sample(110,held);
    check(sample(111,{-1,true,false,false}).phase == Mining::End,
          "a fresh render tick alone cannot extend mining");
    m = {};
    sample(100,held);
    sample(110,held);
    check(sample(111,{-1,true,false,false,false,true}).phase == Mining::Loop &&
          sample(112,{-1,true,false,false,false,true}).phase == Mining::End,
          "recent target alone allows one tick");
    m = {};
    sample(100,held);
    sample(110,held);
    check(sample(111,{-1,true,false,false,false,false,true}).phase == Mining::Loop &&
          sample(112,{-1,true,false,false,false,false,true}).phase == Mining::Loop &&
          sample(113,{-1,true,false,false,false,false,true}).phase == Mining::End,
          "recent mining chain allows two ticks");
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
