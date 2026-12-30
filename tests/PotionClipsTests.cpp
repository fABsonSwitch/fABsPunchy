#include "ConsumePlayback.h"
#include "UseDispatch.h"
#include "HeldModels.h"
#include "ConsumeDisplay.h"
#include "ItemVariants.h"
#include "ItemAppearance.h"
#include "Offhand.h"
#include <cassert>
#include <cstdio>

using namespace punchy;
constexpr Selection player{19,0,3,7};
static bool close(glm::mat4 const& a,glm::mat4 const& b) {
    for (int i=0;i<4;++i) if (!(glm::length(a[i]-b[i])<.0001f)) return false;
    return true;
}
static void drinks(clips::Bank const& bank, bool left) {
    for (std::string_view id : {"minecraft:potion","minecraft:honey_bottle","minecraft:ominous_bottle"}) {
        int duration = id=="minecraft:honey_bottle" ? 40 : 32;
        auto name = duration==40 ? (left?"drink_honey_left":"drink_honey_right")
                                 : (left?"use_drink_left":"use_drink_right");
        auto const& clip = bank.clips.at(name);
        ConsumePlayback playback;
        ConsumePlayback::Input input{Use::Drink,true,true,left};
        for (int tick=1;tick<duration;++tick) {
            input.potionTicks=tick;
            auto p=playback.update(&bank,player,id,100+tick,.5f,1,input);
            auto t=(float(tick)+.5f)/20.f;
            assert(p.name==name && p.dual && p.active && p.left==left && p.forceOriginal);
            assert(std::abs(p.time-t)<1.e-6f);
            if (tick>=5) {
                assert(close(p.hand.item,Traversal::at(clip,t,left).item));
                assert(close(p.support.arm,Traversal::at(clip,t,!left).arm));
            }
            auto scale=potions::gripScale(clip,t,left);
            assert(glm::length(p.scale-glm::mix(glm::vec3{1},scale,smooth(t/.25f)))<1.e-5f);
            auto repeat=playback.update(&bank,player,id,100+tick,.5f,1,input);
            assert(close(p.hand.arm,repeat.hand.arm) && repeat.scale==p.scale);
        }
        auto end=playback.update(&bank,player,"minecraft:glass_bottle",100+duration,0,1,
                                 {Use::None,false,true,left});
        assert(end.name==name && end.active && end.dual && end.forceOriginal==(duration==32));
        assert(end.phase==ConsumePlayback::Phase::End && end.sync==(duration==40));
        assert(close(end.hand.arm,Traversal::at(clip,duration*.05f,left).arm));
        auto last=playback.update(&bank,player,"minecraft:glass_bottle",100+duration,.5f,1,{});
        assert(last.name==name && last.time==clip.length && !last.forceOriginal && last.sync==(duration==32));
        auto next=playback.update(&bank,player,"minecraft:glass_bottle",101+duration,0,1,{});
        assert(!next.sync && next.weight<1 && next.dual);
        auto finished=playback.update(&bank,player,"minecraft:glass_bottle",106+duration,0,1,{});
        assert(!finished.active && !finished.dual && finished.scale==glm::vec3(1));
        for(int release:{1,3,9,18}) {
            playback={};
            input.potionTicks=release;
            auto before=playback.update(&bank,player,id,release,0,1,input);
            auto stop=playback.update(&bank,player,id,release,0,1,{});
            assert(stop.active && stop.dual && stop.name==name && stop.phase==ConsumePlayback::Phase::End);
            assert(!stop.sync && !stop.forceOriginal && close(stop.hand.item,before.hand.item));
            assert(close(stop.support.arm,before.support.arm) && stop.scale==before.scale);
            auto fade=playback.update(&bank,player,id,release+2,.5f,1,{});
            assert(fade.weight==.5f && fade.time==stop.time && fade.name==name);
            auto idle=playback.update(&bank,player,id,release+5,0,1,{});
            assert(!idle.active && !idle.sync && !idle.dual);
        }
    }
}
static void throws(clips::Bank const& bank,bool left) {
    for (auto id : {"minecraft:experience_bottle","minecraft:splash_potion","minecraft:lingering_potion"}) {
        auto name = left ? "throw_potions_left" : "throw_potions_right";
        auto const& clip=bank.clips.at(name);
        UsePlayback use;
        UsePlayback::Input input{20,UseKind::Air,left};
        auto slow=UsePlayback{}.update(&bank,player,id,25,0,.5f,input,true);
        assert(slow.time==.125f);
        auto launch=use.update(&bank,player,id,20,0,1,input,true);
        assert(launch.active && launch.name==name && launch.dual);
        auto released=use.update(&bank,player,id,22,0,1,input,true);
        assert(glm::all(glm::lessThan(released.scale,glm::vec3{.01f})));
        auto back=use.update(&bank,player,id,32,.5f,1,input,true);
        assert(back.time==.625f && back.scale==glm::vec3(1.2f));
        assert(close(back.hand.arm,Traversal::at(clip,.625f,left).arm));
        assert(close(back.support.arm,Traversal::at(clip,.625f,!left).arm));
        auto scaled=potions::scaleItem(back.hand.item,back.scale,left);
        assert(std::abs(glm::determinant(scaled)-1.728f)<1.e-4f);
        assert(!use.update(&bank,player,id,33,0,1,input,false).active);
        input.kind=UseKind::Drop;
        assert(UsePlayback{}.update(&bank,player,id,20,0,1,input,true).name=="throw_item");
    }
    UsePlayback::Input event{10,UseKind::Air,left};
    assert(UsePlayback{}.update(&bank,player,"minecraft:egg",10,0,1,event,true).name=="throw_item");
}

