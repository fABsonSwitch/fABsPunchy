#include "AcceptedUse.h"
#include "UseDispatch.h"
#include <cassert>
#include <iostream>
#include <memory>
#include <functional>

using uchar = unsigned char;
struct Vec3 {};
struct Block {};
struct BlockPos { int x{}, y{}, z{}; };
enum class ItemUseMethod {Unknown,Throw,Shoot,FillBottle,FillBucket,PourBucket,Interact,UseTool,EquipArmor,Attack};
enum class ActorType {Snowball,ThrownEgg,Enderpearl,EyeOfEnder,ExperiencePotion,ThrownPotion,
                      LingeringPotion,WindChargeProjectile,Arrow};
struct Actor {
    int owner{};
    ActorType kind{};
    bool mRemoved{};
    int getOwnerId() const {return owner;}
    ActorType getEntityTypeId() const {return kind;}
};
struct Level {
    Actor* actor{};
    Actor* getRuntimeEntity(int id,bool) const {return id==17?actor:nullptr;}
};
struct NetworkIdentifier {};
struct AddActorPacket {int const* mRuntimeId;};
struct InteractionResult { bool mSuccess,mSwing; };
enum class HandSlot { Mainhand,Offhand,Other };
enum class ActorFlags { Usingitem,Eating,Charging };
namespace SharedTypes::Legacy {
enum class UseAnimation {None,Eat,Drink,Block,Bow,Camera,Spear,Crossbow,Spyglass,GoatHorn,Brush};
}
using Anim=SharedTypes::Legacy::UseAnimation;
struct Item {Anim mUseAnim{}; int getCooldownCategory()const{return 7;}};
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
    int variant{};
    bool sameItemAndAuxAndBlockData(ItemStack const& o)const{return id==o.id && aux==o.aux && mBlock==o.mBlock;}
    bool hasSameUserData(ItemStack const& o)const{return variant==o.variant;}
};
using ItemStackBase=ItemStack;
struct Player { struct FakeClient { bool input{true}; bool isInGameInputEnabled() const {return input;} } mClient;
    Level* mLevel{};
    Level& getLevel(){return *mLevel;}
    bool creative{};
    bool cooling{};
    bool isItemOnCooldown(int category)const{return cooling && category==7;}
    bool isCreative() const {return creative;}
    bool hasUniqueID() const {return runtime!=0;}
    int getOrCreateUniqueID() const {return runtime+200;}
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
struct LegacyClientNetworkHandler {
    struct Client {Player* player{};Player* getLocalPlayer() const {return player;}} mClient;
};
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
std::function<void()> received;
int notifications{};
int hooks{};
#define LL_TYPE_INSTANCE_HOOK(NAME, PRIORITY, MODE, METHOD, RESULT, ...) \
struct NAME: MODE { \
    static int hook(){return ++hooks;} \
    static bool unhook(){--hooks;return true;} \
    bool origin(ItemStack const&,bool){return dropped();} \
    bool origin(ItemStack&,HandSlot){return air();} \
    InteractionResult origin(ItemStack&,BlockPos const&,uchar,Vec3 const&,HandSlot,Block const*,bool){return blockCall();} \
    bool origin(Actor&,Vec3 const&,HandSlot){return entity();} \
    void origin(ItemStackBase&,ItemUseMethod,bool){++notifications;} \
    void origin(NetworkIdentifier const&,AddActorPacket const&){received();} \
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
    assert(registration.enable() && registration.enable() && hooks==9);
    AirEffect p;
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
    auto on=[&](bool first=true){return base.perform(p.main,{612,145,-3512},1,{},hand,nullptr,first);};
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
    assert(event->hitX==612 && event->hitY==145 && event->hitZ==-3512 && event->face==1);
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
    auto foreign=initial; foreign.variant=1;
    ++d.mTickCount;
    assert(d.perform(foreign,false) && !dropPoll());
    d.main.mCount=16;
    assert(d.perform(initial,false) && dropPoll());
    std::cout<<"PASS drop ignores a different stack variant and accepts one item from a larger stack\n";
    std::cout<<"PASS drop preselection, single item, whole stack, random, refusal, foreign, UI, dedup"<<std::endl;
    Dispatch dispatch;
    auto frame=[&](Player& player,bool allowed=true,ItemStack const* rendered=nullptr,
                   std::optional<bool> activeHornLeft=std::nullopt,bool useHeld=false) {
        auto state=[&](ItemStack const& stack,ItemStack const& drawn){
            return Dispatch::Hand{selection(player,stack),selection(player,drawn),stack.isNull()?-1:stack.getAuxValue()};
        };
        return dispatch.update(&bank,player.subclient,ownerMode,player.mTickCount,.25f,1.f,
            state(player.main,rendered?*rendered:player.main),state(player.off,player.off),allowed,nullptr,activeHornLeft,useHeld);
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
    ++p.slot;
    auto scissors=frame(p);assert(scissors.left && scissors.pose.name=="shears_left" && !scissors.pose.meshStarted);
    ++p.slot;
    next();next();next();assert(frame(p).pose.meshStarted);
    std::cout<<"PASS hotbar scroll before and during offhand use retains its action\n";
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
        next();air=[&]{p.duration=1;return false;};
        assert(!client.perform(stack,side));
        p.duration=0;
        auto tap=frame(p,true,nullptr,std::nullopt,false);
        assert(tap.pose.name=="use_horn" && tap.left==off);
        dispatch.cancel();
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
    int notes{};
    for(bool creative:{false,true}) for(bool off:{false,true}) for(bool nativeResult:{false,true}) {
        dispatch={};next();p.main={};p.off={};
        p.creative=creative;p.cooling=true;p.duration=0;
        auto& horn=off?p.off:p.main;
        auto side=off?HandSlot::Offhand:HandSlot::Mainhand;
        horn={"minecraft:goat_horn",26,7,&instrument};
        air=[] {return true;};
        assert(client.perform(horn,side) && !poll(off));
        assert(!frame(p,true,nullptr,std::nullopt,true).pose.active);
        next();p.cooling=false;
        air=[&]{p.duration=12;p.cooling=true;return nativeResult;};
        assert(client.perform(horn,side)==nativeResult);
        auto start=frame(p,true,nullptr,off,true);
        assert(start.pose.active && start.pose.name=="use_horn" && start.left==off);
        auto began=p.mTickCount;
        for(int elapsed=1;elapsed<=65;++elapsed) {
            next();p.duration=std::max(0,12-elapsed);
            if (elapsed==6 && off) ++p.slot;
            if (elapsed>=13) {
                // Repeated successful callbacks without a release must not
                // prolong a note or start another one after its authored end.
                p.cooling=elapsed<32;
                air=[] {return true;};assert(client.perform(horn,side));
            }
            auto playing=frame(p,true,nullptr,p.duration>0?std::optional<bool>{off}:std::nullopt,true);
            float seconds=(elapsed+.25f)/20.f;
            assert(playing.pose.active==(seconds<4.f/1.5f+.25f));
            if (playing.pose.active) {
                assert(playing.left==off && playing.pose.name=="use_horn" && dispatch.source.input.triggerTick==began);
                assert(std::abs(playing.pose.time-std::min(4.f,seconds*1.5f))<.00001f);
            }
            ++notes;
        }
        next();assert(!frame(p).pose.active);
        next();assert(client.perform(horn,side));
        assert(frame(p,true,nullptr,std::nullopt,true).pose.name=="use_horn");
        next();assert(frame(p).pose.name=="use_horn");
        ++horn.aux;next();assert(!frame(p).pose.active);
        dispatch={};next();assert(!frame(p,true,nullptr,off,false).pose.active);
        assert(!frame(p,false,nullptr,off,true).pose.active);
        if (!off) assert(!frame(p,true,&initial,off,true).pose.active);
    }
    std::cout<<"PASS "<<notes<<" horn timing samples, Creative and survival, cooldown, active-use fallback, release and restart\n";
    dispatch={};p.cooling=false;
    p.creative=true;
    Level level;
    p.mLevel=&level;
    ShotAdded net;
    net.mClient.player=&p;
    Actor shot{p.getOrCreateUniqueID(),ActorType::Snowball};
    int rid=17,packets=0;
    auto delivery=[&](Actor* actor) {
        int before=packets;
        received=[&]{++packets;level.actor=actor;};
        net.perform({},{&rid});
        assert(packets==before+1);
    };
    std::pair<ActorType,std::string_view> kinds[]={
        {ActorType::Snowball,"minecraft:snowball"},{ActorType::ThrownEgg,"minecraft:egg"},
        {ActorType::Enderpearl,"minecraft:ender_pearl"},{ActorType::EyeOfEnder,"minecraft:ender_eye"},
        {ActorType::ExperiencePotion,"minecraft:experience_bottle"},{ActorType::ThrownPotion,"minecraft:splash_potion"},
        {ActorType::LingeringPotion,"minecraft:lingering_potion"},{ActorType::WindChargeProjectile,"minecraft:wind_charge"}};
    for (auto const& [type,name]:kinds) for(bool off:{false,true}){
        auto side=off?HandSlot::Offhand:HandSlot::Mainhand;
        p.main={};p.off={};p.duration=0;
        auto& stack=off?p.off:p.main;
        stack={std::string(name),31,7,&ordinary,12};
        shot={p.getOrCreateUniqueID(),type};level.actor=nullptr;
        for (int delay=0;delay<=4;++delay){
            next();dispatch.cancel();level.actor=nullptr;
            air=[] {return false;};
            assert(!client.perform(stack,side) && mailbox.awaitingShot() && !poll(off));
            p.mTickCount+=delay;
            delivery(&shot);
            auto pose=frame(p);
            assert(pose.pose.active==(delay<=3));
            if(delay<=3)assert(pose.left==off && pose.pose.name=="throw_item" && dispatch.source.accepted);
            assert(!mailbox.awaitingShot() && !poll(off));
            delivery(&shot);assert(!poll(off));
        }
        for(bool accepted:{false,true}){
            next();int before=notifications;
            air=[&]{p.perform(stack,ItemUseMethod::Throw,false);return accepted;};
            assert(client.perform(stack,side)==accepted && notifications==before+1);
            auto result=poll(off);
            assert(result && result->accepted && !poll(off) && !mailbox.awaitingShot());
            delivery(&shot);assert(!poll(off));
        }
    }
    std::cout<<"PASS all eight launch types, both hands, 80 confirmation delays and 32 synchronous results\n";
    for(auto const& [type,name]:kinds) for(bool leftHand:{false,true}) for(int mode=0;mode<6;++mode) {
        auto side=leftHand?HandSlot::Offhand:HandSlot::Mainhand;
        next();dispatch.cancel();p.main={};p.off={};
        auto& stack=leftHand?p.off:p.main;
        stack={std::string(name),31,7,&ordinary,16};
        shot={p.getOrCreateUniqueID(),type};level.actor=nullptr;
        air=[&]{return mode==2;};
        blockCall=[&]{
            if (mode==3) p.perform(stack,ItemUseMethod::Throw,false);
            if (mode==4) {
                air=[&]{p.perform(stack,ItemUseMethod::Throw,false);return false;};
                assert(!client.perform(stack,side));
            }
            return InteractionResult{mode==5,false};
        };
        auto blockResult=base.perform(stack,{},1,{},side,&targetBlock,true);
        assert(blockResult.mSuccess==(mode==5));
        if (mode==1 || mode==2 || mode==5) assert(client.perform(stack,side)==(mode==2));
        if (mode<=1) assert(!poll(leftHand) && mailbox.awaitingShot());
        delivery(&shot);
        auto delivered=poll(leftHand);
        assert(delivered && delivered->accepted && delivered->input.left==leftHand && delivered->id==name);
        assert(delivered->input.kind==(mode==2?UseKind::Air:UseKind::Block));
        assert(!poll(leftHand) && !mailbox.awaitingShot());
    }
    std::cout<<"PASS 96 block-target cases including block-only potions and block then air coalescing\n";
    p.main={"minecraft:snowball",11,3,&ordinary,16};p.off={};
    auto snow=p.main;
    for (int denied=0;denied<19;++denied) {
        dispatch.cancel();next();mailbox.clear();level.actor=nullptr;
        p.main=snow;p.creative=denied!=0;
        auto saved=p;
        shot={p.getOrCreateUniqueID(),ActorType::Snowball};
        air=[] {return false;};
        assert(!client.perform(p.main,hand) && !poll());
        Actor* result=&shot;
        switch(denied){
        case 0:break;
        case 1:++shot.owner;break;
        case 2:shot.kind=ActorType::ThrownEgg;break;
        case 3:shot.kind=ActorType::Arrow;break;
        case 4:++p.slot;break;
        case 5:++p.runtime;shot.owner=p.getOrCreateUniqueID();break;
        case 6:++p.dimension;break;
        case 7:++p.main.aux;break;
        case 8:p.main=initial;break;
        case 9:p.main={};break;
        case 10:level.actor=&shot;break;
        case 11:p.usingItem=1;break;
        case 12:p.spectator=true;break;
        case 13:shot.mRemoved=true;break;
        case 14:result=nullptr;break;
        case 15:mailbox.discard(p.subclient);break;
        case 16:++p.slot;assert(!poll());--p.slot;break;
        case 17:++p.subclient;break;
        case 18:--p.mTickCount;break;
        }
        delivery(result);
        p=saved;
        assert(!poll());
    }
    p.creative=true;mailbox.clear();next();level.actor=nullptr;
    shot={p.getOrCreateUniqueID(),ActorType::Snowball};
    assert(!client.perform(p.main,hand));
    next();blockCall=[] {return InteractionResult{true,false};};
    assert(on().mSuccess && poll()->input.kind==UseKind::Block && !mailbox.awaitingShot());
    delivery(&shot);assert(!poll());
    std::cout<<"PASS 19 declined launch conditions and a superseding interaction\n";
    p.creative=false;AirEffect otherPlayer;
    auto wrong=p.main;++wrong.aux;
    p.perform(p.main,ItemUseMethod::Throw,false);
    for (int denied=0;denied<5;++denied) {
        next();
        air=[&] {
            if (denied==0) p.perform(p.main,ItemUseMethod::Unknown,false);
            if (denied==1) p.perform(wrong,ItemUseMethod::Throw,false);
            if (denied==2) otherPlayer.perform(p.main,ItemUseMethod::Throw,false);
            if (denied==3) p.perform(p.main,ItemUseMethod::Interact,false);
            if (denied==4){
                blockCall=[&] {p.perform(p.main,ItemUseMethod::Throw,false);return InteractionResult{true,false};};
                assert(on().mSuccess);
            }
            return false;
        };
        assert(!client.perform(p.main,hand) && !poll());
    }
    Item bottle{Anim::Drink};
    for (auto id:{"minecraft:splash_potion","minecraft:lingering_potion","minecraft:experience_bottle"}) {
        for (bool leftHand:{false,true}) {
            next();p.main={};p.off={};
            auto& stack=leftHand?p.off:p.main;
            stack={id,32,2,&bottle,1};
            auto side=leftHand?HandSlot::Offhand:HandSlot::Mainhand;
            air=[&]{p.perform(stack,ItemUseMethod::Throw,true);return false;};
            assert(!client.perform(stack,side));
            auto ev=poll(leftHand);
            assert(ev && ev->id==id && !poll(leftHand));
            next();blockCall=[] {return InteractionResult{false,false};};
            assert(!base.perform(stack,{},1,{},side,nullptr,true).mSuccess);
            p.perform(stack,ItemUseMethod::Throw,true);
            assert(poll(leftHand) && !poll(leftHand));
            next();p.mClient.input=false;p.perform(stack,ItemUseMethod::Throw,true);
            p.mClient.input=true;
            assert(!poll(leftHand));
            (leftHand?p.main:p.off)=stack;
            next();p.perform(stack,ItemUseMethod::Throw,true);assert(!poll() && !poll(true));
        }
    }
    p.off={};p.main={"minecraft:potion",31,0,&bottle};next();
    air=[] {return true;};
    assert(client.perform(p.main,hand) && !poll());
    std::cout<<"PASS direct and nested instant bottle launches, inactive input, ambiguous hand and drink exclusion\n";
    p.main={"minecraft:glass_bottle",12,0,&ordinary};
    for(auto method:{ItemUseMethod::FillBottle,ItemUseMethod::Throw,ItemUseMethod::Attack}){
        next();air=[&]{p.perform(p.main,method,false);return false;};
        assert(!client.perform(p.main,hand));
        assert(bool(poll())==(method==ItemUseMethod::FillBottle));
    }
    std::cout<<"PASS matching local air effect only, no foreign, unrelated or nested confirmation\n";
    p.main=initial;p.off={};air=[] {return true;};
    next();assert(client.perform(p.main,hand));assert(registration.disable()&&hooks==0&&!poll());
    std::cout<<"PASS nested result, single delivery, pre/post consumption, offhand, block success, empty interact, owner, continuous use, stale, teardown\n";
}
