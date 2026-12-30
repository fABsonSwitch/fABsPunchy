#include "ReplayMotion.h"
#include <cstdio>
#include <cstdlib>
#include <limits>
using namespace punchy;
using namespace punchy::motion_stream;
using N = std::string_view;
static Channel channel{};
static PlaybackChannelDesc desc{};
static PlaybackState current{};
static Packet packet{};
static Id recorded{};
static int writes{};
static bool baseline{};
#define check(b) do {if(!(b)) {std::fprintf(stderr,"FAIL line %d: %s\n",__LINE__,#b); std::exit(1);}} while(false)
void deliver(Packet const& p,std::uint32_t flags=0,int bytes=sizeof(Packet),unsigned version=1) {
    PlaybackRecord r{sizeof(r),flags,recorded,901,version,unsigned(bytes),reinterpret_cast<std::uint8_t const*>(&p)};
    desc.onRecord(desc.userData,&r);
}
auto acquire(PlaybackChannelDesc const* d) -> std::uint32_t {
    check(N(d->name)=="fabs.punchy.motion" && d->kind==PLAYBACK_CHANNEL_STATE);
    desc=*d;
    if(baseline)deliver(packet,PLAYBACK_RECORD_BASELINE|PLAYBACK_RECORD_CATCH_UP);
    return 66;
}
void release(std::uint32_t h){check(h==66);desc={};}
bool write(std::uint32_t h,Id actor,void const* p,std::uint32_t bytes){
    check(actor==42 && h==66 && bytes==sizeof(packet));
    std::memcpy(&packet,p,sizeof(packet));recorded=current.currentTick;++writes;return true;
}
bool get(PlaybackState* s){*s=current;return true;}
PlaybackApiV1 api{sizeof(api),PLAYBACK_API_VERSION,get,acquire,release,write};
constexpr Selection local{42,0,1,34};
constexpr N sword="minecraft:diamond_sword";
void save(Packet const& p,N item,N off,int when=100){
    current={};current.flags=PLAYBACK_STATE_RECORDING;current.currentTick=9;
    channel.capture(current,42,when,p,item,off);
    ++current.currentTick;
    check(channel.publish(api,current));
    check(packet.kind==p.kind && packet.valid(recorded));
    channel.capture(current,42,when+1,p,item,off);
    check(!channel.publish(api,current));
    channel.detach(&api);baseline=true;
    check(channel.attach(api));baseline=false;
    current.flags=PLAYBACK_STATE_REPLAY_ACTIVE|PLAYBACK_STATE_HAS_TICK_ALPHA|PLAYBACK_STATE_REPLAY_PAUSED;
    current.cameraMode=PLAYBACK_CAMERA_FIRST_PERSON;
    current.followedActorRuntimeId=current.recordedPlayerRuntimeId=901;
}
bool same(glm::mat4 const& a, glm::mat4 const& b){
    for(int i=0;i<4;i++)if(!(glm::length(a[i]-b[i])<.00005f))return false;
    return true;
}
bool same(clips::Hand const& a,clips::Hand const& b){return same(a.arm,b.arm)&&same(a.item,b.item);}
void compare(StrikePlayback::Pose const& actual, StrikePlayback::Pose const& expected) {
    check(actual.active == expected.active);
    if(!actual.active)return;
    check(actual.name==expected.name && actual.critical==expected.critical && actual.dual==expected.dual);
    check(std::abs(actual.time-expected.time)<.00005f && std::abs(actual.weight-expected.weight)<.00005f);
    check(same(actual.hand,expected.hand)&&same(actual.support,expected.support));
}
int main(int argc,char** argv){
    check(argc==2);
    auto bank=clips::Bank::read(argv[1]);
    check(channel.attach(api));
    struct Example { N id;bool block{},left{},critical{}; };
    constexpr Example cases[]={{sword},{"minecraft:trident"},{sword,false,false,true},{"minecraft:mace"},
        {"minecraft:iron_spear"},{"minecraft:diamond"},{"minecraft:stone",true},{"minecraft:egg"},
        {"minecraft:shears"},{"minecraft:shears",false,true}};
    int samples{};
    for(auto q:cases) {
        for(float rate:{.5f,1.f,1.8f}){
            StrikePlayback state;
            auto step=[&](int tick,float alpha){return state.update(&bank,local,q.id,tick,alpha,rate,{100,q.critical,q.block,q.left});};
            check(step(100,0).active);
            save(Access::capture(state),q.id,"");
            for(int t:{1,2,4,7,9,13,20,30,55,100,145}){
                current.currentTick=9+t;
                current.tickAlpha=.625f;
                auto real=step(100+t,.625f);
                compare(channel.resolve(current,.913f,q.id,"").hit(&bank),real);
                compare(channel.resolve(current,.13f,q.id,"").hit(&bank),real);
                ++samples;
            }
            current.currentTick=11;
            StrikePlayback reference;
            reference.update(&bank,local,q.id,100,0,rate,{100,q.critical,q.block,q.left});
            compare(channel.resolve(current,.0f,q.id,"").hit(&bank),
                reference.update(&bank,local,q.id,102,.625f,rate,{100,q.critical,q.block,q.left}));
        }
    }
    std::printf("PASS %d strike snapshots including normalized progress, left hand, offhand, critical, seek, rate, repeated renders\n",samples);
    StrikePlayback chain;
    for(int trigger:{100,104,108}){
        check(chain.update(&bank,local,sword,trigger,.0f,1.f,{trigger}).active);
        save(Access::capture(chain),sword,"",trigger);
        current.tickAlpha=.3f;
        compare(channel.resolve(current,.0f,sword,"").hit(&bank),chain.update(&bank,local,sword,trigger+1,.3f,1.f,{trigger}));
    }
    std::puts("PASS retrigger blending from previous pose");
    int fists=0,strokes=0;
    for(float rate:{.5f,1.f,1.8f}){
        BarePunch fist;
        for(int tick:{100,102,106,111,112,113,116,125}){
            Swing input{42,tick<102?100:tick<111?102:111,Action::Swing};
            auto live=fist.update(&bank,input,42,tick,.625f,rate);
            if(!live.active)continue;
            save(Access::capture(fist),"","minecraft:shield",tick);
            auto age=9-packet.start+.625;
            auto seen=Playback{packet,age}.punch(&bank);
            check(seen.active && same(seen.travel,live.travel) && seen.weight==live.weight);
            check(!channel.resolve(current,.5f,sword,"minecraft:shield").punch(&bank).active);
            auto invalid=packet;invalid.bones[7]=1;check(!invalid.valid(recorded));
            ++fists;
        }
        for(N id:{"","minecraft:diamond_shovel","minecraft:stone","minecraft:shears","minecraft:trident","minecraft:iron_spear"}){
            Mining tool;
            unsigned phases{};
            bool cube=id=="minecraft:stone";
            for(int t=0;t<85;++t){
                bool held=t<48;
                auto live=tool.update(&bank,local,id,100+t,.625f,rate,{t==0?100:-1,held,held,held,cube});
                if(!live.active)continue;
                save(Access::capture(tool),id,"",100+t);
                phases|=1u<<live.phase;
                check((packet.reserved==spearLoopMarker)==Mining::spear(id));
                if(Mining::spear(id)) {
                    check((!Playback{packet,.625}.mine(&bank,"minecraft:shears",false).active));
                    auto bad=packet;bad.index=Mining::Start;check(!bad.valid(recorded));
                    bad=packet;bad.reserved++;check(!bad.valid(recorded));
                }
                if(id.empty()) {
                    // Older spear snapshots used the ordinary unarmed phases.
                    auto legacy=packet;legacy.main=itemKey("minecraft:iron_spear");
                    auto old=Playback{legacy,.625}.mine(&bank,"minecraft:iron_spear",false);
                    check(old.active && same(old.hand,live.hand));
                }
                auto seen=Playback{packet,.625}.mine(&bank,id,cube);
                check(seen.active && seen.phase==live.phase && same(seen.hand,live.hand) &&
                    same(seen.support,live.support) && std::abs(seen.brace-live.brace)<.00005f);
                check((!Playback{packet,4}.mine(&bank,id,cube).active));
                auto invalid=packet;invalid.bones[14]=.5f;check(!invalid.valid(recorded));
                invalid=packet;invalid.index=9;check(!invalid.valid(recorded));
                ++strokes;
            }
            check((phases&12)==12 && (id=="minecraft:shears" || Mining::spear(id) || (phases&2)));
        }
    }
    std::printf("PASS %d empty-hand and %d mining poses including release and shears\n",fists,strokes);
    using S=InspectStyle;
    struct Test {S style; Grip grip;N id;};
    constexpr Test test[]={{S::General,Grip::Blade,sword},{S::Classic,Grip::Blade,sword},{S::Rework,Grip::Blade,sword},
        {S::Horn,Grip::General,"minecraft:goat_horn"},{S::Pickaxe,Grip::Pick,"minecraft:iron_pickaxe"},
        {S::GoldenDandelion,Grip::General,"minecraft:golden_dandelion"}};
    samples=0;
    for(auto t:test)for(bool left:{false,true}){
        Inspection ins{42,92,t.style,left};
        if(left&&!ins.offhandClip())continue;
        auto item=left?N{}:t.id,off=left?t.id:N{};
        save(Access::capture(ins,1.2f),item,off,100);
        for(int at:{19,14,11,30,10,127,290,511}){
            current.currentTick=at;current.tickAlpha=.125f;
            auto res=channel.resolve(current,.53f,item,off);
            auto seen=res.inspect(901,t.grip,t.grip,item,off);
            auto expected=ins.progress(Frame{100+at-9,.125f},1.2f);
            check(bool(seen.actor)==(expected<1));
            if(seen.actor) {
                check(seen.style==ins.style&&seen.offhand==left&&seen.actor==901);
                check(std::abs(seen.progress(Frame{0,0},.1f)-expected)<.00001f);
            }
            ++samples;
        }
    }
    std::printf("PASS %d seekable inspection snapshots, all 6 styles, matching offhand support\n",samples);
    save(Access::capture(Inspection{42,100,S::General,false},1),sword,"");
    auto visible=[](){return channel.resolve(current,0,sword,"").packet.kind==inspection;};
    check(visible());
    check(channel.resolve(current,0,"minecraft:stone","").packet.kind==idle);
    check(channel.resolve(current,0,sword,"minecraft:shield").packet.kind==idle);
    current.followedActorRuntimeId=42;check(!visible());
    current.followedActorRuntimeId=901;current.cameraMode=0;check(!visible());
    current.cameraMode=PLAYBACK_CAMERA_FIRST_PERSON;current.flags|=PLAYBACK_STATE_CATCHING_UP;check(!visible());
    current.flags&=~PLAYBACK_STATE_CATCHING_UP;current.currentTick=recorded-1;check(!visible());
    current.currentTick=recorded;check(visible());
    desc.onReset(desc.userData);check(!visible());
    Packet bad=packet;bad.start=recorded+1;deliver(bad);check(!visible());
    bad=packet;bad.rate=std::numeric_limits<float>::quiet_NaN();deliver(bad);check(!visible());
    bad=packet;bad.index=255;deliver(bad);check(!visible());
    deliver(packet,0,8);deliver(packet,0,152,2);check(!visible());
    deliver(packet);check(visible());deliver({});check(!visible());
    current.flags=PLAYBACK_STATE_RECORDING|PLAYBACK_STATE_RECORDING_PAUSED;
    channel.capture(current,42,100,packet,sword,"");check(!channel.publish(api,current));
    channel.detach(&api);check(!channel.attached());
    std::printf("PASS actor remap, items, freecam, pause, catch-up, baseline, malformed samples, cancellation, legacy playback and optional detach, %d writes\n",writes);
}
