#include "Change.h"
#include "SwitchDisplay.h"
#include "AirMotion.h"
#include "StrikePlayback.h"
#include "Mining.h"
#include "SpecialRoute.h"
#include "ConsumePlayback.h"
#include "Mobility.h"
#include "UseDispatch.h"
#include <cassert>
#include <iostream>
#include <vector>
using namespace punchy;
using namespace punchy::client::uses;

struct Stack {
    short id{},aux{};
    bool damage{},empty{};
    bool isNull() const{return empty;}
    short getId() const{return id;}
    short getAuxValue() const{return aux;}
    bool isDamageableItem() const{return damage;}
};
void blendTests(clips::Bank const& bank) {
    using K=Change::Kind;
    constexpr Selection key{8,0,1,14};
    Change change;
    auto show=[&](int tick,int slot,int held,int drawn,K kind=Change::Kind::Ordinary,float partial=0) {
        return change.update(&bank,{8,0,slot,held},&bank,Owner::Standalone,tick,partial,
                             1,{held},{drawn},true,false,false,false,kind);
    };
    auto same=[](clips::Hand const& a,clips::Hand const& b) {
        return a.arm==b.arm && a.item==b.item;
    };
    auto valid=[](clips::Hand const& p) {
        for(int i=0;i<4;++i)assert(std::isfinite(glm::length(p.arm[i])+glm::length(p.item[i])));
        assert(std::abs(glm::determinant(p.arm)-1.f)<.001f);
    };
    assert(EquipBlend::remaining(0,0,2)==1 && EquipBlend::remaining(0,1.5f,2)==0);
    assert(std::abs(EquipBlend::remaining(0,1,3.4f)-.125f)<.00001f);
    int cuts=0;
    for(auto kind:{K::Sword,K::Spear})for(int t=0;t<=14;++t) {
        change={};
        show(0,1,14,14);
        auto lower=show(1,2,15,14,kind);
        assert(lower.name=="hand_out");
        auto raise=show(2,2,15,15,kind);
        assert(raise.raising && same(lower.main,raise.main)==(kind!=K::Spear));
        for(int i=1;i<=t;++i)raise=show(2+i,2,15,15,kind);
        if(kind==K::Spear && t<4)assert(std::abs(glm::determinant(raise.main.item))<.00001f);
        auto cut=show(3+t,3,16,15);
        assert(cut.name=="hand_out" && same(cut.main,raise.main));
        assert(same(cut.main,show(3+t,3,16,15).main));
        for(int s=1;s<8;++s)valid(show(3+t,3,16,15,K::Sword,s/8.f).main);
        auto end=show(6+t,3,16,15);
        auto expected=equipFrame(bank.sample(bank.clips.at("hand_out"),t<4?.375f:.3417f,false),Change::palm(false));
        for(int k=0;k<4;++k)assert(glm::length(end.main.arm[k]-expected.arm[k])<.0001f);
        ++cuts;
    }
    std::cout<<"PASS "<<cuts<<" interrupted raises start at the last rendered pose, including a zero-scale spear\n";
    for(int delay:{5,6}) {
        Equip e;
        auto at=[&](int t,int slot,int held,int drawn) {
            return e.update(t,0,slot,drawn,held,1,true,2,2,.375f,2);
        };
        at(0,1,11,11);
        at(1,2,12,11);
        for(int t=2;t<=delay;++t)at(t,2,12,11);
        at(delay+1,3,13,11);
        assert(e.direct==(delay==5) && e.phase==Equip::Lower);
        at(delay+2,3,13,13);
        assert(e.phase==Equip::Raise);
    }
    std::cout<<"PASS 5-tick rapid input window, stale stack withheld until the new item arrives\n";
    for(bool mining:{false,true}) {
        change={};
        Mining mine;
        StrikePlayback strike;
        clips::Hand previous;
        for(int t=0;t<=5;++t) {
            show(t,1,14,14);
            if(mining) {
                auto p=mine.update(&bank,key,"minecraft:diamond_pickaxe",t,.5f,1,{0,true,true,true});
                assert(p.active);
                previous={p.hand.arm,Traversal::toolGrip(p.hand,"minecraft:diamond_pickaxe")};
            } else {
                auto p=strike.update(&bank,key,"minecraft:diamond_sword",t,.5f,1,{0,false,false,false});
                assert(p.active);
                previous={p.hand.arm,Traversal::strikeGrip(p.hand,"minecraft:diamond_sword",false)};
            }
            change.rememberAction(previous);
        }
        assert(change.mainChanged({8,0,2,15},15) && !change.mainChanged(key,14));
        auto cut=show(6,2,15,14);
        assert(cut.name=="hand_out" && same(cut.main,previous));
        auto mixed=show(7,2,15,14);
        valid(mixed.main);
        assert(!same(mixed.main,previous) && change.mainPlaying());
        assert(show(8,2,15,15).name=="hand_in");
        // The next accepted swing aborts the current visual cycle.
        change={};
        assert(!show(9,2,15,15).mainActive && !change.mainPlaying());
    }
    std::cout<<"PASS attack and mining interrupted by a switch, fresh action aborts a raise\n";
    for(bool out:{false,true}) {
        clips::Bank reduced;
        auto name=out?"hand_out":"hand_in";
        reduced.clips.emplace(name,bank.clips.at(name));
        change={};
        auto reducedFrame=[&](int t,int slot,int held,int drawn) {
            return change.update(&reduced,{8,0,slot,held},&bank,Owner::Standalone,t,0,1,
                                 {held},{drawn},true,false);
        };
        reducedFrame(0,1,14,14);
        auto first=reducedFrame(1,2,15,out?14:15);
        assert(first.name==name && first.raising!=out);
        if(out)assert(!reducedFrame(2,2,15,15).mainActive && !change.playing());
    }
    std::cout<<"PASS a missing outgoing clip allows the raise, a missing incoming clip returns to idle\n";
}

