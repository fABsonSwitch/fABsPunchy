#include "StrikeSelection.h"
#include <cstdio>
#include <cstdlib>

namespace {
using namespace punchy;
using Name = std::string_view;
constexpr Name sword = "minecraft:diamond_sword";
constexpr Name pick = "minecraft:netherite_pickaxe";
constexpr Name stick = "minecraft:stick";
constexpr Name mace = "minecraft:mace";

void check(bool ok, char const* label) {
    std::printf("%s %s\n",ok ? "PASS" : "FAIL",label);
    if (!ok) std::exit(1);
}
void variations(clips::Bank const& bank) {
    for (auto id : {sword,Name{"minecraft:iron_hoe"},pick,Name{"minecraft:stone_axe"},Name{"minecraft:wooden_shovel"}}) {
        StrikeSelection s;
        auto first = s.select(bank,id,10,false);
        auto crit = s.select(bank,id,16,true);
        auto second = s.select(bank,id,22,false);
        auto third = s.select(bank,id,28,false);
        bool three = id == sword || id.ends_with("_hoe");
        check(first.name == "attack_1" && first.clip == &bank.clips.at("attack_1") && first.clip->speed == 2.2f &&
              crit.name == "attack_critical" && crit.critical && crit.clip->length == 2.3333f &&
              second.name == "attack_2" && second.clip->speed == 2.2f &&
              third.name == (three ? "attack_3" : "attack_1") &&
              s.select(bank,id,34,false).name == (three ? "attack_1" : "attack_2"),id.data());
    }
    StrikeSelection s;
    check(s.select(bank,sword,10,false).name == "attack_1" &&
          s.select(bank,"minecraft:stone_hoe",40,false).name == "attack_2" &&
          s.select(bank,sword,71,false).name == "attack_1","same size shares a combo at 30 ticks, resets at 31");
    check(s.select(bank,pick,76,false).name == "attack_1" &&
          s.select(bank,stick,82,false).name == "attack_3","different size resets, stick uses 1 then 3");
    check(s.select(bank,stick,88,false).name == "attack_1" &&
          s.select(bank,stick,120,true).name == "attack_3","unmapped critical preserves the combo through a long gap");
    check(s.select(bank,pick,126,false).name == "attack_1" &&
          s.select(bank,mace,132,false).name == "attack_mace" &&
          s.select(bank,pick,138,false).name == "attack_2","single variation does not change combo state");
    auto smash = s.select(bank,mace,144,true);
    check(smash.name == "attack_mace" && smash.critical && smash.clip->speed == 1,"mace normal and critical share a clip");
    struct Example { Name id,clip; bool block{},left{}; };
    constexpr Example cases[]{
        {"minecraft:copper_spear","attack_spear_v2"}, {"minecraft:trident","attack_3"},
        {"minecraft:fishing_rod","attack_1"}, {"minecraft:shield","new_punch_attack"},
        {"minecraft:shears","shears_right"}, {"minecraft:shears","shears_left",false,true},
        {"minecraft:stone","interact",true}, {"minecraft:egg","throw_item"},
        {"minecraft:snowball","throw_item"}, {"minecraft:ender_pearl","throw_item"},
        {"minecraft:ender_eye","throw_item"}, {"minecraft:experience_bottle","throw_item"},
        {"minecraft:splash_potion","throw_item"}, {"minecraft:lingering_potion","throw_item"},
        {"minecraft:wind_charge","throw_item"}, {"minecraft:diamond","new_punch_attack"},
        {"minecraft:air","new_punch_attack"}, {"","new_punch_attack"}
    };
    for (auto const& c : cases) {
        auto choice = s.select(bank,c.id,180,false,c.block,c.left);
        check(choice.name == c.clip && choice.clip == &bank.clips.find(c.clip)->second &&
              !choice.clip->v2 && choice.clip->renderable,c.id.empty() ? "empty" : c.id.data());
    }
    check(!s.select(bank,"epicfight:iron_tachi",210,false).clip &&
          !s.select(bank,sword,-1,false).clip,"unsupported owner and invalid timing");
}

void criticals() {
    using Conditions = StrikeSelection::Conditions;
    auto crit = [](Conditions c) { return StrikeSelection::isCritical(sword,c); };
    check(crit({.9f,.001f}) && !crit({.899f,1}) && !crit({1,0}),"strength and positive fall distance thresholds");
    for (auto disqualifier : {&Conditions::onGround,&Conditions::water,&Conditions::lava,
                              &Conditions::climbing,&Conditions::passenger,&Conditions::sprinting,&Conditions::blind}) {
        Conditions c{1,1};
        c.*disqualifier = true;
        check(!crit(c),"critical exclusion");
    }
    Conditions c{0,1.5001f};
    check(StrikeSelection::isCritical(mace,c) && !crit(c) && !StrikeSelection::isCritical(mace,{0,1.5f}),
          "mace smash bypass above 1.5 only");
    c.fallFlying = true;
    check(!StrikeSelection::isCritical(mace,c),"gliding disables mace smash bypass");
}

void scheduling(clips::Bank const& bank) {
    StrikeSelection s;
    auto step = [&](int tick,int trigger = -1,bool crit = false) { return s.update(bank,sword,tick,{trigger,crit}); };
    auto initial = step(100,100);
    check(initial.name == "attack_1" && initial.tick == 100 && initial.multiplier == 1 &&
          !step(100,100).clip && !step(101,100).clip,"one visual event per swing");
    check(!step(102,102,true).clip && !step(104,104).clip && !step(105).clip,"early attacks coalesce");
    auto crit = step(106);
    check(crit.name == "attack_critical" && crit.tick == 106 && crit.multiplier == 1.12f,
          "coalesced critical retained with speed adjustment");
    for (int tick : {112,118,123,129,135,140}) {
        check(!step(tick-2,tick-2).clip && !step(tick-1).clip && step(tick).clip,"fractional deadline");
    }
    check(!step(141,141).clip && step(147,147).tick == 146 && step(152).tick == 152,
          "preserve a later event after a skipped frame");
    step(153,153);
    s.cancel();
    check(!step(160,153).clip && step(10,10).name == "attack_1","cancel drops pending gesture and rewind resets");
    s = {};
    check(s.update(bank,stick,1,{1,true,false,false,false,false}).clip &&
          !s.update(bank,stick,10,{10,true,false,false,false,true}).clip &&
          !s.update(bank,stick,11,{}).clip &&
          s.update(bank,stick,12,{12,true,false,false,false,true}).clip,
          "second unsupported airborne smash suppressed until landing");
}

void fallback(clips::Bank& bank) {
    StrikeSelection s;
    bank.clips.erase("attack_critical");
    check(s.select(bank,sword,10,true).name == "attack_1","missing critical falls through to normal chain");
    bank.clips.at("attack_2").renderable = false;
    check(s.select(bank,sword,16,false).name == "attack","unrenderable variation falls back to attack");
    bank.clips.erase("attack_3");
    check(s.select(bank,"minecraft:trident",22,false).name == "attack_trident","trident fallback");
    bank.clips.erase("attack");
    check(!s.select(bank,"minecraft:trident",28,false).clip,"missing fallback leaves game in control");
}
} // namespace

int main(int argc,char** argv) {
    if (argc != 2) {
        std::fprintf(stderr,"Supply the extracted Punchy 3.2d first directory\n");
        return 2;
    }
    auto bank = punchy::clips::Bank::read(argv[1]);
    variations(bank);
    criticals();
    scheduling(bank);
    fallback(bank);
}
