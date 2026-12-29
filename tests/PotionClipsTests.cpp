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
            assert(close(p.hand.item,Traversal::at(clip,t,left).item));
            assert(close(p.support.arm,Traversal::at(clip,t,!left).arm));
            if (tick==1) assert(p.scale.y>1.2f);
            auto repeat=playback.update(&bank,player,id,100+tick,.5f,1,input);
            assert(close(p.hand.arm,repeat.hand.arm) && repeat.scale==p.scale);
        }
        auto end=playback.update(&bank,player,"minecraft:glass_bottle",100+duration,0,1,
                                 {Use::None,false,true,left});
        assert(end.name=="drink_end" && end.active && end.dual && end.forceOriginal);
        assert(close(end.hand.arm,Traversal::at(clip,duration*.05f,left).arm));
        auto finished=playback.update(&bank,player,"minecraft:glass_bottle",103+duration,0,1,{});
        assert(!finished.dual && finished.scale==glm::vec3(1));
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
        auto swapped=at(102,replacement,false,changeSlot ? 4 : 3);
        // Scrolling selects a new main stack. A bottle or empty return in
        // the offhand still belongs to the original drink in that slot.
        if((changeSlot && !left) || replacement.id==sword.id || replacement.id==spear.id) {
            assert(!swapped.pose.active && swapped.pose.sync && !swapped.pose.dual);
            assert(!swapped.completed && !swapped.visual && !drink.playing());
            auto clear=at(103,replacement,false,changeSlot ? 4 : 3);
            assert(!clear.pose.active && !clear.visual && !clear.pose.sync);
        } else {
            assert(swapped.completed && swapped.pose.active && swapped.pose.name=="drink_end");
            assert(swapped.visual && swapped.visual->id==bottle.id && swapped.visual->aux==bottle.aux);
            auto interrupted=at(103,sword,false,3);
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
