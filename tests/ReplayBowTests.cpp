#include "ReplayMotion.h"
#include "AttachableMesh.h"
#include <cstdio>
#include <cstdlib>
using namespace punchy;
using namespace punchy::motion_stream;
using DrawPose=SpecialPlayback::Pose;
static unsigned checks{},writes{},poses{},starts{},ends{},tones{},frames[4]{};
#define check(x) do {++checks; if(!(x)){std::fprintf(stderr,"FAIL %d %s\n",__LINE__,#x);std::exit(1);}} while(0)
static constexpr auto id="minecraft:bow";
static PlaybackChannelDesc desc{};
static Packet sent{};
static std::uint32_t attach(PlaybackChannelDesc const* d){desc=*d;return 9;}
static void detach(std::uint32_t h){check(h==9);}
static bool write(std::uint32_t h,Id actor,void const* p,std::uint32_t bytes){
    check(actor==37 && h==9 && bytes==152);++writes;
    std::memcpy(&sent,p,sizeof(sent));return true;
}
static PlaybackApiV1 api{sizeof(api),PLAYBACK_API_VERSION,nullptr,attach,detach,write};
static void compare(glm::mat4 const& a,glm::mat4 const& b){
    for(int i=0;i<4;++i)check(glm::length(a[i]-b[i])<.00005f);
}
static void compare(DrawPose const& a,DrawPose const& b){
    check(a.active==b.active);check(!b.loadBow);
    if(!a.active)return;
    ++poses;
    check(a.action==b.action && a.name==b.name && a.dual==b.dual && a.left==b.left);
    check(a.supportItem==b.supportItem && a.meshStarted==b.meshStarted);
    check(std::abs(a.time-b.time)<.00001f && std::abs(a.weight-b.weight)<.00001f);
    compare(a.hand.arm,b.hand.arm);compare(a.hand.item,b.hand.item);
    compare(a.support.arm,b.support.arm);compare(a.support.item,b.support.item);
}
static void run(clips::Bank const& bank,int period,bool fast){
    SpecialRoute route;
    SpecialRoute::Input input;
    input.key={37,0,1,90};input.id=id;
    Channel channel;
    check(channel.attach(api));
    int duration=-1;
    constexpr Id remote=4611686018427387904;
    PlaybackState state{};
    for(int t=0;t<154;++t){
        const bool held=(t<43 || (t>=45 && t<64) || (t>=70 && t<72) || (t>=79 && t<146));
        if(held && duration<0)++starts;
        if(!held && duration>=0)++ends;
        duration=held?duration+1:-1;
        input.usingItem=held;input.useHeld=held;
        input.elapsed=std::max(0,duration);
        int const tick=157+t;
        state.currentTick=21+t;
        state.flags=PLAYBACK_STATE_RECORDING;
        const DrawPose first=route.update(&bank,input,tick,0,fast?2.f:1.f);
        const auto observed=first.active?Access::captureBow(route):Packet{};
        if(first.active)check(observed.kind==bowDraw);
        channel.capture(state,37,tick,observed,id,"");
        const bool wrote=channel.publish(api,state);
        if(first.active){
            check(wrote&&sent.valid(state.currentTick)&&sent.kind==bowDraw);
            check(sent.start==state.currentTick);
        }
        if(!wrote)continue;
        const auto data=sent;
        PlaybackRecord r{sizeof(r),PLAYBACK_RECORD_BASELINE|PLAYBACK_RECORD_CATCH_UP,state.currentTick,remote,1,sizeof(data),
            reinterpret_cast<std::uint8_t const*>(&data)};
        desc.onReset(desc.userData);desc.onRecord(desc.userData,&r);
        state.flags=PLAYBACK_STATE_REPLAY_ACTIVE|PLAYBACK_STATE_HAS_TICK_ALPHA|PLAYBACK_STATE_REPLAY_PAUSED;
        state.cameraMode=PLAYBACK_CAMERA_FIRST_PERSON;state.followedActorRuntimeId=state.recordedPlayerRuntimeId=remote;
        check(channel.resolve(state,0,"minecraft:crossbow","").packet.kind==idle);
        check(channel.resolve(state,0,id,"minecraft:shield").packet.kind==idle);
        for(int j=0;j<period;++j){
            float part=float(j)/float(period);state.tickAlpha=part;
            DrawPose expected=j?route.update(&bank,input,tick,part,fast?2.f:1.f):first;
            if(expected.loadBow)++tones;
            auto playback=channel.resolve(state,.62f,id,"");
            auto result=playback.bow(&bank);
            compare(expected,result);
            compare(result,channel.resolve(state,.08f,id,"").bow(&bank));
            if(result.active){
                const int frame=attachable::rangedFrame(false,duration,0,"",expected.meshStarted);
                check(frame==attachable::rangedFrame(false,playback.pull(),0,"",result.meshStarted));
                ++frames[frame];
            }
            if(j==0 && held){
                for(int skip=1;skip<=3;++skip){
                    if((t<43&&t+skip>=43)||(t<64&&t+skip>=64)||(t<72&&t+skip>=72)||(t<146&&t+skip>=146))continue;
                    auto copy=route;auto next=input;next.elapsed+=skip;
                    auto future=copy.update(&bank,next,tick+skip,0.f,1.f);
                    compare(future,Access::bow(data,&bank,skip));
                }
                check(!Access::bow(data,&bank,4).active && !Access::bow(data,nullptr,0).active);
            }
        }
        state.cameraMode=PLAYBACK_CAMERA_FREECAM;
        check(!channel.resolve(state,0,id,"").bow(&bank).active);
        state.cameraMode=PLAYBACK_CAMERA_FIRST_PERSON;state.flags|=PLAYBACK_STATE_CATCHING_UP;
        check(!channel.resolve(state,0,id,"").bow(&bank).active);
        if(first.active){
            auto invalid=data;
            invalid.index=34;check(!invalid.valid(state.currentTick));
            invalid=data;invalid.main=itemKey("minecraft:crossbow");check(!invalid.valid(state.currentTick));
            invalid=data;invalid.bones[3]=9;check(!invalid.valid(state.currentTick));
            invalid=data;invalid.rate=1.5f;check(!invalid.valid(state.currentTick));
            invalid=data;invalid.left=1;check(!invalid.valid(state.currentTick));
        }
    }
    channel.detach(&api);
}
int main(int argc,char**argv){
    if(argc!=2)return 2;
    auto bank=clips::Bank::read(argv[1]);
    for(int n:{1,2,3,8})for(bool speed:{false,true})run(bank,n,speed);
    for(auto n:frames)check(n);
    check(tones>0);
    std::printf("PASS %u checks %u pose comparisons %u writes %u draws %u releases %u suppressed cues, bow stages %u %u %u %u\n",checks,poses,writes,starts,ends,tones,frames[0],frames[1],frames[2],frames[3]);
}