static void raises(clips::Bank const& bank,bool left) {
    for (auto id : {"minecraft:experience_bottle","minecraft:splash_potion","minecraft:lingering_potion"}) {
        potions::Ready state;
        auto at=[&](int tick,float partial=0.f,bool visible=true) {
            return state.update(&bank,player,4,id,left,tick,partial,.5f,visible);
        };
        auto start=at(0);
        assert(start.active && start.left==left && start.transfer!=left);
        assert(at(1).time==(left?.025f:.05f));
        for (int i=2;i<9;++i) assert(at(i).active);
        if (!left) {
            assert(at(9,.10f).transfer && !at(9,.12f).transfer);
            assert(!at(10,0,false).active && !at(11).transfer);
            for (int i=12;i<551;++i) assert(at(i).active);
            assert(at(551).time>=25 && at(551).time<25.1f);
        } else {
            for (int i=9;i<25;++i) assert(at(i).active);
            assert(!at(25).active && !at(26).active);
        }
        assert(!state.update(nullptr,player,4,id,left,560,0,1,true).active);
    }
    for (auto id : {"minecraft:potion","minecraft:ominous_bottle","minecraft:honey_bottle",
                    "minecraft:glass_bottle","minecraft:dragon_breath"})
        assert(potions::equip(id,left).empty());
}

static void fallback(clips::Bank const& bank, bool mesh) {
    ConsumePlayback::Input drink{Use::Drink,true,true};
    drink.potionTicks=mesh ? 3 : -1;
    auto sip=ConsumePlayback{}.update(&bank,player,"minecraft:potion",10,.25f,1,drink);
    assert(sip.active && sip.name=="drink_start" && !sip.dual);
    auto use=UsePlayback{}.update(&bank,player,"minecraft:splash_potion",10,.25f,1,
                                  {10,UseKind::Air},mesh);
    assert(use.active && use.name=="throw_item" && !use.dual);
}

