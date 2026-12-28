#include "StrikePlayback.h"
#include <cstdio>
#include <cstdlib>
#include <limits>

namespace {
using namespace punchy;
using Name = std::string_view;
constexpr Selection player{42,0,1,34};
constexpr Name sword = "minecraft:diamond_sword";
void check(bool ok, char const* label) {
    std::printf("%s %s\n",ok ? "PASS" : "FAIL",label);
    if (!ok) std::exit(1);
}
bool close(float a,float b) { return std::abs(a-b)<.00005f; }
bool same(glm::mat4 const& a,glm::mat4 const& b) {
    for (int i=0; i<4; ++i) if (!(glm::length(a[i]-b[i]) < .00005f)) return false;
    return true;
}
bool same(clips::Hand const& a,clips::Hand const& b) {
    return same(a.arm,b.arm) && same(a.item,b.item);
}
void samples(clips::Bank const& bank) {
    struct Example { Name id, name; bool block{},left{},critical{}; };
    constexpr Example cases[]{
        {sword,"attack_1"}, {"minecraft:trident","attack_3"},
        {sword,"attack_critical",false,false,true}, {"minecraft:mace","attack_mace"},
        {"minecraft:iron_spear","attack_spear_v2"}, {"minecraft:diamond","new_punch_attack"},
        {"minecraft:stone","interact",true}, {"minecraft:egg","throw_item"},
        {"minecraft:shears","shears_right"}, {"minecraft:shears","shears_left",false,true}
    };
    for (auto q : cases) {
        StrikePlayback state;
        auto const& clip = bank.clips.find(q.name)->second;
        auto step = [&](int tick,float partial=0) {
            return state.update(&bank,player,q.id,tick,partial,1,{0,q.critical,q.block,q.left});
        };
        auto start = step(0);
        auto hit = step(5,.25f);
        bool dual = q.id == "minecraft:shears";
        bool exact = hit.active && hit.name == q.name && hit.critical == q.critical && hit.dual == dual &&
                     same(hit.hand,Traversal::at(clip,hit.time,q.left)) &&
                     (!dual || same(hit.support,Traversal::at(clip,hit.time,!q.left)));
        auto middle = step(10,.75f);
        auto finish = step(150);
        check(start.active && same(start.hand,{}) && exact &&
              same(middle.hand,Traversal::at(clip,middle.time,q.left)) &&
              !finish.active && !state.playing() && same(finish.hand,{}),q.name.data());
    }
}

void motion(clips::Bank const& bank) {
    StrikePlayback state;
    auto step = [&](int tick,float partial,int trigger=-1,bool critical=false) {
        return state.update(&bank,player,sword,tick,partial,1,{trigger,critical});
    };
    step(100,0,100);
    auto hit = step(102,.25f/.11f-2.f);
    // Raw stock attack_1 key at .25 seconds in shoulder-local model pixels.
    auto shoulder = glm::translate(armFrame(),{7.89f,6.97f,0.f});
    shoulder = glm::rotate(shoulder,glm::radians(17.6f),{0,0,1});
    shoulder = glm::rotate(shoulder,glm::radians(69.81f),{0,1,0});
    shoulder = glm::rotate(shoulder,glm::radians(27.27f),{1,0,0});
    auto grip = glm::translate(Traversal::gripFrame(false),{0.f,0.f,-1.95f});
    grip = glm::rotate(grip,glm::radians(-68.4f),{1,0,0});
    check(close(hit.time,.25f) && same(hit.hand.arm*armFrame(),shoulder) &&
          same(hit.hand.item*Traversal::gripFrame(false),hit.hand.arm*grip),"independent per-bone attack_1 reference");
    // Compare with direct conjugation about each profile's own pivot.
    auto profiled = [&](Name id,glm::vec3 pivot) {
        auto bind = glm::translate(Traversal::gripFrame(false),pivot*16.f);
        auto animated = glm::translate(bind,{0.f,0.f,-1.95f});
        animated = glm::rotate(animated,glm::radians(-68.4f),{1,0,0});
        return same(Traversal::toolGrip(hit.hand,id),hit.hand.arm * animated * glm::inverse(bind))
            && same(Traversal::toolGrip({},id),glm::mat4{1});
    };
    check(profiled(sword,{0,.03891051f,.019455194f}),"sword swing uses sword pivot and preserves rest");
    check(profiled("minecraft:diamond_shovel",{.03f,.05f,-.02f}),"shovel grip keeps animated translation");
    check(profiled("minecraft:diamond_hoe",{}) && profiled("other:test_sword",{}),
          "hoe and external items keep original grip");
    // Compare a known strike with a direct turn around the selected item pivot.
    auto strike = [&](Name id,bool mesh,glm::vec3 pivot) {
        auto bind = glm::translate(Traversal::gripFrame(false),pivot*16.f);
        auto animated = glm::rotate(glm::translate(bind,{0.f,0.f,-1.95f}),glm::radians(-68.4f),{1,0,0});
        return same(Traversal::strikeGrip(hit.hand,id,mesh),hit.hand.arm * animated * glm::inverse(bind))
            && same(Traversal::strikeGrip({},id,mesh),glm::mat4{1});
    };
    glm::vec3 shaft{-.0019454956f,.095330715f,-.036964953f};
    check(strike("minecraft:trident",false,shaft) && strike("minecraft:trident",true,shaft) &&
          strike("minecraft:stick",true,shaft) && strike("minecraft:stick",false,{}),
          "trident keeps its profile, stick acquires it only on the supplied 3D model");
    check(strike("minecraft:fishing_rod",false,{0,.10999997f,-.04f}) &&
          strike("minecraft:fishing_rod",true,{0,.11f,-.04f}),"rod profiles retain authored translation");
    check(strike(sword,true,{}) && strike("minecraft:diamond_shovel",true,{}) &&
          strike("minecraft:mace",true,{}) && strike("other:trident",true,{}),
          "zero-pivot meshes and external namespaces unchanged");
    step(103,0,103);
    auto outgoing = step(105,1);
    auto next = step(106,0);
    check(next.name == "attack_2" && next.time == 0 && same(outgoing.hand,next.hand) &&
          same(next.hand,step(106,0,103).hand),"continuous queued handoff and stable repeated frame");
    auto second = step(108,.5f);
    check(close(second.time,.125f*2.2f*1.12f) &&
          same(second.hand,Traversal::at(bank.clips.at("attack_2"),second.time,false)),"throttle speed applied once");
    auto previous = step(111,1);
    auto crit = step(112,0,112,true);
    check(crit.critical && same(previous.hand,crit.hand) &&
          !same(step(113,.5f).hand,Traversal::at(bank.clips.at("attack_critical"),.075f,false)) &&
          same(step(115,0).hand,Traversal::at(bank.clips.at("attack_critical"),.15f,false)),
          "critical handoff starts at visible pose and blends over three ticks");
    auto before = step(117,1);
    auto third = step(118,0,118);
    check(third.name == "attack_3" && same(before.hand,third.hand),"critical preserves combo order");
    for (int tick=121; tick<150; ++tick) {
        auto p = step(tick,.2f);
        if (!same(p.hand,Traversal::at(bank.clips.at("attack_3"),p.time,false)))
            check(false,"authored turn");
    }
    check(!step(156,0).active,"full grip turn returns to neutral");
}

void switchingAndRecharge(clips::Bank const& bank) {
    StrikePlayback s;
    constexpr Selection other{42,0,2,43};
    s.update(&bank,player,sword,100,0,1,{100});
    auto stale = [&](int t) { return s.update(&bank,other,"minecraft:trident",t,0,1,{107}); };
    check(!stale(110).active && !stale(110).active && !stale(111).active,
          "an unseen old trigger stays suppressed after a slot switch");
    check(s.update(&bank,other,"minecraft:trident",112,0,1,{112}).active,
          "the new slot still accepts a fresh strike");
    struct Mapping { Name id,clip; };
    for (auto const& m : {Mapping{"minecraft:trident","attack_3"},Mapping{"minecraft:iron_spear","attack_spear_v2"},
                          Mapping{"minecraft:fishing_rod","attack_1"},Mapping{"minecraft:shield","new_punch_attack"}}) {
        StrikePlayback test;
        check(gripFor(m.id)==Grip::Reserved && strikeItem(m.id) &&
              test.update(&bank,player,m.id,1,0,1,{1}).name==m.clip,m.id.data());
    }
    for (Name id : {"minecraft:bow","minecraft:crossbow","minecraft:spyglass","minecraft:map",
                    "minecraft:empty_map","minecraft:filled_map","epicfight:iron_spear","mod:trident"})
        check(!strikeItem(id),id.data());
    StrikeRecharge energy;
    auto swing = [&](Selection key, Name id, int tick, float fall=1.f) {
        return energy.accept(key,id,tick,{0.f,fall});
    };
    check(!swing(player,sword,100,0) && !swing(player,sword,106) && !swing(player,sword,106) &&
          !swing(player,sword,116) && swing(player,sword,127),
          "grounded reset, early falling swings, repeated frame and sword recharge");
    check(!swing(other,sword,128) && swing({42,1,2,43},sword,129) && swing(player,sword,12),
          "slot changes keep recharge, new dimensions and rewind reset it");
    check(!swing(player,"minecraft:mace",13,1.5f) && swing(player,"minecraft:mace",14,1.501f),
          "mace smash bypasses recharge strictly above 1.5");
    check(!swing(player,"minecraft:iron_pickaxe",27) && swing(player,"minecraft:iron_pickaxe",41),
          "pickaxe recharge boundary");
    check(!swing(player,"minecraft:iron_axe",59) && swing(player,"minecraft:iron_axe",78),
          "iron axe recharge boundary");
    check(!swing(player,"minecraft:diamond_shovel",94) && swing(player,"minecraft:diamond_shovel",111),
          "shovel recharge boundary");
    check(!swing(player,"minecraft:diamond_hoe",114) && swing(player,"minecraft:diamond_hoe",118),
          "diamond hoe recharge boundary");
    auto ready = [&](Name id, int elapsed) {
        StrikeRecharge charge;
        charge.accept(player,id,0,{});
        return charge.accept(player,id,elapsed,{0,1});
    };
    struct Boundary { Name id; int first; };
    constexpr Boundary limits[]{
        {"minecraft:copper_sword",11}, {"minecraft:copper_pickaxe",14}, {"minecraft:copper_axe",22},
        {"minecraft:copper_hoe",8}, {"minecraft:copper_shovel",17}, {"minecraft:mace",30},
        {"minecraft:trident",16}, {"minecraft:wooden_spear",11}, {"minecraft:stone_spear",13},
        {"minecraft:copper_spear",15}, {"minecraft:iron_spear",17}, {"minecraft:golden_spear",17},
        {"minecraft:diamond_spear",18}, {"minecraft:netherite_spear",20}
    };
    for (auto const& b : limits)
        check(!ready(b.id,b.first-1) && ready(b.id,b.first),b.id.data());
    StrikeRecharge switched;
    switched.observe(player,0);
    constexpr Selection sameType{42,0,2,player.item};
    switched.observe(sameType,50);
    check(switched.accept(sameType,sword,51,{0,1}),"same item in a different slot remains ready");
    switched.observe(other,100);
    switched.observe(player,101);
    switched.observe(player,110);
    check(!switched.accept(player,sword,111,{0,1}),"idle item changes reset recharge");
    switched.observe(other,150);
    switched.observe(player,151);
    check(switched.accept(player,sword,162,{0,1}),"same-item renders allow recharge");
    s = {};
    energy = {};
    auto play = [&](int tick) {
        return s.update(&bank,player,sword,tick,0,1,{tick,swing(player,sword,tick),false,false,false});
    };
    check(play(0).critical && !play(6).critical && !play(12).critical && play(24).critical,
          "repeated falls animate normal hits until charged again");
}

void recovery(clips::Bank& bank) {
    StrikePlayback state;
    auto step = [&](int tick,float partial,int trigger=-1) {
        return state.update(&bank,player,"minecraft:shears",tick,partial,1,{trigger});
    };
    step(0,0,0);
    float end = bank.clips.at("shears_right").length*20/2.4f;
    auto finalKey = step(13,end-13);
    auto middle = step(16,end+2.5f-16);
    check(finalKey.active && !same(finalKey.hand,{}) && middle.active && close(middle.weight,.5f) &&
          !same(middle.hand,finalKey.hand) && !same(middle.hand,{}) && !same(middle.support,{}),
          "non-neutral shears and support return over .25 real seconds");
    auto neutral = step(19,0);
    check(!neutral.active && same(neutral.hand,{}) && same(neutral.support,{}),"both hands neutral after release");
    auto skip = state.update(&bank,player,"minecraft:mace",25,0,2,{25},true);
    check(same(skip.hand,Traversal::at(bank.clips.at("attack_mace"),0,false)) && !same(skip.hand,{}) &&
          close(state.update(&bank,player,"minecraft:mace",26,0,2,{}).time,.1f),"skip entrance and configured speed");
    check(!state.update(&bank,{42,0,2,35},sword,27,0,1,{25}).active,"switching slots stops the previous gesture");
    state = {};
    state.update(&bank,player,sword,30,0,1,{30});
    state.update(&bank,player,sword,31,0,1,{31});
    state.cancel();
    check(!state.update(&bank,player,sword,36,0,1,{31}).active,"interruption discards a queued input");
    state.update(&bank,player,sword,50,0,1,{50});
    check(!state.update(nullptr,player,sword,51,0,1,{}).active && !state.playing(),"bank removed");
    check(!state.update(&bank,player,sword,60,.5f,std::numeric_limits<float>::infinity(),{60}).active &&
          !state.update(&bank,player,sword,60,1.1f,1,{60}).active,"invalid rate or partial");
    state = {};
    state.update(&bank,player,sword,70,0,1,{70});
    bank.clips.erase("attack_1");
    check(!state.update(&bank,player,sword,71,0,1,{}).active,"bank reload drops vanished track");
}
} // namespace

int main(int argc,char** argv) {
    if (argc != 2) {
        std::fprintf(stderr,"Supply the extracted Punchy 3.2d first directory\n");
        return 2;
    }
    auto bank = punchy::clips::Bank::read(argv[1]);
    samples(bank);
    motion(bank);
    switchingAndRecharge(bank);
    recovery(bank);
}