void switchTests(clips::Bank const& bank) {
    using H=Change::Hands;
    using K=Change::Kind;
    using B=Change::Hold;
    using A=SpecialPlayback::Action;
    Change state;
    SpecialRoute route;
    SpecialRoute::Input input;
    auto frame=[&](int tick,H held,H shown,int slot=1,B hold=Change::Hold::Free,float partial=0,
                   float speed=1,K main=Change::Kind::Ordinary,K off=Change::Kind::Ordinary,bool models=false) {
        return state.update(&bank,{7,0,slot,int(held.main)},&bank,Owner::Standalone,tick,partial,speed,
                            held,shown,true,models && state.wantsPass(held),false,false,main,off,hold);
    };
    auto special=[&](int tick) {return route.update(&bank,input,tick,0,1);};
    auto occupation=[&](SpecialPlayback::Pose const& p) {
        return Change::occupation(p,input.usingItem || input.blocking,false,false,false);
    };
    // A busy frame can see the selected slot change before the rendered
    // item or the item-use duration has caught up.
    for(auto id:{"minecraft:bow","minecraft:crossbow","minecraft:iron_spear","minecraft:trident"}) {
        state={};route={};input={};
        input.key={7,0,1,12};
        input.id=id;
        frame(0,{12},{12});
        input.usingItem=true;
        for(int t=1;t<9;++t) {
            input.elapsed=t;
            auto p=special(t);
            bool ranged=p.action==A::Bow || p.action==A::Load;
            assert(p.active && occupation(p)==(ranged?B::Ranged:B::Use));
            assert(!frame(t,{12},{12},1,occupation(p)).mainActive);
        }
        input.key={7,0,2,13};
        input.id="minecraft:iron_sword";
        auto stale=occupation(special(9));
        assert(stale==B::Use && !frame(9,{13},{12},2,stale).mainActive);
        input.usingItem=false;
        assert(frame(10,{13},{12},2,occupation(special(10))).name=="hand_out");
        assert(frame(11,{13},{13},2).name=="hand_in");
    }
    state={};route={};input={};
    input.key={7,0,1,12};input.id="minecraft:crossbow";
    frame(0,{12},{12});
    for(int t=1;t<=36;++t) {
        input.elapsed=t;
        input.usingItem=t<25;
        input.charged=t>=25 && t<28;
        auto p=special(t);
        if(t==28)assert(p.action==A::Shot);
        assert(!frame(t,{12},{12},1,occupation(p)).mainActive);
    }
    std::cout<<"PASS bow, crossbow, spear and trident use defer the incoming slot, no reload or fire equip\n";
    for(bool left:{false,true}) {
        state={};route={};input={};
        input.key={7,0,1,left?10:12};
        input.offId=left?12:10;
        input.id=left?"minecraft:iron_axe":"minecraft:shield";
        input.off=left?"minecraft:shield":"minecraft:arrow";
        input.blocking=true;
        input.usingItem=input.offUse=left;
        H old=left?H{10,12}:H{12,10};
        H next=left?H{11,12}:H{12,11};
        for(int t=0;t<=6;++t) {
            if(t==4) {
                if(left) {input.key.slot=2;input.key.item=11;input.id="minecraft:diamond_axe";}
                else input.offId=11;
            }
            auto p=special(t);
            assert(p.action==A::Guard && p.left==left && std::abs(p.time-t*.05f)<.0001f);
            auto q=frame(t,t<4?old:next,t<5?old:next,input.key.slot,occupation(p));
            assert(q.mainActive==(left && t>=4) && q.offActive==(!left && t>=4) && !q.transfer);
        }
    }
    std::cout<<"PASS opposite hand equip and continuous guard on either side\n";
    for(bool interrupt:{false,true}) {
        state={};route={};input={};
        input.key={7,0,1,12};input.id="minecraft:trident";
        input.usingItem=input.loyalty=true;
        input.elapsed=15;
        frame(0,{12},{12},1,occupation(special(0)));
        input.usingItem=false;input.id={};input.key.item=-1;
        auto thrown=special(1);
        assert(thrown.action==A::Throw && occupation(thrown)==B::Throw);
        assert(!frame(1,{},{12},1,occupation(thrown)).mainActive);
        if(interrupt) {
            input.key={7,0,2,14};input.id="minecraft:bow";
            assert(frame(2,{14},{},2,occupation(special(2))).name=="hand_out");
            assert(frame(3,{14},{14},2).name=="hand_in");
        } else {
            for(int t=2;t<7;++t)assert(!frame(t,{},{},1,occupation(special(t))).mainActive);
            input.id="minecraft:trident";input.key.item=12;
            for(int t=7;t<=13;++t)assert(!frame(t,{12},{12},1,occupation(special(t))).mainActive);
            assert(frame(14,{12},{12}).name=="hand_out");
            frame(15,{12},{12});frame(16,{12},{12});
            assert(frame(17,{12},{12}).name=="hand_in");
        }
    }
    std::cout<<"PASS Loyalty pickup waits through tick 12, a fresh slot interrupts the throw immediately\n";
    for(bool off:{false,true}) {
        state={};
        ConsumePlayback drink;
        Selection owner{7,0,1,22};
        H potion=off?H{11,22}:H{22};
        for(int t=0;t<=8;++t) {
            auto p=drink.update(&bank,owner,"minecraft:potion",t,0,1,{Use::Drink,true,true,off});
            assert(p.active);
            auto hold=Change::occupation({},true,p.active,false,p.left);
            assert(!frame(t,potion,potion,1,hold).mainActive);
        }
        owner.slot=2;
        auto cancel=drink.update(&bank,owner,"minecraft:potion",9,0,1,{Use::None,false,false,off});
        assert(cancel.sync && !cancel.active);
        auto next=potion;
        next.main=23;
        assert(frame(9,next,potion,2,Change::occupation({},false,cancel.active,false,off)).name=="hand_out");
        assert(frame(10,next,next,2).name=="hand_in");
        state={};
        frame(0,potion,potion);
        H result=off?H{11,24}:H{24};
        frame(1,result,potion,1,off?B::ConsumeOff:B::ConsumeMain);
        frame(2,result,result,1,off?B::ConsumeOff:B::ConsumeMain);
        auto p=frame(3,result,result);
        assert(!p.mainActive && !p.offActive);
    }
    for(bool empty:{false,true}) {
        state={};
        Dispatch dispatch;
        Selection old{7,0,1,22},result{7,0,1,empty?-1:22},next{7,0,2,23};
        Event event{old,result,"minecraft:splash_potion",{1,UseKind::Air,false,false},1,0,empty?-1:0,
                    Owner::Standalone,true,false};
        mailbox.discard(1);
        assert(mailbox.record(event,false));
        frame(0,{22},{22});
        auto thrown=dispatch.update(&bank,1,Owner::Standalone,1,0,1,{result,old,event.resultAux},{},true);
        assert(thrown.pose.active);
        auto held=H{result.item};
        frame(1,held,{22},1,Change::occupation({},false,false,thrown.pose.active,thrown.left));
        auto cancel=dispatch.update(&bank,1,Owner::Standalone,2,0,1,{next,result,0},{},true);
        assert(!cancel.pose.active);
        assert(frame(2,{23},held,2,Change::occupation({},false,false,cancel.pose.active,cancel.left)).name=="hand_out");
        assert(frame(3,{23},{23},2).name=="hand_in");
    }
    std::cout<<"PASS interrupted drinks, thrown potions, accepted result stacks and no phantom bottle equip\n";
    state={};
    frame(0,{11},{11});
    assert(frame(1,{12},{12},2).name=="hand_out");
    assert(frame(2,{11},{11},1).name=="hand_in");
    for(int t=3;t<=22;++t) {
        auto p=frame(t,{11},{11},1,B::Free,0,t%2?.25f:3.f);
        assert(p.mainActive==(t<22));
    }
    state={};
    frame(0,{11,12},{11,12});
    auto full=frame(1,{12,11},{11,12});
    assert(full.mainActive && full.offActive && !full.transfer);
    for(int i=2;i<7;++i)frame(i,{12,11},{11,12});
    auto back=frame(7,{11,12},{11,12},1,B::Free,0,1,K::Spear,K::Sword);
    assert(back.name=="hand_in_spear" && back.offActive && glm::determinant(back.main.item)<.0001f);
    assert(std::abs(glm::determinant(back.off.item)-1.f)<.001f);
    for(int t=8;t<=40;++t) {
        auto p=frame(t,{11,12},{11,12},1,B::Free,0,t%2?.25f:3.f,K::Spear,K::Sword);
        assert(p.mainActive==(t<40) && p.offActive==(t<27));
    }
    std::cout<<"PASS instant renderer switch, rapid hotbar reversal and full-hand swap, rate-independent spear and ordinary timing\n";
    for(int delay:{4,5,7,8}) {
        state={};
        auto swap=[&](int tick,H hands,float partial=0) {
            return frame(tick,hands,hands,1,B::Free,partial,.25f,K::Ordinary,K::Ordinary,true);
        };
        assert(!state.wantsPass({11}));
        swap(0,{11});
        assert(state.wantsPass({-1,11}) && !state.wantsPass({11}));
        assert(swap(1,{-1,11}).name=="swap_item_right");
        for(int i=2;i<1+delay;i+=3)swap(i,{-1,11});
        auto p=swap(1+delay,{11});
        assert(p.name==(delay<=7?"swap_item_toss_right":"swap_item_back_right"));
        assert(p.left==(delay>=5));
        for(int t=delay+2;t<delay+80;++t) {
            auto q=swap(t,{11});
            if(q.flight>=0)assert(q.flight<1 && q.flightTicks>0);
            if(t==delay+79)assert(!q.transfer && !q.mainActive && !q.offActive && !state.wantsPass({11}));
        }
    }
    state={};
    frame(0,{11},{11});frame(1,{12},{11},2);
    assert(state.playing());
    assert(!state.update(nullptr,{7,0,2,12},&bank,Owner::Standalone,2,0,1,{12},{12},true,true).mainActive);
    assert(!state.playing() && !frame(3,{12},{12},2).mainActive);
    clips::Bank missing;
    assert(!state.update(&missing,{7,0,1,11},&bank,Owner::Standalone,4,0,1,{11},{12},true,true).mainActive);
    assert(!state.playing() && !frame(5,{11},{11}).mainActive);
    std::cout<<"PASS reversal at 4/5/7/8 ticks, toss settlement, missing bank and missing clip fallback\n";
    AirMotion jump;
    state={};
    int samples=0;
    for(int t=0;t<64;++t) {
        bool airborne=t>1 && t<34;
        float vy=t<8?.3f:-.7f;
        jump.step(airborne,vy,airborne?3.f:0.f);
        for(int i=0;i<3;++i) {
            jump.frame(1.f/60,!airborne,false,t==2,vy,3.f);
            int slot=t/7%2;
            H held{slot?50:60,slot?60:50};
            auto p=frame(t,held,held,slot,B::Free,i/3.f);
            if(!p.mainActive || !p.offActive)continue;
            for(bool left:{false,true}) {
                auto air=jump.travel(glm::mat4{1},i/3.f,left);
                auto const& pose=left?p.off:p.main;
                auto contact=glm::vec4(Change::palm(left),1);
                assert(glm::length((air*pose.arm-air*pose.item)*contact)<.00001f);
                ++samples;
            }
        }
    }
    assert(samples>250);
    std::cout<<"PASS "<<samples<<" hand contacts through jump, free fall, landing and repeated changes\n";
}

