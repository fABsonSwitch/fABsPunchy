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
    recovery(bank);
}
