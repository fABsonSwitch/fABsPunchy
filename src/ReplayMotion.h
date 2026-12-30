#pragma once
#include "Gesture.h"
#include "InspectionTiming.h"
#include "StrikePlayback.h"
#include "third_party/playback/abi.h"
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <mutex>
#include <optional>
#include <string_view>
#include <type_traits>

namespace punchy::motion_stream {
using Id=std::int64_t;
enum Kind:std::uint8_t { idle, inspection, strike };
inline constexpr std::array<std::string_view,13> clipsById={
    "attack_1","attack_2","attack_3","attack_critical","attack_trident","attack_mace",
    "attack_spear_v2","new_punch_attack","interact","throw_item","shears_right","shears_left","attack"
};
constexpr std::uint64_t itemKey(std::string_view id) {
    if(id.empty()||id=="minecraft:air")return 0;
    std::uint64_t hash=14695981039346656037ull;
    for(unsigned char c:id)hash=(hash^c)*1099511628211ull;
    return hash;
}
// Windows x64, little-endian. Clip numbers refer to the local, bounded
// tables only. No pointers, actor names, inventory NBT or file paths.
struct Packet {
    Id start{};
    std::uint64_t main{},off{};
    float rate{},entrance{};
    std::array<float,28> bones{};
    Kind kind{};
    std::uint8_t index{},left{},critical{};
    std::uint32_t reserved{};
    bool operator==(Packet const&) const=default;
    bool valid(Id tick) const {
        if(tick<0 || start>tick || start< -32768 || left>1 || critical>1 || reserved)return false;
        if(kind==idle)return *this==Packet{};
        if(!(rate>0 && rate<=128 && entrance>=0 && entrance<=128))return false;
        if(kind==inspection){
            auto style=InspectStyle(index);
            Inspection inspect{1,0,style,bool(left)};
            return index && index<=unsigned(InspectStyle::GoldenDandelion) &&
                (left ? off && inspect.offhandClip() : main!=0) && !critical && !entrance &&
                rate<=2.001f && bones==std::array<float,28>{};
        }
        if(kind!=strike || !main || index>=clipsById.size())return false;
        for(std::size_t i=0;i<bones.size();i+=7){
            float norm{};
            for(std::size_t n=0;n<7;++n){
                float x=bones[i+n];
                if(!(std::abs(x)<=128.f))return false;
                if(n>=3)norm+=x*x;
            }
            if(!(norm>.999f && norm<1.001f))return false;
        }
        return true;
    }
};
static_assert(sizeof(Packet)==152 && std::is_trivially_copyable_v<Packet> && std::endian::native==std::endian::little);
struct Access {
    static Packet capture(StrikePlayback const& owner) {
        auto const& a=owner.action;
        auto pos=std::find(clipsById.begin(),clipsById.end(),a.name);
        if(a.name.empty()||pos==clipsById.end())return {};
        Packet p{};
        p.start=a.start;p.kind=strike;p.index=std::uint8_t(pos-clipsById.begin());
        p.rate=a.speed;p.entrance=a.entrance;p.left=a.left;p.critical=a.critical;
        std::size_t i{};
        for(auto b:{&a.from.hand.arm,&a.from.hand.grip,&a.from.support.arm,&a.from.support.grip}){
            auto v=b->position;
            auto q=b->rotation;
            for(auto f:{v.x,v.y,v.z,q.w,q.x,q.y,q.z})p.bones[i++]=f;
        }
        return p;
    }
    static Packet capture(Inspection const& in,float rate) {
        if(!in.actor)return {};
        Packet p{};p.kind=inspection;p.start=in.start;p.rate=rate;
        p.index=std::uint8_t(in.style);p.left=in.offhand;
        return p;
    }
    static StrikePlayback::Pose sample(Packet const& p,clips::Bank const* bank,double elapsedTicks) {
        if(!bank || p.kind!=strike || !(elapsedTicks>=0 && elapsedTicks<=32768) ||
           p.index>=clipsById.size())return {};
        auto name=clipsById[p.index];
        auto clip=bank->pick(name,"attack");
        if(!clip || !clip->renderable || clip->v2 || !(clip->length>0))return {};
        StrikePlayback saved;
        auto& a=saved.action;
        a.name=name;a.start=0;a.speed=p.rate;a.entrance=p.entrance;
        a.left=bool(p.left);a.critical=bool(p.critical);a.dual=name=="shears_left"||name=="shears_right";
        std::size_t i{};
        for(auto b:{&a.from.hand.arm,&a.from.hand.grip,&a.from.support.arm,&a.from.support.grip}){
            b->position={p.bones[i],p.bones[i+1],p.bones[i+2]};
            b->rotation={p.bones[i+3],p.bones[i+4],p.bones[i+5],p.bones[i+6]};
            i+=7;
        }
        float seconds=saved.elapsed(elapsedTicks);
        float w=saved.weight(*clip,seconds);
        if(!(w>0))return {};
        auto pose=saved.sample(*clip,seconds);
        return {saved.travel(pose.hand,a.left),a.dual?saved.travel(pose.support,!a.left):clips::Hand{},
                a.name,std::min(clip->length,seconds*a.speed),w,true,a.critical,a.dual};
    }
};
inline bool recording(PlaybackState const& s) {
    return (s.flags&PLAYBACK_STATE_RECORDING) &&
           !(s.flags&(PLAYBACK_STATE_RECORDING_PAUSED|PLAYBACK_STATE_REPLAY_ACTIVE));
}
inline bool active(PlaybackState const& s) {return (s.flags&PLAYBACK_STATE_REPLAY_ACTIVE)!=0;}
inline float alpha(PlaybackState const& s,float partial) {
    return (s.flags&PLAYBACK_STATE_HAS_TICK_ALPHA) && s.tickAlpha>=0 && s.tickAlpha<1 ? s.tickAlpha : partial;
}
struct Playback {
    Packet packet{};
    double elapsedTicks{};
    Inspection inspect(std::uint64_t actor,Grip main,Grip off,std::string_view id,std::string_view other,
                       clips::Bank const* mix=nullptr) const {
        if(packet.kind!=inspection||!actor || !(elapsedTicks>=0 && elapsedTicks<=32768))return {};
        auto style=InspectStyle(packet.index);
        auto actual=packet.left?inspectAction(off,other):inspectAction(main,id);
        if((swordInspection(style)?InspectStyle::General:style)!=actual)return {};
        Inspection result{actor,int(packet.start),style,bool(packet.left)};
        if (mix) {
            auto name=result.clipName();
            if (auto clip=inspect_timing::findClip(mix,name,result.offhand);
                clip && inspect_timing::replacement(*mix,name,*clip))
                result.replacementSeconds=inspect_timing::duration(clip->length,clip->speed);
        }
        auto progress=float(elapsedTicks*packet.rate/(20.*result.seconds()));
        if(!(progress>=0 && progress<1))return {};
        result.replayProgress=progress;
        return result;
    }
    StrikePlayback::Pose hit(clips::Bank const* bank) const {return Access::sample(packet,bank,elapsedTicks);}
};

// One retained state per recorded game actor. Baselines arrive before
// registerChannel returns. Never take the mailbox lock around API calls.
class Channel {
    struct Sample {
        Id actor{},tick{};
        Packet value{};
    };
    mutable std::mutex mutex;
    Sample latest{},pending{},submitted{};
    std::uint32_t handle{};
    static void reset(void* data) noexcept try {
        auto& self=*static_cast<Channel*>(data);
        std::lock_guard lock(self.mutex);
        self.latest={};
    } catch(...) {}
    static void receive(void* data,PlaybackRecord const* r) noexcept try {
        if(!data || !r || r->structSize<sizeof(*r)||r->channelVersion!=1 || !r->actorRuntimeId ||
           !r->data || r->size!=sizeof(Packet) || r->tick>2147483647 || r->tick<0 ||
           (r->flags&~std::uint32_t(PLAYBACK_RECORD_BASELINE|PLAYBACK_RECORD_CATCH_UP)))return;
        Packet p{};
        std::memcpy(&p,r->data,sizeof(p));
        if(!p.valid(r->tick))return;
        auto& self=*static_cast<Channel*>(data);
        std::lock_guard lock(self.mutex);
        self.latest={r->actorRuntimeId,r->tick,p};
    } catch(...) {}
public:
    bool attach(PlaybackApiV1 const& api) {
        if(handle)return true;
        PlaybackChannelDesc d{sizeof(d),PLAYBACK_CHANNEL_STATE,1,0,"fabs.punchy.motion",this,receive,reset};
        handle=api.registerChannel(&d);
        return handle!=0;
    }
    bool attached() const {return handle!=0;}
    void detach(PlaybackApiV1 const* api) {
        if(api && handle)api->unregisterChannel(handle);
        handle=0;
        submitted={};
        std::lock_guard lock(mutex);
        latest=pending={};
    }
    // Render thread. An action already in progress retains its original
    // simulation age when the recording begins.
    void capture(PlaybackState const& s,Id actor,int actorTick,Packet p,std::string_view main,std::string_view off) {
        if(!actor || !recording(s) || s.currentTick<0 || s.currentTick>2147483647)return;
        if(p.kind!=idle) {
            p.main=itemKey(main);p.off=itemKey(off);
            p.start=s.currentTick-(Id(actorTick)-p.start);
            if(!p.valid(s.currentTick))p={};
        }
        std::lock_guard lock(mutex);
        pending={actor,s.currentTick,p};
    }
    // Client tick only. The SDK stamps the write with its current tick.
    // Duplicate renders never produce duplicate actions.
    bool publish(PlaybackApiV1 const& api,PlaybackState const& s) {
        Sample next{};
        {
            std::lock_guard lock(mutex);
            next=pending;
            pending={};
        }
        if(!handle || !recording(s)) {submitted={};return false;}
        if(submitted.tick>s.currentTick)submitted={};
        if(!next.actor || next.tick>s.currentTick || s.currentTick-next.tick>3) {
            if(!submitted.actor || submitted.value.kind==idle || s.currentTick-submitted.tick<=3)return false;
            next={submitted.actor,s.currentTick,{}};
        }
        if(next.actor==submitted.actor && next.value==submitted.value) {
            submitted.tick=next.tick;
            return false;
        }
        if(!api.writeRecord(handle,next.actor,&next.value,sizeof(Packet)))return false;
        submitted=next;
        return true;
    }
    Playback resolve(PlaybackState const& s,float partial,std::string_view main,std::string_view off) const {
        if(!active(s) || (s.flags&PLAYBACK_STATE_CATCHING_UP) ||
           s.cameraMode!=PLAYBACK_CAMERA_FIRST_PERSON || !s.followedActorRuntimeId ||
           s.currentTick<0 || s.currentTick>2147483647)return {};
        std::lock_guard lock(mutex);
        auto const& p=latest.value;
        if(latest.actor!=s.followedActorRuntimeId || latest.tick>s.currentTick || p.kind==idle ||
           p.main!=itemKey(main) || p.off!=itemKey(off))return {};
        return {p,double(s.currentTick-p.start)+alpha(s,partial)};
    }
};
}