static void finalThrowMix(clips::Bank const& bank) {
    mix::Catalog catalog;
    auto& slot=catalog.slots["kind:throw_group"];
    slot.id="kind:throw_group";
    slot.order={"pack:fixture"};
    auto& action=slot.actions["useitem"];
    action.key="kind:throw_group|useitem";
    auto replacement=bank.clips.at("throw_item");
    replacement.length=.025f; // distinguish its finished pose from the longer stock throw
    action.providers["pack:fixture"]["throw_item"]=&replacement;
    mix::Preferences prefs;
    for (auto id:{"minecraft:egg","minecraft:snowball","minecraft:ender_pearl","minecraft:ender_eye",
                  "minecraft:experience_bottle","minecraft:splash_potion","minecraft:lingering_potion",
                  "minecraft:wind_charge"}) {
        assert(mix::kind(id,false)==slot.id);
        for (bool left:{false,true}) for (auto kind:{UseKind::Air,UseKind::Block,UseKind::Drop}) {
            if (left && kind==UseKind::Drop) continue;
            for (bool early:{false,true}) {
                mailbox.clear();
                Dispatch dispatch;
                Selection old{1,0,0,72},empty{1,0,0,-1};
                Event event{old,old,id,{20,kind,left,false},0,3,3,Owner::Standalone,true,false,true};
                assert(mailbox.record(event,false));
                auto draw=[&](bool full,int tick) {
                    mix::Scope scope(&catalog,prefs,&bank);
                    scope.use(full?id:"minecraft:air",left,false);
                    scope.use("minecraft:egg",!left,false);
                    auto prior=scope.hands[left];
                    auto shown=full?old:empty;
                    Dispatch::Hand held{shown,shown,full?3:-1},idle{empty,empty,-1};
                    auto frame=dispatch.update(&bank,0,Owner::Standalone,tick,.5f,1.f,
                        left?idle:held,left?held:idle,true,nullptr,std::nullopt,false,nullptr,&scope);
                    assert(scope.hands[left]==prior && scope.hands[!left]==&slot && clips::MixLookup::active==&scope);
                    assert(frame.pose.active && frame.pose.name=="throw_item" && frame.left==left);
                    assert(frame.pose.time==replacement.length);
                };
                if (!early) draw(true,20);
                draw(false,early?20:21);
            }
        }
    }
    mailbox.clear();
    std::cout<<"PASS 80 last-stack throws with a replacement pack, both hands and delayed consumption\n";
}