namespace {
using namespace punchy::client::uses;
struct Stack {
    std::string name;
    int id{-1},aux{},data{};
    int mCount{1};
    bool isNull() const {return id==-1;}
    auto getTypeName() const {return name;}
    int getId() const {return id;}
    bool sameItemAndAuxAndBlockData(Stack const& b) const {return id==b.id && aux==b.aux;}
    bool hasSameUserData(Stack const& b) const {return data==b.data;}
};
Stack const sword{"minecraft:diamond_sword",101};
Stack const spear{"minecraft:iron_spear",102};
Stack const glass{"minecraft:glass_bottle",8};
constexpr Selection selection(int id,int slot=3) {return {player.actor,player.dimension,slot,id};}
static bool potionRoute(std::string_view id,bool left) {
    return !potions::throwing(id,left).empty();
}
static void foodAndBottle(clips::Bank const& bank) {
    Stack const apple{"minecraft:golden_apple",10};
    Stack const water{"minecraft:potion",11,0};
    Stack const effect{"minecraft:potion",11,14};
    Stack const honey{"minecraft:honey_bottle",12};
    int transitions{};
    for(bool left:{false,true})for(bool models:{false,true}) {
        ConsumeDisplay<Stack> display;
        auto at=[&](int tick,float partial,Stack const& source,Use kind,int elapsed,bool held=true,float rate=1) {
            auto const& main=left?sword:source;
            auto const& off=left?source:Stack{};
            return display.update(&bank,selection(main.id),&bank,Owner::Standalone,tick,partial,rate,
                main,off,source,kind,kind!=Use::None,held,left,true,models && kind==Use::Drink?elapsed:-1);
        };
        for(auto const& bottle:{water,effect,honey}) {
            display.clear();
            auto duration=bottle.id==honey.id?40:32;
            for(int tick=0;tick<duration;++tick) {
                auto pose=at(tick,.5f,bottle,Use::Drink,tick).pose;
                assert(pose.dual==models && pose.left==left && pose.active);
                assert(pose.name==(models?potions::drink(bottle.name,left):tick<7?"drink_start":"drink_loop"));
            }
            int syncs{};
            for(int step=0;step<=120;++step) {
                auto result=at(duration+step/4,(step%4)*.25f,glass,Use::None,-1);
                bool original=step<(models?(duration==32?2:0):91);
                if(result.pose.sync)++syncs;
                assert(result.completed==original);
                if(!result.pose.active)continue;
                assert(result.pose.name==(models?potions::drink(bottle.name,left):"drink_end"));
                assert(result.pose.forceOriginal==original && result.visual);
                assert(result.visual->id==(original?bottle.id:glass.id));
                if(original) assert(result.visual->aux==bottle.aux);
            }
            assert(syncs==1 && !display.playing());
            ++transitions;
        }
        for(auto const& food:{apple,water})for(bool complete:{false,true}) {
            display.clear();
            bool eat=food.id==apple.id;
            int duration=complete?32:9;
            for(int t=0;t<duration;++t) {
                auto pose=at(t,0,food,eat?Use::Eat:Use::Drink,t).pose;
                assert(pose.active && pose.dual==(!eat && models));
                if(eat)assert(pose.name==(t<5?"eat_start":"eat_loop"));
                if(t==10 && (eat || !models)) {
                    auto const& clip=bank.clips.at(eat?"eat_loop":"drink_loop");
                    assert(close(pose.hand.arm,Traversal::at(clip,pose.time,left).arm));
                }
            }
            auto stop=at(duration,0,food,Use::None,-1,complete);
            assert(stop.pose.active && stop.pose.phase==ConsumePlayback::Phase::End);
            assert(stop.pose.name==(eat?"eat_end":models?potions::drink(food.name,left):"drink_end"));
            assert(!stop.completed);
            int sync=stop.pose.sync;
            for(int t=1;t<=32;++t)sync+=at(duration+t,0,food,Use::None,-1,complete).pose.sync;
            assert(sync==int(complete) && !display.playing());
            ++transitions;
        }
        display.clear();
        assert(at(0,0,apple,Use::Eat,0).pose.name=="eat_start");
        auto changed=at(1,0,water,Use::Drink,0);
        assert(changed.visual && changed.visual->id==water.id && changed.pose.time==0);
        auto changedEffect=at(2,0,effect,Use::Drink,0);
        assert(changedEffect.visual && changedEffect.visual->aux==14 && changedEffect.pose.time==0);
        auto changedFood=at(3,0,apple,Use::Eat,0);
        assert(changedFood.visual && changedFood.visual->id==apple.id && changedFood.pose.name=="eat_start");
        ++transitions;
        if(!models) continue;
        for(float rate:{.5f,1.1f}) {
            display.clear();
            for(int t=0;t<32;++t)at(t,0,water,Use::Drink,t,true,rate);
            auto result=at(32,0,glass,Use::None,-1,true,rate);
            bool wrapped=rate>1;
            assert(result.pose.sync==wrapped && result.completed!=wrapped);
            assert(result.visual->id==(wrapped?glass.id:water.id));
            int sync=result.pose.sync;
            for(int t=33;t<76;++t)sync+=at(t,0,glass,Use::None,-1,true,rate).pose.sync;
            assert(sync==1 && !display.playing());
            ++transitions;
        }
    }
    std::printf("PASS %d held and released apple and bottle sequences, handoffs and type switches\n",transitions);
}
static float maxColumnError(glm::mat4 const& a,glm::mat4 const& b) {
    float error=0;
    for(int i=0;i<4;++i) error=std::max(error,glm::length(a[i]-b[i]));
    return error;
}
static void retainedThrows(clips::Bank const& bank) {
    assert(potions::speed(.1f/5.5f)==.5f/5.5f && potions::speed(11.f/5.5f)==7.f/5.5f);
    for(std::string id:{"minecraft:experience_bottle","minecraft:splash_potion","minecraft:lingering_potion"}) {
        constexpr auto key=selection(42);
        for(bool left:{false,true}) {
            auto const& clip=bank.clips.at(std::string(potions::throwing(id,left)));
            auto const& raise=bank.clips.at(std::string(potions::equip(id,left)));
            assert(clip.length==5.875f && clip.speed==1.f && !clip.loop);
            assert(raise.length==(left?.6073f:id=="minecraft:splash_potion"?25.f:25.0844f));
            assert(raise.holdLast!=left);
            UsePlayback use;
            auto held=Traversal::at(clip,.9583f,left);
            for(int step=0;step<=490;++step) {
                float t=step*.0125f;
                auto pose=use.update(&bank,key,id,100+step/4,(step%4)*.25f,1.f,{100,UseKind::Air,left},true);
                assert(pose.active==(step<490));
                if(!pose.active) continue;
                assert(std::abs(pose.time-std::min(t,5.875f))<1.e-6f);
                if(t>=.9583f && t<=5.875f) {
                    assert(close(pose.hand.arm,held.arm) && close(pose.hand.item,held.item));
                    assert(pose.scale==glm::vec3{1});
                }
            }
        }
        mailbox.clear();
        Dispatch dispatch;
        Dispatch::Hand main{key,key,7},empty{selection(-1),selection(-1),-1};
        potions::Ready ready;
        for(int t=0;t<100;++t)ready.update(&bank,key,7,id,false,t,0,1,true);
        Event event{key,key,id,{100,UseKind::Air},0,7,7,Owner::Standalone,true,false};
        assert(mailbox.record(event,false));
        UsePlayback unblended;
        for(int tick=100;tick<=222;++tick)for(float partial:{0.f,.49f,.5f}) {
            auto frame=dispatch.update(&bank,0,Owner::Standalone,tick,partial,1.f,main,empty,true,
                                       potionRoute,std::nullopt,false,&ready);
            auto rest=ready.update(&bank,key,7,id,false,tick,partial,1,true);
            auto fallback=unblended.update(&bank,key,id,tick,partial,1,event.input,true);
            auto const& pose=frame.pose;
            assert(rest.active && !rest.transfer && pose.active==fallback.active);
            if(tick==100 && !partial) {
                assert(close(pose.hand.item,rest.hand.item) && close(pose.support.arm,rest.support.arm));
                assert(!close(fallback.hand.item,rest.hand.item));
            }
            if(pose.active) assert(pose.weight==1.f && pose.scale==fallback.scale);
            if(tick==222 && partial==.49f) {
                float oldError=maxColumnError(fallback.hand.item,rest.hand.item);
                float newError=maxColumnError(pose.hand.item,rest.hand.item);
                std::printf("%s final item matrix error %.5f -> %.5f\n",id.c_str(),oldError,newError);
                assert(oldError>1.f && newError<.001f);
                assert(maxColumnError(pose.support.arm,rest.support.arm)<.001f);
            }
        }
        // Never bring back a completed stack or an unrelated idle pose.
        for(int scenario=0;scenario<5;++scenario) {
            Dispatch next;
            auto shown=main,other=empty;
            auto previous=ready;
            auto attempt=event;
            attempt.input.triggerTick=223;
            switch(scenario) {
            case 0: previous.aux=8; break;
            case 1: previous.started=222.; break;
            case 2: other=main; break;
            case 3: shown=empty; attempt.after=empty.held; attempt.resultAux=-1; break;
            case 4: attempt.input.kind=UseKind::Drop; break;
            }
            mailbox.clear();
            assert(mailbox.record(attempt,false));
            auto frame=next.update(&bank,0,Owner::Standalone,223,0,1,shown,other,true,
                                   potionRoute,std::nullopt,false,&previous);
            assert(frame.pose.active && close(frame.pose.hand.item,clips::Hand{}.item));
            assert(frame.pose.name==(scenario==4?"throw_item":"throw_potions_right"));
        }
    }
    std::puts("PASS both 5.875 s throws, 0.25 s recovery and all three retained bottle grips");
}
static void interruptedDrinks(clips::Bank const& bank,bool left,bool enabled,Stack const& bottle) {
    for(auto const& replacement:{sword,spear,glass,Stack{}})for(bool changeSlot:{false,true}) {
        ConsumeDisplay<Stack> drink;
        auto at=[&](int tick,Stack const& source,bool active,int slot) {
            auto const& main=left?sword:source;
            auto const& other=left?source:Stack{};
            return drink.update(&bank,selection(main.id,slot),&bank,Owner::Standalone,tick,.25f,1.f,
                main,other,source,active?Use::Drink:Use::None,active,true,left,true,
                enabled && active ? tick-100 : -1);
        };
        auto begin=at(101,bottle,true,3);
        assert(begin.pose.active && begin.pose.dual==enabled && begin.pose.left==left);
        assert(begin.pose.name==(enabled?potions::drink(bottle.name,left):"drink_start"));
        assert(begin.visual && begin.visual->aux==bottle.aux);
        for(int t=102;t<107;++t)assert(at(t,bottle,true,3).pose.active);
        auto swapped=at(107,replacement,false,changeSlot ? 4 : 3);
        // Scrolling selects a new main stack. A bottle or empty return in
        // the offhand still belongs to the original drink in that slot.
        if((changeSlot && !left) || replacement.id==sword.id || replacement.id==spear.id) {
            assert(!swapped.pose.active && swapped.pose.sync && !swapped.pose.dual);
            assert(!swapped.completed && !swapped.visual && !drink.playing());
            auto clear=at(108,replacement,false,changeSlot ? 4 : 3);
            assert(!clear.pose.active && !clear.visual && !clear.pose.sync);
        } else {
            assert(swapped.completed && swapped.pose.active && swapped.pose.phase==ConsumePlayback::Phase::End);
            assert(swapped.pose.name==(enabled?potions::drink(bottle.name,left):"drink_end"));
            assert(swapped.visual && swapped.visual->id==bottle.id && swapped.visual->aux==bottle.aux);
            auto interrupted=at(108,sword,false,3);
            assert(!interrupted.pose.active && interrupted.pose.sync && !interrupted.visual);
        }
    }
}
static void interruptedThrows(clips::Bank const& bank,bool left,bool enabled,Stack const& bottle) {
    for(auto const& weapon:{sword,spear})for(bool changeSlot:{false,true})for(bool last:{false,true}) {
        mailbox.clear();
        Dispatch use;
        auto at=[&](int tick,Stack const& held,Stack const& shown,int slot=3) {
            Dispatch::Hand hand{selection(held.id,slot),selection(shown.id,slot),held.isNull()?-1:held.aux};
            Dispatch::Hand empty{selection(-1,slot),selection(-1,slot),-1};
            return use.update(&bank,0,Owner::Standalone,tick,.25f,1.f,left?empty:hand,left?hand:empty,
                              true,enabled?potionRoute:nullptr);
        };
        Event event{selection(bottle.id),selection(weapon.id),bottle.name,{120,UseKind::Air,left},
                    0,bottle.aux,weapon.aux,Owner::Standalone,true,false};
        assert(!mailbox.record(event,false));
        event.after=event.before;
        event.resultAux=bottle.aux+1;
        assert(!mailbox.record(event,false));
        auto held=last?Stack{}:bottle;
        event.after=selection(held.id);
        event.resultAux=last?-1:held.aux;
        assert(mailbox.record(event,false));
        auto started=at(120,held,bottle);
        assert(started.pose.active && started.left==left && started.pose.dual==enabled);
        assert(started.pose.name==(enabled?potions::throwing(bottle.name,left):"throw_item"));
        auto next=at(121,held,held);
        assert(next.pose.active && next.pose.time>started.pose.time);
        auto changed=at(122,weapon,bottle,changeSlot?4:3);
        assert(!changed.pose.active && !changed.pose.dual && changed.pose.scale==glm::vec3(1));
        assert(!at(123,weapon,weapon,changeSlot?4:3).pose.active && !use.playback.playing());
        assert(!at(124,bottle,bottle).pose.active);
    }
    potions::Ready ready;
    auto raise=[&](int t,Stack const& drawn,Stack const& held,Stack const& support) {
        bool show=enabled && potions::readySource(drawn,held,support,left);
        return ready.update(show?&bank:nullptr,selection(drawn.id),drawn.aux,drawn.name,left,t,0,1.f,true);
    };
    auto stale=bottle; ++stale.aux;
    auto edited=bottle; ++edited.data;
    assert(raise(0,bottle,bottle,{}).active==enabled);
    assert(!raise(1,bottle,sword,{}).active && !raise(2,sword,sword,{}).active);
    assert(!raise(3,stale,bottle,{}).active && !raise(4,edited,bottle,{}).active);
    auto blocked=raise(5,bottle,bottle,spear);
    assert(blocked.active==(left && enabled) && !blocked.transfer);
    auto back=raise(6,bottle,bottle,{});
    assert(back.active==enabled && back.transfer==(enabled && !left));
}
static void coverage(clips::Bank const& bank,models::Library const& mesh,bool left) {
    Stack const water{"minecraft:potion",1,0};
    Stack const effect{"minecraft:potion",1,14};
    Stack const honey{"minecraft:honey_bottle",2};
    Stack const omen{"minecraft:ominous_bottle",3,2};
    Stack const splash{"minecraft:splash_potion",4,14};
    Stack const linger{"minecraft:lingering_potion",5,21};
    Stack const xp{"minecraft:experience_bottle",6};
    Stack const breath{"minecraft:dragon_breath",7};
    for(auto const& item:{water,effect,honey,omen,splash,linger,xp,glass,breath}) {
        auto const& batches=mesh.at(item.name);
        bool tint=false,plain=false;
        for(auto const& batch:batches) {
            if(batch.flags&models::Batch::PotionTint)tint=true;
            else plain=true;
        }
        assert(plain && tint==(item.id==water.id || item.id==splash.id || item.id==linger.id));
    }
    assert(models::potionRgb(water.aux)==0x385dc6 && models::potionRgb(effect.aux)==0x33ebff);
    for(auto const& item:{water,effect,honey,omen}) {
        std::map<std::string,bool> stages;
        for(int quarter=0;quarter<=160;++quarter) {
            models::VariantState state;
            state.aux=item.aux;
            state.elapsed=.25f*quarter;
            auto stage=models::variantKey(item.name,state,mesh);
            if(!stage.empty()) {
                assert(mesh.contains(stage));
                stages[stage]=true;
            }
        }
        assert(stages.size()==20);
        for(bool enabled:{false,true})interruptedDrinks(bank,left,enabled,item);
    }
    for(auto const& item:{splash,linger,xp})for(bool enabled:{false,true})
        interruptedThrows(bank,left,enabled,item);
    for(auto const& item:{glass,breath}) {
        assert(!potions::matched(mesh,item.name) && potions::drink(item.name,left).empty());
        assert(potions::throwing(item.name,left).empty() && potions::equip(item.name,left).empty());
        assert(UsePlayback::select(item.name,UseKind::Air,left)=="interact");
    }
}
}

