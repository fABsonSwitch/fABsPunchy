#include "AcceptedUse.h"
#include "UseDispatch.h"
#include <cassert>
#include <iostream>
#include <memory>
#include <functional>

using uchar = unsigned char;
struct Vec3 {};
struct Block {};
struct BlockPos {};
struct Actor {};
struct InteractionResult { bool mSuccess,mSwing; };
enum class HandSlot { Mainhand,Offhand,Other };
enum class ActorFlags { Usingitem,Eating,Charging };
namespace SharedTypes::Legacy {
enum class UseAnimation {None,Eat,Drink,Block,Bow,Camera,Spear,Crossbow,Spyglass,GoatHorn,Brush};
}
using Anim=SharedTypes::Legacy::UseAnimation;
struct Item {Anim mUseAnim{};};
struct ItemStack {
    std::string name;
    int id{},aux{};
    Item* mItem{};
    int mCount{1};
    Block const* mBlock{};
    bool isNull() const {return !id;}
    auto getTypeName() const {return name;}
    int getId() const {return id;}
    int getAuxValue()const{return aux;}
};
struct Player { struct FakeClient { bool input{true}; bool isInGameInputEnabled() const {return input;} } mClient;
    bool local{true},mRemoved{},spectator{};
    int mTickCount{42},slot{1},dimension{},subclient{},runtime{63},duration{},usingItem{};
    ItemStack main,off;
    bool isLocalPlayer() const {return local;}
    bool hasRuntimeID() const {return runtime;}
    bool isAlive() const {return true;}
    bool isSpectator() const {return spectator;}
    auto const& getCarriedItem() const{return main;}
    auto const& getOffhandSlot() const{return off;}
    int getClientSubId() const{return subclient;}
    bool getStatusFlag(ActorFlags) const{return usingItem;}
    int getItemUseDuration() const{return duration;}
};
using LocalPlayer=Player;
struct GameMode { Player& mPlayer; };
struct SurvivalMode:GameMode {};
namespace punchy::client {
bool enabled=true;
std::array<int,4> slots{};
Owner ownerMode{Owner::Standalone};
auto viewFor(unsigned,uint64_t,int){return View{ownerMode};}
struct Config {
    bool enableMod{true},blocked{};
    bool blockedHand(std::string_view,std::string_view) const{return blocked;}
} config;
namespace settings {Config* read(){return &config;}}
Selection selection(LocalPlayer const& p,ItemStack const& i){return {uint64_t(p.runtime),p.dimension,p.slot,i.id?i.id:-1};}
std::function<bool()> air;
std::function<InteractionResult()> blockCall;
std::function<bool()> entity;
std::function<bool()> dropped;
int hooks{};
#define LL_TYPE_INSTANCE_HOOK(NAME, PRIORITY, MODE, METHOD, RESULT, ...) \
struct NAME: MODE { \
    static int hook(){return ++hooks;} \
    static bool unhook(){--hooks;return true;} \
    bool origin(ItemStack const&,bool){return dropped();} \
    bool origin(ItemStack&,HandSlot){return air();} \
    InteractionResult origin(ItemStack&,BlockPos const&,uchar,Vec3 const&,HandSlot,Block const*,bool){return blockCall();} \
    bool origin(Actor&,Vec3 const&,HandSlot){return entity();} \
    RESULT perform(__VA_ARGS__); \
}; RESULT NAME::perform(__VA_ARGS__)
#include "UseHooks.inl"
}
using namespace punchy;
using namespace punchy::client;
using namespace punchy::client::uses;
int main(int argc,char** argv){
    assert(argc==2);
    auto bank=clips::Bank::read(argv[1]);
    Hooks registration;
    assert(registration.enable() && registration.enable() && hooks==7);
    LocalPlayer p;
    Item ordinary;
    p.main={"minecraft:egg",10,2,&ordinary};p.off={"minecraft:shears",20,0,&ordinary};
    auto initial=p.main;
    auto hand=HandSlot::Mainhand;
    ClientUseAir client{{{p}}};
    BaseUseBlock base{{p}};
    BaseUseEntity interact{{p}};
    auto poll=[&](bool left=false){return take(p.subclient,selection(p,left?p.off:p.main),p.mTickCount,left);};
    unsigned calls=0;
    auto next=[&]{++p.mTickCount;};
    air=[&]{++calls;p.main={};return true;};
    assert(client.perform(p.main,hand));
    auto thrown=poll();
    assert(thrown && thrown->before.item==10 && thrown->after.item==-1 && thrown->aux==2);
    assert(thrown->id=="minecraft:egg" && thrown->input.triggerTick==42 && !thrown->input.left);
    assert(!poll() && calls==1);
    p.main=initial;
    air=[&]{++calls;return true;};
    assert(client.perform(p.main,hand) && !poll()); // same tick after delivery
    next();
    blockCall=[] {return InteractionResult{false,true};};
    auto on=[&](bool first=true){return base.perform(p.main,{},0,{},hand,nullptr,first);};
    assert(on().mSwing && !poll());
    blockCall=[] {return InteractionResult{true,false};};
    assert(on(false).mSuccess && !poll());
    air=[&]{++calls;return on().mSuccess && false;};
    assert(!client.perform(p.main,hand) && !poll()); // accepted inner, rejected outer
    air=[&]{++calls;return on().mSuccess;};
    assert(client.perform(p.main,hand));
    assert(poll()->input.kind==UseKind::Air && !poll());
    next();
    assert(on().mSuccess);
    auto event=poll();
    assert(event && event->input.kind==UseKind::Block && event->accepted && !event->swing);
    Actor target;
    entity=[] {return true;};
    assert(interact.perform(target,{},HandSlot::Offhand));
    auto left=poll(true);
    assert(left && left->input.left && left->input.kind==UseKind::Entity && left->id==p.off.name);
    next();p.main={};
    assert(interact.perform(target,{},hand) && poll()->id.empty());
    next();p.main=initial;
    air=[&]{++calls;return true;};
    for(auto action:{Anim::Eat,Anim::Drink,Anim::Bow,Anim::Crossbow,Anim::GoatHorn,Anim::Brush}){
        ordinary.mUseAnim=action;next();assert(client.perform(p.main,hand)&&!poll());
    }
    ordinary.mUseAnim=Anim::None;
    for(auto owner:{Owner::Combat,Owner::Legacy,Owner::Moves}){
        ownerMode=owner;next();assert(client.perform(p.main,hand)&&!poll());
    }
    ownerMode=Owner::Build;
    p.local=false;next();assert(client.perform(p.main,hand)&&!poll());p.local=true;
    for(auto* denied:{&p.mRemoved,&p.spectator,&config.blocked}){
        *denied=true;next();assert(client.perform(p.main,hand)&&!poll());*denied=false;
    }
    config.enableMod=false;next();assert(client.perform(p.main,hand)&&!poll());config.enableMod=true;
    p.duration=7;next();assert(client.perform(p.main,hand)&&!poll());p.duration=0;
    air=[&]{p.usingItem=1;return true;};next();assert(client.perform(p.main,hand)&&!poll());p.usingItem=0;
    air=[&]{++p.slot;return true;};next();assert(client.perform(p.main,hand)&&!poll());
    air=[&]{++p.runtime;return true;};next();assert(client.perform(p.main,hand)&&!poll());
    air=[] {return true;};next();assert(client.perform(p.main,hand));p.mTickCount+=4;assert(!poll());
    next();assert(client.perform(p.main,hand));++p.dimension;assert(!poll());
    next();assert(client.perform(p.main,hand));++p.slot;assert(!poll());
    next();assert(client.perform(p.main,hand));p.main=p.off;assert(!poll());
    p.main=initial;next();assert(client.perform(p.main,hand));--p.mTickCount;assert(!poll());
    DropSelected d;
    d.main=initial;d.mTickCount=200;
    auto dropPoll=[&]{return take(d.subclient,selection(d,d.main),d.mTickCount);};
    int dropCalls=0;
    dropped=[&]{++dropCalls;return false;};
    assert(!d.perform(d.main,false)&&!dropPoll());
    dropped=[&]{++dropCalls;return true;};
    assert(d.perform(d.main,true)&&!dropPoll());
    assert(d.perform(p.off,false)&&!dropPoll());
    d.mClient.input=false;assert(d.perform(d.main,false)&&!dropPoll());d.mClient.input=true;
    dropped=[&]{++dropCalls;d.main={};return true;};
    assert(d.perform(d.main,false));
    auto dropEvent=dropPoll();
    assert(dropEvent&&dropEvent->input.kind==UseKind::Drop&&dropEvent->id==initial.name);
    assert(dropEvent->before.item==10&&dropEvent->after.item==-1&&dropEvent->aux==2&&!dropPoll());
    d.main=initial;assert(d.perform(d.main,false)&&!dropPoll()&&dropCalls==6);
    ++d.mTickCount;d.main=initial;dropped=[&]{++dropCalls;return true;};
    assert(d.perform(d.main,false)&&dropPoll()&&dropCalls==7);
    std::cout<<"PASS drop preselection, single item, whole stack, random, refusal, foreign, UI, dedup"<<std::endl;
    Dispatch dispatch;
    auto frame=[&](Player& player,bool allowed=true,ItemStack const* rendered=nullptr,
                   std::optional<bool> activeHornLeft=std::nullopt) {
        auto state=[&](ItemStack const& stack,ItemStack const& drawn){
            return Dispatch::Hand{selection(player,stack),selection(player,drawn),stack.isNull()?-1:stack.getAuxValue()};
        };
        return dispatch.update(&bank,player.subclient,ownerMode,player.mTickCount,.25f,1.f,
            state(player.main,rendered?*rendered:player.main),state(player.off,player.off),allowed,nullptr,activeHornLeft);
    };
    dropped=[&]{d.main={};return true;};++d.mTickCount;
    assert(d.perform(d.main,false));
    assert(frame(d,true,&initial).pose.name=="throw_item");
    ++d.mTickCount;assert(frame(d).pose.name=="throw_item");
    ++d.slot;assert(!frame(d).pose.active);
    p.mTickCount=300;p.main=initial;air=[&]{p.main={};return true;};
    assert(client.perform(p.main,hand));
    auto throwPose=frame(p,true,&initial);
    assert(throwPose.pose.name=="throw_item" && !throwPose.left);
    next();assert(frame(p).pose.time>throwPose.pose.time);
    next();assert(!frame(p,false).pose.active && !frame(p).pose.active);
    p.main={"minecraft:flint_and_steel",31,2,&ordinary};p.off={};
    blockCall=[&]{++p.main.aux;return InteractionResult{true,true};};
    next();assert(on().mSuccess);
    auto fire=frame(p);assert(fire.pose.name=="set_fire_right" && fire.pose.dual && fire.pose.supportItem=="minecraft:flint");
    next();assert(frame(p).pose.name=="set_fire_right");
    next();p.off={"minecraft:shears",32,15,&ordinary};
    assert(interact.perform(target,{},HandSlot::Offhand));
    auto scissors=frame(p);assert(scissors.left && scissors.pose.name=="shears_left" && !scissors.pose.meshStarted);
    next();next();next();assert(frame(p).pose.meshStarted);
    ++p.off.aux;assert(!frame(p).pose.active);
    next();assert(interact.perform(target,{},hand));
    ownerMode=Owner::Combat;assert(!frame(p).pose.active);ownerMode=Owner::Build;
    assert(!frame(p).pose.active);
    next();p.main={};assert(interact.perform(target,{},hand));assert(frame(p).pose.name=="interact");
    next();++p.runtime;assert(!frame(p).pose.active);
    p.main=initial;air=[] {return false;};
    next();assert(!client.perform(p.main,hand) && !frame(p).pose.active);
    air=[] {return true;};
    next();assert(client.perform(p.main,hand));mailbox.discard(p.subclient);assert(!frame(p).pose.active);
    std::cout<<"PASS hooks into playback, air, entity, block, drop, changed result, fire support, shears timing, owner and selection"<<std::endl;
    Block targetBlock;
    ItemStack stone{"minecraft:stone",15,0,&ordinary,1,&targetBlock};
    ItemStack meal{"minecraft:bone_meal",16,0,&ordinary};
    p.off={};p.main=stone;dispatch.cancel();
    auto hit=[&](bool first=true,uchar face=1){return base.perform(p.main,{},face,{},hand,&targetBlock,first);};
    blockCall=[] {return InteractionResult{true,true};};
    next();assert(hit().mSuccess && frame(p).pose.name=="interact");
    next();assert(hit(false).mSuccess && frame(p).pose.name=="interact");
    assert(dispatch.source.input.triggerTick==p.mTickCount && dispatch.source.lastStack);
    p.main={};next();assert(frame(p).pose.name=="interact");
    next();p.main=initial;assert(!frame(p).pose.active);
    p.main=stone;next();blockCall=[] {return InteractionResult{false,true};};
    assert(!hit(false).mSuccess && !poll());
    p.main=meal;next();assert(!on().mSuccess && !poll());
    next();assert(!hit(false).mSuccess && !poll());
    next();assert(!hit(true,6).mSuccess && !poll());
    next();assert(!hit().mSuccess);
    assert(frame(p).pose.name=="interact" && dispatch.source.input.fallback && !dispatch.source.accepted);
    next();assert(!hit().mSuccess);
    blockCall=[] {return InteractionResult{true,false};};
    assert(hit().mSuccess);auto confirmed=poll();
    assert(confirmed && confirmed->accepted && !confirmed->input.fallback && !poll());
    next();blockCall=[&] {p.main=initial;return InteractionResult{false,true};};
    assert(!hit().mSuccess && !poll());
    std::cout<<"PASS repeated successful placements and bounded bone meal exception\n";
    dispatch.cancel();p.main=initial;
    for(bool off:{false,true})for(int delay=1;delay<=4;++delay)for(bool renderBefore:{false,true}){
        dispatch.cancel();next();p.main={};p.off={};
        auto& stack=off?p.off:p.main;
        stack=initial;
        assert(client.perform(stack,off?HandSlot::Offhand:HandSlot::Mainhand));
        if(renderBefore)assert(frame(p).pose.name=="throw_item");
        stack={};p.mTickCount+=delay;
        auto current=frame(p);
        if (current.pose.active!=(delay<=3))
            std::cerr<<"off="<<off<<" delay="<<delay<<" priorFrame="<<renderBefore<<"\n";
        assert(current.pose.active==(delay<=3));
        if(current.pose.active)assert(current.left==off && current.pose.name=="throw_item");
    }
    p.main=initial;p.main.mCount=2;dispatch.cancel();next();assert(client.perform(p.main,hand));
    p.main={};next();assert(!frame(p).pose.active);
    p.main=initial;next();assert(client.perform(p.main,hand));
    p.main=stone;next();assert(!frame(p).pose.active);
    std::cout<<"PASS 16 delayed last throws, same-slot weapon swaps, multi-item stacks\n";
    p.main=initial;p.off={"minecraft:flint_and_steel",19,0,&ordinary};
    next();assert(client.perform(p.main,hand));
    assert(interact.perform(target,{},HandSlot::Offhand));
    auto newest=frame(p);
    assert(newest.left && newest.pose.name=="set_fire_left" && newest.pose.supportItem=="minecraft:flint");
    next();assert(interact.perform(target,{},HandSlot::Offhand));
    assert(client.perform(p.main,hand));assert(frame(p).pose.name=="throw_item");
    next();p.off=meal;blockCall=[] {return InteractionResult{false,true};};
    assert(client.perform(p.main,hand));
    assert(!base.perform(p.off,{},1,{},HandSlot::Offhand,&targetBlock,true).mSuccess);
    assert(frame(p).pose.name=="throw_item");
    std::cout<<"PASS same-tick hand order, confirmed use priority, left ignition support\n";
    Item instrument{Anim::GoatHorn};
    for(bool off:{false,true}){
        dispatch.cancel();next();p.main={};p.off={};
        auto& stack=off?p.off:p.main;
        auto side=off?HandSlot::Offhand:HandSlot::Mainhand;
        stack={"minecraft:goat_horn",26,7,&instrument};
        air=[] {return false;};
        assert(!client.perform(stack,side) && !poll(off));
        next();air=[&]{p.duration=12;return true;};
        assert(client.perform(stack,side));
        auto horn=frame(p,true,nullptr,off);
        assert(horn.pose.name=="use_horn" && horn.left==off);
        next();assert(client.perform(stack,side) && !poll(off));
        assert(frame(p,true,nullptr,off).pose.time>horn.pose.time);
        next();assert(!frame(p,true,nullptr,!off).pose.active);
        p.duration=0;next();assert(client.perform(stack,side));
        stack=initial;next();assert(!frame(p).pose.active);
        p.duration=0;
    }
    std::cout<<"PASS accepted horn on either hand, held repeat, denied result, hand and item change\n";
    p.main=initial;p.off={};air=[] {return true;};
    next();assert(client.perform(p.main,hand));assert(registration.disable()&&hooks==0&&!poll());
    std::cout<<"PASS nested result, single delivery, pre/post consumption, offhand, block success, empty interact, owner, continuous use, stale, teardown\n";
}