int main(int argc,char** argv) {
    assert(argc==2);
    {
        unsigned count=0;
        auto checkWeapon=[&](std::string const& id) {
            assert(handItem(id) && Change::raiseName(Change::kind(id))=="hand_in");
            ++count;
        };
        for (auto tier:{"wooden","stone","golden","iron","diamond","netherite"})
            for(auto family:{"dagger","longsword","greatsword","tachi","spear"})
                checkWeapon(std::string{"epicfight:"}+tier+"_"+family);
        checkWeapon("epicfight:bokken");
        checkWeapon("epicfight:uchigatana");
        assert(count==32 && !handItem("epicfight:glove") && !handItem("other:iron_spear"));
        std::cout<<"PASS 32 Epic Fight weapon defaults with paired glove exclusion\n";
    }
    auto bank=clips::Bank::read(argv[1]);
    finalThrowMix(bank);
    switchTests(bank);
    {
        SwitchDisplay display;
        Change controller;
        auto at=[&](int tick,int actual,int drawn,Change::Kind kind) {
            Selection key{42,0,actual,actual};
            bool forced=display.select(key,actual,drawn,tick,&bank,Owner::Standalone,false,true);
            return controller.update(&bank,key,&bank,Owner::Standalone,tick,0,1,
                {actual},{forced?actual:drawn},true,false,false,false,kind,Change::Kind::Ordinary,
                Change::Hold::Free,forced && display.forced);
        };
        using K=Change::Kind;
        assert(!at(0,1,1,K::Ordinary).mainActive);
        assert(at(1,2,1,K::Hoe).name=="hand_out");
        assert(at(2,3,1,K::Sword).name=="hand_in");
        for(int tick=3;tick<=8;++tick) {
            auto p=at(tick,4,tick<6?1:4,K::Spear);
            assert(p.name=="hand_in_spear");
            auto size=glm::length(p.main.item[0]);
            if(tick<7)assert(size<.0001f);
            else if(tick==7)assert(size>.39f && size<.41f);
            else assert(size>.999f);
        }
        std::cout<<"PASS joint rapid display and equip, no premature spear, then 0.4 and full scale\n";
    }
    blendTests(bank);
    assert(Equip::token(Stack{-1})!=-1 && Equip::token(Stack{-90})!=Equip::token(Stack{90}));
    assert(Equip::token(Stack{0,0,false,true})==-1);
    assert(Equip::token(Stack{20,4})!=Equip::token(Stack{20,5}));
    assert(Equip::token(Stack{20,4,true})==Equip::token(Stack{20,5,true}));
    std::cout<<"PASS signed IDs, empty, auxiliary variants, damage exclusion\n";
    using K=Change::Kind;
    std::vector<std::pair<std::string,K>> weapons{
        {"trident",K::Trident},{"bow",K::Bow},{"crossbow",K::Crossbow},
        {"shield",K::Shield},{"mace",K::Mace},{"fishing_rod",K::Rod}
    };
    for(auto material:{"wooden","stone","copper","golden","iron","diamond","netherite"}) {
        for(auto const& [name,type]:std::vector<std::pair<std::string,K>>{
            {"spear",K::Spear},{"sword",K::Sword},{"pickaxe",K::Pick},
            {"axe",K::Axe},{"shovel",K::Shovel},{"hoe",K::Hoe}})
            weapons.emplace_back(material+std::string{"_"}+name,type);
    }
    assert(weapons.size()==48 && Change::kind("other:diamond_sword")==K::Ordinary &&
           Change::kind("minecraft:map")==K::Ordinary && Change::kind("minecraft:spyglass")==K::Ordinary);
    int count{};
    for(bool mesh:{false,true})for(auto const& [name,type]:weapons) {
        auto id="minecraft:"+name;
        assert(Change::kind(id)==type);
        Change test;
        auto render=[&](int tick,int selected,int actual,int slot=1) {
            int token=selected;
            return test.update(&bank,{1,0,slot,token},&bank,Owner::Standalone,tick,.25f,1.f,
                             {selected},{actual},true,mesh,false,false,selected==12?type:K::Ordinary);
        };
        assert(!render(0,11,11).mainActive);
        assert(render(1,12,11,2).name=="hand_out");
        for(int t=2;t<5;++t)assert(render(t,12,11,2).name=="hand_out");
        auto raise=render(5,12,12,2);
        assert(raise.raising && raise.name==(type==K::Spear?"hand_in_spear":"hand_in"));
        for(int t=0;t<36;++t) {
            auto p=render(5+t,12,12,2);
            assert(p.mainActive==(t<(type==K::Spear?33:20)));
            if(type==K::Spear && t<4)assert(std::abs(glm::determinant(p.main.item))<.0001f);
            if(type==K::Spear && t>=5)assert(glm::determinant(p.main.item)>.99f);
            auto palm=glm::vec4(Change::palm(false),1);
            assert(glm::length((p.main.arm-p.main.item)*palm)<.00001f);
        }
        assert(render(41,11,12,1).name=="hand_out");
        assert(render(42,11,11,1).name=="hand_in");
        ++count;
    }
    std::cout<<"PASS "<<count<<" weapon routes across both modes, late hand changes, clip names, scale, duration, grip and unequip\n";
    using H=Change::Hands;
    Change change;
    int level{}, other{};
    auto at=[&](int t,H held,H shown,int slot=1,float alpha=0,bool pass=true,bool lantern=false) {
        return change.update(&bank,{1,0,slot,int(held.main)},&level,Owner::Standalone,t,alpha,
                             1.f,held,shown,true,pass,lantern,lantern);
    };
    assert(!at(0,{11},{11}).mainActive);
    assert(at(1,{12},{11}).mainActive);
    assert(at(2,{13},{11},2).mainActive);
    auto hold=at(5,{13},{11},2);
    assert(hold.mainActive && at(6,{13},{11},2).main.arm==hold.main.arm);
    assert(at(7,{13},{13},2).mainActive);
    assert(at(8,{},{13},3).mainActive && at(9,{},{},3).mainActive);
    assert(!at(10,{},{},4).transfer);
    assert(at(11,{14},{},5).mainActive && at(12,{14},{14},5).mainActive);
    assert(!at(18,{14},{14},5).mainActive);
    assert(!at(19,{14},{14},5).mainActive && at(20,{14},{14},6).mainActive);
    assert(!change.update(&bank,{1,0,6,14},&other,Owner::Build,21,0,1,{14},{14},true,true).mainActive);
    assert(!change.update(&bank,{1,0,7,15},&level,Owner::Combat,22,0,1,{15},{14},true,true).mainActive);
    assert(!at(2,{13},{13},2).mainActive);
    std::cout<<"PASS same-slot change, stale renderer, rapid switches, both empty directions, camera gap, world and owner reset\n";
    change={};
    at(0,{42},{42});
    auto pass=at(1,{-1,42},{42});
    assert(pass.transfer && pass.name=="swap_item_right" && !pass.left);
    assert(!at(5,{-1,42},{-1,42},1,.39f).left);
    assert(at(5,{-1,42},{-1,42},1,.41f).left);
    auto toss=at(6,{42},{-1,42});
    assert(toss.name=="swap_item_toss_right" && toss.left);
    auto airborne=at(10,{42},{42});
    assert(airborne.flight>0 && airborne.flight<1);
    assert(!at(14,{42},{42}).left);
    assert(!at(15,{42},{42},1,0,false).transfer);
    glm::vec3 a{.1f,.3f,.4f},b{-.3f,.2f,.5f};
    assert(Change::arc(a,b,0,4.6f)==a && Change::arc(a,b,1,4.6f)==b);
    assert(Change::arc(a,b,.5f,4.6f).y>.35f);
    change={};
    at(0,{-1,42},{-1,42});
    assert(at(1,{42},{-1,42}).name=="swap_item_back_right");
    assert(!at(2,{42},{42},2).transfer);
    change={};
    at(0,{31,32},{31,32});
    auto full=at(1,{32,31},{31,32});
    assert(full.mainActive && full.offActive && !full.transfer);
    change={};
    at(0,{42},{42});
    auto native=at(1,{-1,42},{42},1,0,false);
    assert(native.mainActive && native.offActive && !native.transfer);
    std::cout<<"PASS actual transfer cues, .22 boundary, toss flight and catch, reverse, slot change, both occupied and native fallback\n";
    change={};
    for(int i=0;i<60;++i) {
        auto p=at(i,{10+i,80+i},{9+i,79+i},i%9,.5f,false,true);
        assert(!p.mainActive && !p.offActive);
    }
    Mobility stable,swaps;
    Mobility::Input q{};
    q.lanternMain=q.lanternOff=true;
    q.dt=1.f/60;
    for(int t=0;t<160;++t) {
        q.motion.pitch=float(20*std::sin(t*.07));
        q.motion.yaw=float(60*std::sin(t*.05));
        Traversal::Layer x[2]{},y[2]{};
        auto base=stable.update(&bank,{1,0,1,20},21,t,.65f,q,x,{});
        auto turned=swaps.update(&bank,{1,0,t%9,20+t%10},21+t%10,t,.65f,q,y,{});
        for(int j=0;j<2;++j) {
            assert(base.lantern[j].x==turned.lantern[j].x && base.lantern[j].z==turned.lantern[j].z);
            assert(stable.lantern[j].velocity.z==swaps.lantern[j].velocity.z);
        }
    }
    q.lanternMain=false;
    Traversal::Layer arms[2]{};
    swaps.update(&bank,{1,0,2,9},20,160,.5f,q,arms,{});
    assert(!swaps.lantern[0].initialized && swaps.lantern[1].initialized);
    int samples{};
    float worst{};
    for(bool left:{false,true})for(auto name:{"hand_out","hand_in"}) {
        auto const& clip=bank.clips.at(name);
        for(int i=0;i<=240;++i) {
            auto hand=equipFrame(bank.sample(clip,clip.length*i/240.f,left),Change::palm(left));
            auto anchor=glm::vec4(Change::palm(left),1);
            assert(glm::length(hand.arm*anchor-hand.item*anchor)<.00001f);
            auto hook=LanternMotion::hook(left);
            Change::pin(hand.arm,hand.item,hook);
            LanternMotion::apply(hand.arm,hand.item,{42.f,-18.f},left);
            auto error=glm::length((hand.arm-hand.item)*glm::vec4(hook,1.f));
            assert(error<.00001f);
            worst=std::max(error,worst);
            ++samples;
        }
    }
    std::cout<<"PASS 60 uninterrupted lantern changes, 160 spring comparisons per hand, "
             <<samples<<" hook and palm samples, max hook error "<<worst<<" blocks\n";
    Selection old{1,0,3,72},empty{1,0,3,-1};
    Event event{old,old,"minecraft:egg",{23,UseKind::Drop,false,false},0,3,3,Owner::Standalone,true,false};
    auto deliver=[&](Dispatch& dispatch,int tick,bool held) {
        return dispatch.update(&bank,0,Owner::Standalone,tick,.25f,1,
                  {held?old:empty,held?old:empty,held?3:-1},{},true);
    };
    Dispatch dispatch;
    assert(mailbox.record(event,false));
    assert(deliver(dispatch,24,false).pose.name=="throw_item");
    assert(!take(0,empty,24));
    event.input.triggerTick=26;
    assert(mailbox.record(event,false));
    assert(deliver(dispatch,26,true).pose.active);
    assert(deliver(dispatch,27,false).pose.name=="throw_item");
    event.input.triggerTick=30;
    assert(mailbox.record(event,false) && !take(0,empty,34));
    event.input.triggerTick=35;
    assert(mailbox.record(event,false) && !take(0,{1,0,4,-1},35));
    event.after.item=11;
    assert(!mailbox.record(event,false));
    event.after=old;event.input.kind=UseKind::Air;
    assert(mailbox.record(event,false) && !take(0,empty,36));
    std::cout<<"PASS delayed accepted last drop before and after dispatch, expiry, slot switch, replacement rejection, non-drop unchanged\n";
}