int main(int argc,char** argv) {
    if (argc!=4) return 2;
    auto bank=clips::Bank::read(argv[1]);
    auto stock=clips::Bank::read(argv[2]);
    // 3.2d interpolates legacy post vectors across the short bottle transition.
    auto localGrip=[&](char const* name,float time,bool left) {
        auto hand=Traversal::at(bank.clips.at(name),time,left);
        auto const& frame=Traversal::gripFrame(left);
        return glm::inverse(frame)*glm::inverse(hand.arm)*hand.item*frame;
    };
    auto honey=localGrip("drink_honey_left",.4375f,true);
    assert(glm::length(glm::vec3(honey[3])-glm::vec3{1.2f,-.25f,-1.75f})<.0001f);
    auto const& ready=bank.clips.at("throwing_pose_experience_bottle_right");
    auto bottle=localGrip("throwing_pose_experience_bottle_right",.43015f,false);
    assert(glm::length(glm::vec3(bottle[3])-glm::vec3{.25f,1.4f,2.5f})<.0001f);
    assert(glm::length(potions::gripScale(ready,.43015f,false)-glm::vec3{.5f})<.0001f);
    // The position spline at .75 also changes the shared rotation key.
    auto toss=Traversal::at(bank.clips.at("throw_potions_right"),.72915f,false);
    auto arm=glm::inverse(armFrame(false))*toss.arm*armFrame(false);
    assert(glm::length(glm::vec3(arm[0])-glm::vec3{-.99224162f,.07702145f,.09759083f})<.0001f);
    foodAndBottle(bank);
    retainedThrows(bank);
    std::filesystem::path config(argv[3]);
    for (bool left : {false,true}) {
        auto mesh=models::read(config/(left?"held_third_left.bin":"held.bin"));
        coverage(bank,mesh,left);
        if(left) {
            auto profiles=offhand::read(config/"held_offhand.bin",mesh);
            for(auto id:{"minecraft:potion","minecraft:honey_bottle","minecraft:ominous_bottle",
                         "minecraft:splash_potion","minecraft:lingering_potion","minecraft:experience_bottle",
                         "minecraft:glass_bottle","minecraft:dragon_breath"})
                assert(profiles.contains(id));
        }
        for (auto id : {"minecraft:potion","minecraft:honey_bottle","minecraft:ominous_bottle",
                        "minecraft:splash_potion","minecraft:lingering_potion","minecraft:experience_bottle"})
            assert(potions::matched(mesh,id));
        assert(!potions::matched(mesh,"minecraft:glass_bottle"));
        for (auto id:{"minecraft:potion","minecraft:honey_bottle","minecraft:ominous_bottle"}) {
            auto stage=models::variantKey(id,{.elapsed=10.f},mesh);
            auto middle=mesh.extract(stage);
            assert(!middle.empty() && !potions::matched(mesh,id));
            mesh.insert(std::move(middle));
        }
        mesh.erase("minecraft:experience_bottle");
        assert(!potions::matched(mesh,"minecraft:experience_bottle"));
        mesh.erase("minecraft:potion#drink_19");
        assert(!potions::matched(mesh,"minecraft:splash_potion"));
        drinks(bank,left);
        throws(bank,left);
        raises(bank,left);
    }
    fallback(stock,true);
    fallback(bank,false);
    bank.clips.at("use_drink_right").potionSource=false;
    bank.clips.at("throw_potions_right").renderable=false;
    fallback(bank,true);
    std::puts("PASS drink and throw poses, grip scales, completion, both hands and fallback banks");
    std::puts("PASS eight potion pack IDs, water tint, 20 stages, 128 drink results and 96 throw switches, both 3D settings and hands");
}
