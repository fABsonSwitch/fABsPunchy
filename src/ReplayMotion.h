#pragma once
#include "Gesture.h"
#include "InspectionTiming.h"
#include "StrikePlayback.h"
#include "BarePunch.h"
#include "Mining.h"
#include "SpecialRoute.h"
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
enum Kind:std::uint8_t { idle, inspection, strike, bareStrike, miningStroke, bowDraw };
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
// Distinguish new named spear loops from the older generic mining
// phase captures. Older readers reject this marker on mining packets.
inline constexpr std::uint32_t spearLoopMarker=0x53505231u;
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
        // Dynamic inspections keep a stable ID, never a pack index or path.
        // Older readers safely reject that optional use of the reserved word.
        bool pack=kind==inspection && index==unsigned(InspectStyle::Pack);
        bool spear=kind==miningStroke && index!=Mining::Start && reserved==spearLoopMarker;
        if(tick<0 || start>tick || start< -32768 || left>1 || critical>1 || (reserved!=0)!=(pack || spear))return false;
        if(kind==idle)return *this==Packet{};
        if(!(rate>0 && rate<=128 && entrance>=0 && entrance<=128))return false;
        if(kind==inspection){
            auto style=InspectStyle(index);
            Inspection inspect{1,0,style,bool(left)};
            return index && index<=unsigned(InspectStyle::Pack) &&
                (left ? off && inspect.offhandClip() : main!=0) && !critical && !entrance &&
                rate<=2.001f && bones==std::array<float,28>{};
        }
        // Keep the original v1 wire layout. Fists store one rebased arm.
        // Mining stores both release bones, cycle time and wind-up age.
        std::size_t count=bones.size();
        if(kind==bareStrike){
            if(main || index || left || critical)return false;
            count=7;
        }else if(kind==miningStroke){
            if(left || critical || index<Mining::Start || index>Mining::End ||
               !(bones[14]>=0 && bones[14]<=32768) || std::trunc(bones[14])!=bones[14])return false;
            count=14;
        }else if(kind==bowDraw){
            // 0..28 is the native pull clock saturated at full charge.
            // 29..33 is the five-tick visual fade after release.
            if(main!=itemKey("minecraft:bow") || index>33 || left || critical || rate!=1.f)return false;
        }else if(kind!=strike || !main || index>=clipsById.size())return false;
        for(std::size_t i=count+(kind==miningStroke);i<bones.size();++i)if(bones[i]!=0)return false;
        for(std::size_t i=0;i<count;i+=7){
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
    static void storeBone(Packet& p,std::size_t i,auto const& bone) {
        auto v=bone.position;
        auto q=bone.rotation;
        for(auto f:{v.x,v.y,v.z,q.w,q.x,q.y,q.z})p.bones[i++]=f;
    }
    static void restoreBone(Packet const& p,std::size_t i,auto& bone) {
        bone.position={p.bones[i],p.bones[i+1],p.bones[i+2]};
        bone.rotation={p.bones[i+3],p.bones[i+4],p.bones[i+5],p.bones[i+6]};
    }
    // Retain the two entry poses, not a use request. Sampling these
    // against the clip keeps both wrists continuous through a fast redraw.
    static Packet captureBow(SpecialRoute const& route) {
        auto const& s=route.right;
        if (s.track.action!=SpecialPlayback::Action::Bow || s.left || s.last<0) return {};
        auto release=s.fading>=0;
        double elapsed=(release?s.fading:double(s.last))-s.track.start;
        if (elapsed<0 || (release && (s.last<s.fading || s.last-s.fading>=5)))return {};
        Packet p{};
        p.kind=bowDraw;p.start=s.last;p.rate=1;
        p.index=std::uint8_t(release ? 29+int(s.last-s.fading) : std::clamp(s.rangedElapsed,0,28));
        p.entrance=float(std::min(128.,elapsed*.05));
        std::size_t i=0;
        for (auto const* mat:{&s.track.from.arm,&s.track.from.item,&s.track.other.arm,&s.track.other.item}) {
            auto q=glm::normalize(glm::quat_cast(*mat));
            for(auto f:{(*mat)[3].x,(*mat)[3].y,(*mat)[3].z,q.w,q.x,q.y,q.z})p.bones[i++]=f;
        }
        return p;
    }
    static SpecialPlayback::Pose bow(Packet const& p,clips::Bank const* bank,double age) {
        if (!bank || p.kind!=bowDraw || !(age>=0 && age<4))return {};
        SpecialPlayback saved;
        auto& t=saved.track;
        t.name="use_bow_right";t.action=SpecialPlayback::Action::Bow;
        t.speed=1;t.entry=.25f;t.dual=t.sustain=true;
        std::size_t i=0;
        for (auto* mat:{&t.from.arm,&t.from.item,&t.other.arm,&t.other.item}) {
            *mat=glm::mat4_cast(glm::normalize(glm::quat(p.bones[i+3],p.bones[i+4],p.bones[i+5],p.bones[i+6])));
            (*mat)[3]={p.bones[i],p.bones[i+1],p.bones[i+2],1.f};
            i+=7;
        }
        // The original start and release clocks are integral simulation
        // ticks. Recover them before testing the half-second mesh cue.
        double held=std::round(double(p.entrance)*20.);
        if(p.index>=29){
            saved.stop(*bank,held);
            age+=p.index-29;
        }
        return saved.sample(*bank,held+age);
    }
    static Packet capture(BarePunch const& owner) {
        if(owner.start<0)return {};
        Packet p{};
        p.kind=bareStrike;p.start=Id(owner.start);p.rate=owner.speed;p.entrance=owner.entrance;
        storeBone(p,0,owner.from);
        return p;
    }
    static Packet capture(Mining const& owner) {
        if(!owner.playing())return {};
        Packet p{};
        p.kind=miningStroke;p.start=owner.last;p.rate=owner.speed;p.index=std::uint8_t(owner.phase);
        if(owner.spearLoop)p.reserved=spearLoopMarker;
        p.entrance=float(owner.time);
        storeBone(p,0,owner.source.arm);
        storeBone(p,7,owner.source.grip);
        p.bones[14]=float(std::min(owner.last-owner.began,32768));
        return p;
    }
    static BarePunch::Pose punch(Packet const& p,clips::Bank const* bank,double age) {
        if(!bank || p.kind!=bareStrike || !(age>=0 && age<=32768))return {};
        auto clip=bank->pick("new_punch_attack","attack");
        if(!clip || !clip->renderable || !(clip->length>0 && clip->speed>0))return {};
        BarePunch saved;
        saved.start=0;saved.speed=p.rate;saved.entrance=p.entrance;
        restoreBone(p,0,saved.from);
        return saved.render(*clip,age);
    }
    static Mining::Pose mine(Packet const& p,clips::Bank const* bank,double age,std::string_view id,bool cube) {
        // Samples are refreshed every actor tick. Never let a lost release
        // run the loop forever, or turn playback input into a real break.
        if(!bank || p.kind!=miningStroke || !(age>=0 && age<4) || MiningInput::disabled(id))return {};
        Mining saved;
        saved.phase=Mining::Phase(p.index);saved.speed=p.rate;saved.time=p.entrance;
        auto find=[&](std::string_view name) -> clips::Clip const* {
            auto c=bank->pick(name,"mining");
            return c && !c->v2 && c->renderable && c->length>0 && c->speed>0 ? c : nullptr;
        };
        saved.spearLoop=p.reserved==spearLoopMarker;
        if(saved.spearLoop && !Mining::spear(id))return {};
        if(id=="minecraft:shears" || saved.spearLoop){
            saved.began=0;
            if(auto c=find(saved.spearLoop?"attack_spear_v2":"shears_right"))
                return saved.singlePose(*c,int(p.bones[14]),float(age));
            return {};
        }
        auto names=Mining::stroke(id,cube);
        Mining::Tracks tracks{find(names.start),find(names.loop),find(names.end)};
        if(!tracks.start || !tracks.loop || !tracks.end)return {};
        restoreBone(p,0,saved.source.arm);
        restoreBone(p,7,saved.source.grip);
        return saved.render(tracks,float(age));
    }
    static Packet capture(StrikePlayback const& owner) {
        auto const& a=owner.action;
        auto pos=std::find(clipsById.begin(),clipsById.end(),a.name);
        if(a.name.empty()||pos==clipsById.end())return {};
        Packet p{};
        p.start=a.start;p.kind=strike;p.index=std::uint8_t(pos-clipsById.begin());
        p.rate=a.speed;p.entrance=a.entrance;p.left=a.left;p.critical=a.critical;
        std::size_t i{};
        for(auto b:{&a.from.hand.arm,&a.from.hand.grip,&a.from.support.arm,&a.from.support.grip}){
            storeBone(p,i,*b);
            i+=7;
        }
        return p;
    }
    // Third-person cameras can leave the hand pass unscheduled. Project
    // only an accepted local spear attack using the real clip selector.
    // Never advance, consume or cancel the player's live action here.
    static Packet spear(StrikePlayback shadow,clips::Bank const* bank,Selection key,
                        std::string_view item,Owner owner,int tick,Swing accepted,
                        bool critical,bool grounded,float speed) {
        if((owner!=Owner::Standalone && owner!=Owner::Build) || !key.actor ||
           !item.starts_with("minecraft:") || !item.ends_with("_spear") ||
           accepted.actor!=key.actor || accepted.action!=Action::Swing ||
           accepted.tick<0 || accepted.tick>tick)return {};
        if(shadow.last<accepted.tick && accepted.tick<tick)
            shadow.update(bank,key,item,accepted.tick,0.f,speed,{accepted.tick,critical,false,false,grounded});
        auto pose=shadow.update(bank,key,item,tick,0.f,speed,
            {accepted.tick,critical,false,false,grounded});
        return pose.active && pose.name=="attack_spear_v2" ? capture(shadow) : Packet{};
    }
    static Packet capture(Inspection const& in,float rate) {
        if(!in.actor)return {};
        Packet p{};p.kind=inspection;p.start=in.start;p.rate=rate;
        p.index=std::uint8_t(in.style);p.left=in.offhand;p.reserved=in.trigger;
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
            restoreBone(p,i,*b);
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
        if(style!=InspectStyle::Pack && (swordInspection(style)?InspectStyle::General:style)!=actual)return {};
        Inspection result{actor,int(packet.start),style,bool(packet.left)};
        result.trigger=packet.reserved;
        if (mix) {
            auto name=result.clipName();
            if (auto clip=inspect_timing::findClip(mix,name,result.offhand,result.trigger);
                clip && inspect_timing::replacement(*mix,name,*clip))
                result.replacementSeconds=inspect_timing::duration(clip->length,clip->speed);
        }
        if (!(result.seconds()>0.f)) return {};
        auto progress=float(elapsedTicks*packet.rate/(20.*result.seconds()));
        if(!(progress>=0 && progress<1))return {};
        result.replayProgress=progress;
        return result;
    }
    StrikePlayback::Pose hit(clips::Bank const* bank) const {return Access::sample(packet,bank,elapsedTicks);}
    SpecialPlayback::Pose bow(clips::Bank const* bank) const {return Access::bow(packet,bank,elapsedTicks);}
    int pull() const {
        if(packet.kind!=bowDraw || !(elapsedTicks>=0 && elapsedTicks<4))return -2;
        return packet.index>=29 ? -1 : std::min(28,int(packet.index)+int(elapsedTicks));
    }
    BarePunch::Pose punch(clips::Bank const* bank) const {return Access::punch(packet,bank,elapsedTicks);}
    Mining::Pose mine(clips::Bank const* bank,std::string_view id,bool cube) const {
        return Access::mine(packet,bank,elapsedTicks,id,cube);
    }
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
    void capture(PlaybackState const& s,Id actor,int actorTick,Packet p,std::string_view main,std::string_view off,
                 bool fallback=false) {
        if(!actor || !recording(s) || s.currentTick<0 || s.currentTick>2147483647)return;
        if(p.kind!=idle) {
            p.main=itemKey(main);p.off=itemKey(off);
            p.start=s.currentTick-(Id(actorTick)-p.start);
            if(!p.valid(s.currentTick))p={};
        }
        std::lock_guard lock(mutex);
        // A hand frame always wins, including a deliberate clear. A tick
        // can arrive just after Playback has advanced the recording clock.
        if(fallback && (p.kind!=strike || (pending.actor &&
           pending.tick<=s.currentTick && s.currentTick-pending.tick<=1)))return;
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
        if(!handle || !recording(s) || s.currentTick<0 || s.currentTick>2147483647) {
            // A pause freezes Playback time, not the live game. Keep the last
            // accepted action until the first resumed frame can replace it.
            // A negative tick is never a recorded sample.
            if(handle && submitted.actor && (s.flags&PLAYBACK_STATE_RECORDING) &&
               (s.flags&PLAYBACK_STATE_RECORDING_PAUSED) && !active(s))submitted.tick=-1;
            else submitted={};
            return false;
        }
        if(submitted.tick>s.currentTick)submitted={};
        bool resumed=submitted.tick<0;
        if(!next.actor || next.tick>s.currentTick || s.currentTick-next.tick>3) {
            if(!submitted.actor || (!resumed && s.currentTick-submitted.tick<=3))return false;
            next={submitted.actor,s.currentTick,{}};
        }
        // Retained records are keyed by actor. Close the previous actor
        // before changing owners so a chunk baseline cannot revive its pose.
        bool wrote=false;
        if(submitted.actor && submitted.actor!=next.actor) {
            Packet end{};
            if(!api.writeRecord(handle,submitted.actor,&end,sizeof(end)))return false;
            submitted={};
            wrote=true;
        }
        if(!submitted.actor && next.value.kind==idle)return wrote;
        if(next.actor==submitted.actor && next.value==submitted.value) {
            submitted.tick=next.tick;
            return wrote;
        }
        if(!api.writeRecord(handle,next.actor,&next.value,sizeof(Packet)))return wrote;
        submitted=next.value.kind==idle ? Sample{} : next;
        return true;
    }
    // Optional Playback observation for the recorded avatar. A free camera
    // has no followed actor. It must still draw this actor, never the viewer.
    // The SDK snapshot is read by the caller before taking our channel lock.
    std::uint32_t action(PlaybackState const& s,std::uint64_t actor,std::uint64_t gen,
                         Id tick,std::string_view main,Id& start,clips::Bank const* bank) const {
        if (!actor || !active(s) || (s.flags&PLAYBACK_STATE_CATCHING_UP) || tick<0 || tick>2147483647 ||
            tick!=s.currentTick || gen!=s.seekGeneration || actor!=std::uint64_t(s.recordedPlayerRuntimeId)) return 0;
        Packet p{};
        {
            std::lock_guard guard(mutex);
            if (latest.actor!=s.recordedPlayerRuntimeId || latest.tick>tick) return 0;
            p=latest.value;
        }
        if (p.kind==idle || p.left || p.main!=itemKey(main)) return 0;
        auto age=double(tick-p.start)+alpha(s,0.f);
        if (p.kind==miningStroke) {
            if (age>=4. || p.index==Mining::End || main=="minecraft:shears" || MiningInput::disabled(main) ||
                (p.reserved==spearLoopMarker && !Mining::spear(main))) return 0;
            start=p.start-Id(p.bones[14]);
            return 2;
        }
        if (p.kind==bowDraw) {
            if (age>=4. || p.index>=29) return 0;
            start=p.start-Id(std::lround(double(p.entrance)*20.));
            return 3;
        }
        if (p.kind==strike) {
            auto name=clipsById[p.index];
            if (name=="interact" || name=="throw_item" || name.starts_with("shears_") ||
                !Access::sample(p,bank,age).active) return 0;
        } else if (p.kind!=bareStrike || !Access::punch(p,bank,age).active) return 0;
        start=p.start;
        return 1;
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
