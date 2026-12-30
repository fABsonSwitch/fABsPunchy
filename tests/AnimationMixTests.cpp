#include "AnimationMixLoader.h"
#include "StrikeSelection.h"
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
