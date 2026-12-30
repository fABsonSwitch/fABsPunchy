#include "AnimationMixLoader.h"
#include "StrikeSelection.h"
#include "ReplayMotion.h"
#include "InspectionFrame.h"
#include "ShortcutInput.h"
#include <cassert>
#include <cstdio>
#include <thread>

int main(int argc,char** argv) {
    using namespace punchy;
    assert(argc==3 || argc==4);
    auto bank=clips::Bank::read(argv[1]);
    auto packs=mix::load(argv[2]);
    assert(packs && packs->banks.size()==2 && !packs->rows.empty());
    auto const& light=packs->banks.at("pack:light").clips;
    auto const& heavy=packs->banks.at("pack:heavy").clips;
    auto stock=&bank.clips.at("attack_1");
    assert(mix::option(" VANILLA ")==mix::inherit && mix::option("pack:punchy")==mix::stock);
    assert(mix::action("mining-v2")=="mining");
    mix::Preferences prefs;
    {
        mix::Scope frame(packs.get(),prefs,&bank);
        frame.use("minecraft:iron_sword",false,false);
        assert(bank.pick("attack_1","attack")==&light.at("first_cut"));
        auto strike=StrikeSelection{}.select(bank,"minecraft:iron_sword",3,false);
        assert(strike.name=="attack_1" && strike.clip==&light.at("first_cut"));
        assert(bank.pick("new_inspect_right","inspect")==&light.at("show_edge_right"));
        assert(bank.pick("attack_1","useitem")==stock);
        assert(bank.pick("attack_1","attack",true)==stock);
        frame.use("minecraft:diamond_sword",true,false);
        assert(bank.pick("new_inspect_left","inspect",true)==&light.at("show_edge_left"));
        prefs.setAction("kind:sword|attack","Heavy","pack:light");
        assert(bank.pick("attack_1","attack")==&heavy.at("first_cut"));
        assert(bank.pick("new_inspect_right","inspect")==&light.at("show_edge_right"));
        prefs.setPack("kind:sword","PUNCHY");
        assert(prefs.animationPackTypeSelections.empty() && bank.pick("attack_1","attack")==stock);
        prefs.setPack("specific:minecraft:iron_sword","heavy");
        assert(prefs.forced("specific:minecraft:iron_sword"));
        frame.use("minecraft:iron_sword",false,false);
        assert(bank.pick("attack_1","attack")==&heavy.at("custom_cut"));
        assert(bank.pick("attack_1","attack",true)==stock);
        prefs.setPack("specific:minecraft:iron_sword",mix::inherit);
        assert(!prefs.forced("specific:minecraft:iron_sword"));
        frame.use("minecraft:iron_sword",false,false);
        assert(bank.pick("attack_1","attack")==stock);
        prefs.setPack("kind:sword","removed");
        assert(bank.pick("attack_1","attack")==&light.at("first_cut"));
        { mix::Scope nested(nullptr,prefs,&bank);assert(bank.pick("attack_1","attack")==stock); }
        assert(bank.pick("attack_1","attack")==&light.at("first_cut"));
        std::thread independent([&]{assert(bank.pick("attack_1","attack")==stock);});
        independent.join();
        frame.use("minecraft:iron_pickaxe",false,false);
        assert(bank.pick("attack_1","attack")==stock);
        assert(bank.pick("new_mining_forward_loop","mining")==&heavy.at("new_mining_forward_loop"));
    }
    assert(bank.pick("attack_1","attack")==stock);
    {
        assert(packs->triggers.size()==2 && packs->triggers.at(0).id=="demo_edge");
        auto token=packs->triggers.at(0).token;
        mix::Preferences active;
        mix::Scope draw(packs.get(),active,&bank);
        draw.use("minecraft:iron_sword",false,false);
        draw.use("minecraft:golden_sword",true,false);
        auto choose=[&](unsigned mask){return inspect_timing::choose(&bank,packs->triggers,mask,true,true);};
        auto press=choose(1);
        assert(press.token==token && !press.left);
        auto clip=inspection::findClip(&bank,{},false,token);
        assert(clip==&light.at("show_edge_right"));
        active.setPack("kind:sword","heavy");
        assert(inspection::findClip(&bank,{},false,token)==&heavy.at("show_edge_right"));
        active.setPack("kind:sword","punchy");
        assert(!choose(1).token);
        active.setPack("kind:sword","light");
        draw.use("minecraft:iron_pickaxe",false,false);
        assert(choose(1).left && !choose(2).token);
        assert(inspection::findClip(&bank,{},true,token)==&light.at("show_edge_left"));
        draw.use("minecraft:diamond_sword",false,false);
        Gesture state;
        auto go=[&](int tick,Owner mode,TriggerPress action) {
            return state.update(mode,{12,0,1,30},31,tick,Grip::Blade,Grip::Blade,false,false,true,false,
                                {},{},0,1,Gesture::Draw::Ready,action);
        };
        auto first=go(50,Owner::Standalone,press);
        assert(first.actor && first.trigger==token && first.style==InspectStyle::Pack);
        auto timed=inspection::bindReplacement(state,first,bank,*clip);
        assert(timed.seconds()==1.f && go(55,Owner::Standalone,{}).actor);
        assert(!go(56,Owner::Combat,press).actor);
        assert(!go(57,Owner::Standalone,{}).actor);
        auto p=motion_stream::Access::capture(timed,1.f);
        p.main=1;p.off=2;
        assert(p.valid(60));
        motion_stream::Playback replay{p,10.};
        auto seek=replay.inspect(1,Grip::Blade,Grip::Blade,{},{},&bank);
        assert(seek.trigger==token && seek.replayProgress==.5f);
        assert(!replay.inspect(1,Grip::Blade,Grip::Blade,{},{}).actor);
        replay.packet.reserved=0;
        assert(!replay.packet.valid(60));
        replay.packet.reserved=token+1;
        assert(!replay.inspect(1,Grip::Blade,Grip::Blade,{},{},&bank).actor);
        ShortcutInput input;
        ShortcutInput::Keys keys{'I','J',0,'P','H'};
        keys[31]='Z';
        for (auto slot:{4,31}) {
            auto mask=1u<<slot;
            assert(!input.frame(keys,1,0,false));
            input.event(keys,keys[slot],true,false,false);
            assert(input.frame(keys,1,mask,false)==mask);
            assert(!input.frame(keys,1,mask,false));
            input.event(keys,keys[slot],false,false,false);
            input.event(keys,keys[slot],true,true,false);
            assert(!input.frame(keys,1,mask,false));
            input.event(keys,keys[slot],false,false,false);
        }
        std::puts("PASS imported controls, hand priority, clip selection, combat handoff, seek and edge input");
    }
    if (argc==4) {
        auto real=mix::load(argv[3]);
        assert(real && !real->rows.empty());
        prefs.setPack("specific:minecraft:splash_potion","potion");
        mix::Scope frame(real.get(),prefs,&bank);
        frame.use("minecraft:splash_potion",false,false);
        auto c=bank.pick("throw_potions_right","useitem");
        assert(c && c->potionSource && c==&real->banks.at("pack:potion").clips.at("throw_potions_right"));
        prefs.setPack("kind:sword","supplied");
        frame.use("minecraft:diamond_sword",false,false);
        auto s=StrikeSelection{}.select(bank,"minecraft:diamond_sword",21,false);
        assert(s.clip==&real->banks.at("pack:supplied").clips.at("attack_1"));
        std::puts("PASS supplied 3.2d and Just 3D Potions first-person imports");
    }
    std::puts("PASS resource order, named replacements, action overrides, force, reset, missing pack and draw isolation");
}
