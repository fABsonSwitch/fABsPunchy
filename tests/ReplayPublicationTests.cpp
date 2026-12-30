#include "ReplayMotion.h"
#include <cstdio>
#include <cstdlib>
#include <vector>

namespace {
using namespace punchy;
using namespace punchy::motion_stream;
using Label=std::string_view;
constexpr auto Sword="minecraft:diamond_sword";
constexpr Id Player=1;
constexpr Id Next=4611686018427387905;
static unsigned checks{};
#define CHECK(x) do { ++checks; if(!(x)) { std::fprintf(stderr,"FAIL line %d: %s\n",__LINE__,#x); std::exit(1); } } while(false)
struct Record {Id actor,tick; Packet value;};
std::vector<Record> sent;
PlaybackState state{};
PlaybackChannelDesc config{};
bool reject{};
std::uint32_t openChannel(PlaybackChannelDesc const* d){
    CHECK(d && d->kind==PLAYBACK_CHANNEL_STATE && d->onReset && d->onRecord);
    config=*d;
    return 29;
}
void closeChannel(std::uint32_t token){CHECK(token==29);config={};}
bool submit(std::uint32_t token,Id actor,void const* source,std::uint32_t n){
    CHECK(actor && token==29 && n==sizeof(Packet) && source);
    if(reject)return false;
    sent.push_back({actor,state.currentTick,{}});
    std::memcpy(&sent.back().value,source,n);
    CHECK(sent.back().value.valid(state.currentTick));
    return true;
}
bool readState(PlaybackState* p){*p=state;return true;}
PlaybackApiV1 api{sizeof(api),PLAYBACK_API_VERSION,readState,openChannel,closeChannel,submit};

void examine(Packet action,Label main) {
    Channel channel;
    sent.clear();
    CHECK(channel.attach(api));
    state={};
    state.flags=PLAYBACK_STATE_RECORDING;
    auto pump=[&]{return channel.publish(api,state);};
    auto capture=[&](Packet p,Id who=Player){
        channel.capture(state,who,int(state.currentTick)+90,p,main,"");
    };
    auto pause=[&]{
        state.flags=PLAYBACK_STATE_RECORDING|PLAYBACK_STATE_RECORDING_PAUSED;
        capture({});
        CHECK(!pump()&&!pump());
    };
    auto resume=[&]{state.flags=PLAYBACK_STATE_RECORDING;};
    for(int t=0;t<10;++t){
        state.currentTick=t;
        capture({});CHECK(!pump());
    }
    CHECK(sent.empty());
    capture(action);
    CHECK(pump()&&sent.size()==1&&sent.back().value.kind==action.kind);
    for(int t=10;t<=15;++t){
        state.currentTick=t;
        capture(action);capture(action);
        CHECK(!pump()&&sent.size()==1);
    }
    // Resume with a still-active action. The retained value remains valid.
    pause();resume();capture(action);CHECK(!pump());
    CHECK(sent.size()==1);
    // Enter the pause with a pending frame that was never written.
    capture(action);
    pause();resume();
    CHECK(pump()&&sent.size()==2&&sent.back().value.kind==idle);
    CHECK(!pump());
    capture({});CHECK(!pump());
    capture(action);CHECK(pump());
    pause();resume();capture({});CHECK(pump()&&sent.size()==4&&sent.back().value.kind==idle);
    // A camera cut or renderer handoff can cut the stream before the
    // next hand render. One explicit cancellation follows the grace period.
    capture(action);CHECK(pump());
    for(int step=1;step<=6;++step){
        ++state.currentTick;
        CHECK(pump()==(step==4));
    }
    CHECK(sent.size()==6 && sent.back().value.kind==idle);
    // Old or future observations must never be emitted after a seek.
    capture(action);state.currentTick+=4;CHECK(!pump());
    capture(action);--state.currentTick;CHECK(!pump());
    // A failed cancellation must leave the prior state retryable.
    capture(action);CHECK(pump());
    reject=true;
    capture({});CHECK(!pump());
    reject=false;
    capture({});CHECK(pump()&&sent.back().value.kind==idle);
    // A second actor cannot inherit the old actor's retained state.
    capture(action);CHECK(pump());
    auto prior=sent.size();
    capture(action,Next);CHECK(pump()&&sent.size()==prior+2);
    CHECK(sent[prior].actor==Player&&sent[prior].value.kind==idle);
    CHECK(sent.back().actor==Next&&sent.back().value.kind==action.kind);
    capture({},Player);CHECK(pump());
    CHECK(sent.back().actor==Next&&sent.back().value.kind==idle);
    // No sample crosses an ordinary stop, playback, or a fresh start.
    capture(action);
    state.flags=PLAYBACK_STATE_REPLAY_ACTIVE;
    CHECK(!pump());
    resume();CHECK(!pump());
    capture(action);CHECK(pump());
    state.flags=0;CHECK(!pump());
    state.currentTick=0;resume();capture({});CHECK(!pump());
    channel.detach(&api);
    CHECK(!pump());
}
} // namespace
int main(){
    using namespace punchy;
    using namespace punchy::motion_stream;
    auto inspect=Access::capture(Inspection{1,90,InspectStyle::General,false},1.f);
    examine(inspect,Sword);
    Packet swing{};
    swing.kind=strike;swing.start=90;swing.rate=1.f;
    for(unsigned i=3;i<swing.bones.size();i+=7)swing.bones[i]=1.f;
    examine(swing,Sword);
    std::printf("PASS %u publish lifecycle assertions, idle deduplication, recording pause, camera gaps, actor changes, restart and write refusal\n",checks);
}
