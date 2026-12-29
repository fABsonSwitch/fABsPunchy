#include "ConsumeDisplay.h"
#include <cassert>
#include <cmath>
#include <iostream>

namespace SharedTypes::Legacy { enum class UseAnimation {None,Eat,Drink}; }
using Anim=SharedTypes::Legacy::UseAnimation;
struct Item { Anim mUseAnim{}; bool food{}; bool isFood()const{return food;} };
enum class ContainerID { Inventory, Offhand };
struct ItemStack {
    std::string identifier;
    Item const* mItem{};
    int id{},aux{},data{},mCount{};
    bool isNull()const{return !mItem || !mCount;}
    auto getTypeName()const{return identifier;}
    int getId()const{return id;}
    bool sameItemAndAuxAndBlockData(ItemStack const& b)const{return id==b.id && aux==b.aux;}
    bool hasSameUserData(ItemStack const& b)const{return data==b.data;}
};
struct LocalPlayer {
    struct Slot { ContainerID mContainerId{}; int mSlot{3}; } slot;
    struct Used { ItemStack* mItem; Slot* mSlot; } used;
    Used* mItemInUse{&used};
    ItemStack main,off;
    bool blocking{};
    bool isBlocking() const{return blocking;}
    void const* mLevel{this};
    auto const& getCarriedItem()const{return main;}
    auto const& getOffhandSlot()const{return off;}
};
struct IClientInstance {
    bool enabled=true,connected=true,mInteractActive=true;
    auto getInput(){return connected?this:nullptr;}
    bool isInGameInputEnabled()const{return enabled;}
};
namespace punchy::client {
namespace settings { struct Config {
    bool showArms=true,excluded{};
    float rate=1;
    bool blocked(std::string_view)const{return excluded;}
}; }
namespace motion_detail { auto tuning(settings::Config const& c,bool){return c;} }
#include "ConsumeClient.inl"
}
using namespace punchy;
using namespace punchy::client;
int main(int argc,char** argv) {
    assert(argc==2);
    auto bank=clips::Bank::read(argv[1]);
    Selection key{5,0,3,10};
    ConsumeState s;
    LocalPlayer p;
    IClientInstance client;
    punchy::client::settings::Config cfg;
    Owner owner=Owner::Standalone;
    Item food{Anim::Eat},liquid{Anim::Drink},ordinary{},foodComponent{Anim::None,true};
    ItemStack apple{"minecraft:apple",&food,10,0,0,5};
    ItemStack potion{"minecraft:potion",&liquid,11,14,0,1};
    ItemStack bottle{"minecraft:glass_bottle",&ordinary,12,0,0,1};
    ItemStack throwable{"minecraft:splash_potion",&liquid,13,0,0,1};
    p.main=apple;
    p.used={&p.main,&p.slot};
    auto poll=[&](int tick,int remaining=1,float partial=0.f) {
        return sampleConsumption(s,p,client,&bank,cfg,owner,key,tick,partial,remaining);
    };
    auto near=[](float a,float b){return std::abs(a-b)<.0001f;};
    assert(!poll(0,0).pose.active);
    client.mInteractActive=false;
    assert(!poll(1,2).pose.active);
    client.mInteractActive=true;
    auto first=poll(2);
    assert(first.visual && first.visual.get()!=&p.main && first.pose.name=="eat_start");
    --p.main.mCount;
    for (int t=3;t<=6;++t) {
        auto f=poll(t);
        assert(f.visual==first.visual && near(f.pose.time,(t-2)*.055f));
    }
    assert(near(poll(7).pose.time,.025f) && first.visual->mCount==5);
    p.main.data=17;assert(near(poll(8).pose.time,0.f));
    p.main.aux=2;assert(near(poll(9).pose.time,0.f));
    for (int t=10;t<=41;++t) poll(t);
    p.main={};
    for(int t=42;t<=54;++t) {
        auto f=poll(t,0);assert(f.pose.name=="eat_end" && f.completed && f.visual->id==10 && f.visual->data==17);
    }
    auto empty=poll(55,0);
    assert(empty.pose.sync && empty.visual && empty.visual->isNull());
    for(int t=56;t<=61;++t) assert(!poll(t,0).pose.sync);
    assert(poll(62,0).pose.suppressUse);
    client.mInteractActive=false;assert(!poll(63,0).pose.suppressUse);
    std::cout<<"PASS apple, count, data, aux, snapshot, last bite, one result sync, use suppression\n";
    client.mInteractActive=true;
    p.main=potion;
    for(int t=65;t<=96;++t) assert(poll(t).pose.name==(t<72?"drink_start":"drink_loop"));
    p.main=bottle;
    for(int t=97;t<=119;++t) {
        auto f=poll(t,0);assert(f.pose.name=="drink_end" && f.visual->id==11 && f.visual->aux==14);
    }
    auto returned=poll(120,0);assert(returned.pose.sync && returned.visual->id==12);
    p.main=potion;assert(poll(121).pose.name=="drink_start");
    client.mInteractActive=false;
    assert(poll(122,0).pose.name=="drink_end");
    p.main=apple;assert(!poll(123,0).pose.active);
    client.mInteractActive=true;
    assert(poll(124).pose.active);
    p.main=potion;p.off=apple;assert(!poll(125,0).pose.active);
    std::cout<<"PASS potion, bottle replacement, interruption, restart and functional swap\n";
    p.off={};
    assert(poll(126).pose.active);
    ++key.slot;assert(!poll(127).pose.active);
    p.main=throwable;assert(!poll(128).pose.active);
    p.main=apple;assert(poll(129).pose.active);
    p.off=apple;p.used.mItem=&p.off;p.slot.mContainerId=ContainerID::Offhand;
    assert(!poll(130).pose.active);
    auto off=poll(131);assert(off.pose.active && off.pose.left && off.visual->id==10);
    cfg.excluded=true;assert(!poll(132).pose.active);cfg.excluded=false;
    for(auto o:{Owner::Standalone,Owner::Build,Owner::Idle}) {
        owner=o;assert(poll(133).pose.active);
        for(auto other:{Owner::Combat,Owner::Legacy,Owner::Moves}) {
            owner=other;assert(!poll(134).pose.active);
        }
    }
    owner=Owner::Standalone;p.used.mItem=&p.main;p.slot.mContainerId=ContainerID::Inventory;
    assert(poll(135).pose.active);client.enabled=false;assert(!poll(136).pose.active);client.enabled=true;
    assert(poll(137).pose.active);client.connected=false;assert(!poll(138).pose.active);client.connected=true;
    assert(poll(139).pose.active);cfg.showArms=false;assert(!poll(140).pose.active);cfg.showArms=true;
    auto other=potion;p.used.mItem=&other;assert(!poll(141).pose.active);
    p.main.mItem=&foodComponent;p.used.mItem=&p.main;
    assert(poll(142).pose.name=="eat_start");
    ++key.actor;assert(!poll(143,0).pose.active);
    assert(poll(144).pose.active);++key.dimension;assert(!poll(145,0).pose.active);
    assert(poll(146).pose.active);assert(!poll(158,0).pose.active);
    cfg.rate=.5f;assert(near(poll(159).pose.time,0) && near(poll(160,1,.5f).pose.time,.04125f));
    std::cout<<"PASS slot, hand, throwable, exclusions, ownership, focus, metadata, world, speed\n";
    cfg.rate=1;key={5,0,3,10};p.off={};s.clear();
    ItemStack honey{"minecraft:honey_bottle",&foodComponent,14,0,0,4};
    ItemStack milk{"minecraft:milk_bucket",&liquid,15,0,0,1};
    ItemStack bucket{"minecraft:bucket",&ordinary,16,0,0,1};
    ItemStack bowl{"minecraft:bowl",&ordinary,17,0,0,1};
    ItemStack sword{"minecraft:diamond_sword",&ordinary,18,0,0,1};
    ItemStack shield{"minecraft:shield",&ordinary,19,0,0,1};
    assert(consumeKind(honey)==Use::Drink && consumeKind(milk)==Use::Drink && consumeKind(apple)==Use::Eat);
    assert(consumeKind(sword)==Use::None && consumeKind({})==Use::None);
    p.main=apple;p.used.mItem=&apple;
    assert(!displacedConsume(p,3) && displacedConsume(p,4));
    ++p.main.data;assert(displacedConsume(p,3));
    p.main=potion;p.used.mItem=&potion;++p.main.aux;
    assert(displacedConsume(p,3));p.main=potion;
    p.off=shield;assert(poll(200).pose.name=="drink_start");
    p.blocking=true;assert(!poll(201).pose.active);p.blocking=false;
    p.off=sword;p.off.identifier="minecraft:bow";assert(!poll(202).pose.active);
    std::cout<<"PASS passive shield, active block, reserved hand, stale timer, component and slot guards\n";
    int changes{},draws{};
    for(bool left:{false,true}) {
        p.main={};p.off={};
        auto& stack=left?p.off:p.main;
        p.used.mItem=&stack;p.slot.mContainerId=left?ContainerID::Offhand:ContainerID::Inventory;
        stack=honey;assert(!displacedConsume(p,3));
        s.clear();
        assert(poll(300).pose.name=="drink_start");
        for(int t=301;t<340;++t)assert(poll(t).pose.active);
        --stack.mCount;
        for(int t=340;t<363;++t){
            auto held=poll(t,0);
            assert(held.completed && held.visual->mCount==4 && held.pose.left==left && held.pose.name=="drink_end");
        }
        auto next=poll(363,0);
        assert(next.pose.sync && !next.completed && next.visual->mCount==3);
        assert(!poll(364,0).pose.sync);
        auto result=[&](ItemStack const& source,ItemStack const& after,bool expected) {
            s.clear();stack=source;
            auto firstFrame=poll(400);
            assert(firstFrame.pose.active && firstFrame.pose.left==left);
            stack=after;
            auto end=poll(401,0);
            ++changes;
            assert(end.pose.active==expected && end.completed==expected && end.pose.sync!=expected);
            if(!expected){assert(!end.visual && !s.playing());return;}
            assert(end.visual && end.visual->id==source.id);
            for (int mask=0;mask<16;++mask){
                assert(end.needsDraw(mask&1,mask&2,mask&4,mask&8)==(mask==6));
                ++draws;
            }
            stack=sword;
            auto interrupted=poll(402,0);
            assert(!interrupted.pose.active && interrupted.pose.sync && !interrupted.visual);
        };
        for(auto const& source:{apple,honey,milk,potion}) {
            result(source,sword,false);
            result(source,{},true);
            result(source,bowl,false);
            result(source,bucket,source.id==milk.id);
            result(source,bottle,source.id==potion.id || source.id==honey.id);
        }
        for(auto name:{"mushroom_stew","rabbit_stew","beetroot_soup","suspicious_stew"}) {
            ItemStack soup{std::string{"minecraft:"}+name,&food,20,2,7,1};
            result(soup,bowl,true);
            result(soup,bottle,false);
            result(soup,sword,false);
        }
    }
    std::cout<<"PASS stacked honey final model and result count on both hands, "<<changes
             <<" container and weapon changes, "<<draws<<" final draw decisions\n";
    assert(consumeKind(throwable)==Use::None);
    throwable.identifier="minecraft:lingering_potion";assert(consumeKind(throwable)==Use::None);
    ItemStack horn{"minecraft:goat_horn",&ordinary,21,1,3,1};
    p.used.mItem=&horn;p.slot.mContainerId=ContainerID::Inventory;p.main=horn;
    assert(!displacedConsume(p,3) && displacedConsume(p,4));
    ++p.main.data;assert(displacedConsume(p,3));
    p.off=horn;p.slot.mContainerId=ContainerID::Offhand;assert(!displacedConsume(p,4));
    ++p.off.aux;assert(displacedConsume(p,4));
    int completions{};
    for(bool unchanged:{false,true}) for(auto source:{apple,potion,honey,milk}){
        s.clear();p.main=sword;p.off=source;p.used.mItem=&p.off;
        key.slot=3;client.mInteractActive=true;
        auto eat=source.id==apple.id;
        int end=eat?13:23;
        for(int t=0;t<32;++t){
            key.slot=(t+3)%9;
            auto frame=poll(t);
            assert(frame.pose.active && frame.pose.left && !frame.pose.sync);
            if(t>8)assert(frame.pose.phase==ConsumePlayback::Phase::Loop);
        }
        if(!unchanged) p.off=eat?ItemStack{}:source.id==milk.id?bucket:bottle;
        for(int t=0;t<=end;++t){
            key.slot=(t+4)%9;
            auto lowering=poll(t+32,0);
            assert(lowering.pose.active && lowering.pose.left && lowering.pose.name==(eat?"eat_end":"drink_end"));
            assert(lowering.pose.sync==(t==end) && lowering.completed==(!unchanged && t<end));
            if(t<end)assert(lowering.visual->id==source.id);
            else assert(lowering.visual->id==p.off.id);
        }
        client.mInteractActive=false;
        for(int t=1;t<8;++t)assert(!poll(t+32+end,0).pose.sync);
        assert(!s.playing());
        ++completions;
    }
    std::cout<<"PASS "<<completions<<" offhand consume completions through hotbar scrolling, active horn identity and throwable guards\n";
}
