#include "ReplayMotion.h"
#include <cstdio>
#include <cstdlib>
#include <vector>

using namespace punchy;
using namespace punchy::motion_stream;
constexpr Id Player=4611686018427387904;
constexpr Selection key{Player,0,2,34};
constexpr auto iron="minecraft:iron_spear";
static unsigned checks{};
#define CHECK(x) do { ++checks; if(!(x)) { std::fprintf(stderr,"FAIL line %d: %s\n",__LINE__,#x); std::exit(1); } } while(false)
struct Record{Id tick,actor; Packet value;};
std::vector<Record> sent;
PlaybackState state{};
PlaybackChannelDesc config{};
std::uint32_t openChannel(PlaybackChannelDesc const* d){CHECK(d && d->kind==PLAYBACK_CHANNEL_STATE);config=*d;return 29;}
void closeChannel(std::uint32_t h){CHECK(h==29);}
bool submit(std::uint32_t token,Id actor,void const* source,std::uint32_t n){
    CHECK(actor && token==29 && n==sizeof(Packet) && source);
    sent.push_back({state.currentTick,actor,{}});
    std::memcpy(&sent.back().value,source,n);
    CHECK(sent.back().value.valid(state.currentTick));
    return true;
}
PlaybackApiV1 api{sizeof(api),PLAYBACK_API_VERSION,nullptr,openChannel,closeChannel,submit};
int main(int argc,char** argv){
    CHECK(argc==2);
    auto bank=clips::Bank::read(argv[1]);
    auto trial=[&](int tick,Owner owner,std::string_view item,Swing event,float speed,StrikePlayback const& live={}){
        return Access::spear(live,&bank,key,item,owner,tick,event,false,true,speed);
    };
    auto run=[&](int trigger,int visible){
        sent.clear();
        Channel channel;
        CHECK(channel.attach(api));
        state.flags=PLAYBACK_STATE_RECORDING;
        StrikePlayback live;
        Swing event{Player,trigger+90,Action::Swing};
        for(int age=0;age<55;++age){
            state.currentTick=trigger+age;
            int now=int(state.currentTick)+90;
            auto before=Access::capture(live);
            auto fallback=trial(now,Owner::Build,iron,event,1.f,live);
            CHECK(before==Access::capture(live));
            if(age>=visible){
                auto pose=live.update(&bank,key,iron,now,.25f,1.f,{event.tick,false,false,false,true});
                auto p=pose.active ? Access::capture(live) : Packet{};
                channel.capture(state,Player,now,p,iron,"");
            }
            if(fallback.kind==strike)channel.capture(state,Player,now,fallback,iron,"",true);
            channel.publish(api,state);
            if(age<44){
                CHECK(sent.size()==1&&sent[0].value.start==trigger&&sent[0].tick==trigger);
                CHECK(Access::sample(sent[0].value,&bank,age+.25).active);
            }
        }
        CHECK(sent.size()==2 && sent.back().value.kind==idle);
        CHECK(sent.back().tick>=trigger+44&&sent.back().tick<=trigger+49);
        // From the retained 152-byte samples at archive ticks 555 and 675.
        // Validate the wire exactly without storing a player recording.
        Packet prior{};
        prior.start=trigger;
        prior.main=itemKey(iron);
        prior.kind=strike;
        prior.index=6;
        prior.rate=1.9f;
        prior.entrance=.2f/prior.rate;
        for(unsigned j=3;j<prior.bones.size();j+=7)prior.bones[j]=1.f;
        CHECK(sent[0].value==prior);
        channel.detach(&api);
    };
    run(528,27);
    run(675,0);
    run(528,999);
    Swing event{Player,53,Action::Swing};
    for(auto item:{"minecraft:iron_spear","minecraft:golden_spear","minecraft:diamond_spear","minecraft:stone_spear","minecraft:wooden_spear","minecraft:netherite_spear","minecraft:copper_spear"}){
        for(float rate:{.5f,1.f,1.5f,2.f})for(auto owner:{Owner::Standalone,Owner::Build}){
            StrikePlayback actual;
            for(int t=53;t<=153;++t){
                auto a=actual.update(&bank,key,item,t,0.f,rate,{53,false,false,false,true});
                auto p=trial(t,owner,item,event,rate);
                CHECK(p==(a.active?Access::capture(actual):Packet{}));
            }
        }
    }
    for(auto owner:{Owner::Idle,Owner::Combat,Owner::Legacy,Owner::Moves})
        CHECK(trial(53,owner,iron,event,1.f).kind==idle);
    for(auto item:{"minecraft:iron_sword","epicfight:iron_spear","minecraft:trident","foo:spear"})
        CHECK(trial(53,Owner::Build,item,event,1.f).kind==idle);
    for(auto e:{Swing{Player,54,Action::Swing},Swing{Player,53,Action::Mine},Swing{Player+1,53,Action::Swing},Swing{Player,53,Action::Throw},Swing{Player,-1,Action::Swing}})
        CHECK(trial(53,Owner::Build,iron,e,1.f).kind==idle);
    CHECK(Access::spear({},nullptr,key,iron,Owner::Build,53,event,false,true,1.f).kind==idle);
    StrikePlayback previous;
    previous.update(&bank,{Player,0,3,5},"minecraft:iron_sword",45,0.f,1.f,{45});
    auto p=trial(54,Owner::Standalone,iron,event,1.f,previous);
    CHECK(p.kind==strike&&p.start==53&&p.index==6);
    Channel c;
    CHECK(c.attach(api));
    sent.clear();state.currentTick=753;
    c.capture(state,Player,54,{},iron,"");
    c.capture(state,Player,54,p,iron,"",true);
    CHECK(!c.publish(api,state)&&sent.empty());
    c.capture(state,Player,54,p,iron,"",true);
    c.capture(state,Player,54,{},iron,"");
    CHECK(!c.publish(api,state)&&sent.empty());
    c.capture(state,Player,54,p,iron,"");
    CHECK(c.publish(api,state)&&sent.size()==1);
    state.currentTick=754;
    c.capture(state,Player,55,{},iron,"");
    state.currentTick=755;
    c.capture(state,Player,56,p,iron,"",true);
    CHECK(c.publish(api,state)&&sent.size()==2&&sent.back().value.kind==idle);
    state.flags|=PLAYBACK_STATE_RECORDING_PAUSED;
    c.capture(state,Player,56,p,iron,"",true);
    CHECK(!c.publish(api,state)&&sent.size()==2);
    c.detach(&api);
    std::printf("PASS %u checks, both iron spear attacks, 7 materials, 4 speeds, native priority, exclusions and recording pause\n",checks);
}
