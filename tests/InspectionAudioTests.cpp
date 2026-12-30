#include "InspectionAudio.h"
#include <cassert>
#include <cstdio>
#include <limits>
#include <string>
#include <vector>

namespace {
using namespace punchy;
using List=std::vector<std::string>;
List const sword{"firstspinv2","spin2","move3","sword_attack2","lastspinv2"};
List const pick{"move1","move2","move4","move32","hitrockv2","move32","hitrockv2","move32","hitrockv2","diamond","move1","move4","move4"};
void expect(InspectionAudio::Batch const& batch,List& events,float volume) {
    batch.dispatch([&](char const* name,float gain,float pitch) {
        assert(gain==volume&&pitch==1.f);
        constexpr std::string_view prefix="fabs_punchy.inspect.";
        assert(std::string_view{name}.starts_with(prefix));
        events.emplace_back(name+prefix.size());
    });
}
void play(clips::Bank const& bank,InspectStyle style,bool left,float rate,int framesPerTick) {
    InspectionAudio audio;
    Inspection action{1,40,style,left};
    auto const& clip=bank.clips.at(std::string(action.clipName()));
    List events;
    for(int i=0;i<3000*framesPerTick;++i) {
        auto sub=float(i%framesPerTick)/float(framesPerTick);
        Frame frame{40+i/framesPerTick,sub};
        float u=action.progress(frame,rate);
        expect(audio.sample(action,&clip,u,.5f),events,.125f);
        assert(!audio.sample(action,&clip,u,.5f).count);
        if(u==1.f)break;
    }
    assert(events==(style==InspectStyle::General?sword:pick));
    assert(!audio.sample(action,&clip,.1f,1.f).count);
    assert(!audio.sample(action,&clip,1.f,1.f).count);
    ++action.start;
    events.clear();
    expect(audio.sample(action,&clip,1.f,1.f),events,.25f);
    assert(events==(style==InspectStyle::General?sword:pick));
}
void cancellation() {
    ClipVoices voices,other;
    int engine{},world{},changed{};
    Inspection pickCue{12,10,InspectStyle::Pickaxe,false};
    auto current=ClipVoices::inspection(pickCue,1);
    auto next=current;
    next.left=true;
    std::vector<std::uint64_t> stopped;
    auto stop=[&](void const* previous,std::uint64_t id) {
        if(previous==&engine)stopped.push_back(id);
    };
    for(auto h:{0u,42u,43u,43u})voices.retain(&engine,&world,current,h);
    other.retain(&engine,&world,current,44);
    voices.reconcile(&world,143.,current,stop);
    assert(stopped.empty());
    voices.reconcile(&world,145.,next,stop);
    voices.reconcile(&world,145.,next,stop);
    assert((stopped==std::vector<std::uint64_t>{42,43}));
    other.reconcile(&world,146.,{},stop);
    assert(stopped.back()==44);
    stopped.clear();
    voices.retain(&engine,&world,current,45);
    voices.reconcile(&world,current.end,{},stop);
    voices.retain(&engine,&world,current,46);
    voices.reconcile(&changed,147.,{},stop);
    voices.retain(&changed,&world,current,47);
    voices.reconcile(&world,147.,{},stop);
    voices.retain(&engine,&world,current,48);
    voices.reconcile(&world,0.,{},stop);
    assert(stopped.empty());
    ClipVoices::Playback bow{12,50,InspectStyle::None,false,0,114.44};
    voices.retain(&engine,&world,bow,51);
    voices.reconcile(&world,73.,bow,stop);
    assert(stopped.empty());
    voices.reconcile(&world,74.,{},stop);
    assert(stopped.size()==1&&stopped.front()==51);
    pickCue.replayProgress=.5f;
    assert(!ClipVoices::inspection(pickCue,1).actor);
    std::puts("PASS interrupted inspection and bow handles, hand change, natural finish, replay, slots and backend isolation");
}

void edges(clips::Bank const& bank) {
    auto const& clip=bank.clips.at("new_inspect_pickaxe_right");
    auto const& other=bank.clips.at("new_inspect_right");
    Inspection p{8,1,InspectStyle::Pickaxe,false};
    InspectionAudio audio,second;
    assert(audio.sample(p,&clip,0,1).count==1);
    assert(second.sample(p,&clip,0,1).count==1);
    assert(!audio.sample(p,&clip,.5f,0).count);
    List events;
    expect(audio.sample(p,&clip,1.f,1.f),events,.25f);
    assert((events==List{"move32","hitrockv2","diamond","move1","move4","move4"}));
    assert(!audio.sample({},nullptr,0,1).count);
    assert(audio.sample(p,&clip,0,1).count==1);
    p.offhand=true;
    assert(audio.sample(p,&clip,0,1).count==1);
    ++p.actor;
    assert(audio.sample(p,&clip,0,1).count==1);
    p.style=InspectStyle::General;
    assert(!audio.sample(p,&other,0,1).count);
    assert(audio.sample(p,&other,.125f/other.length,1).count==1);
    assert(audio.sample(p,&other,1.f,1).count==4);
    for(auto quiet:{-1.f,0.f,.001f,std::numeric_limits<float>::quiet_NaN()}) {
        ++p.start;
        assert(!audio.sample(p,&other,1,quiet).count);
        assert(!audio.sample(p,&other,1,1).count);
    }
    for(auto style:{InspectStyle::Rework,InspectStyle::Classic,InspectStyle::Horn,InspectStyle::GoldenDandelion}) {
        p.style=style;
        assert(!audio.sample(p,&clip,1,1).count);
    }
    p.style=InspectStyle::General;
    auto copy=other;
    copy.cues.insert(copy.cues.begin(),{0,clips::Cue::Sound,"unrelated"});
    copy.cues.insert(copy.cues.begin(),{0,clips::Cue::Timeline,"diamond"});
    events.clear();
    expect(audio.sample(p,&copy,1,2),events,.25f);
    assert(events==sword);
    copy.renderable=false;
    assert(!audio.sample(p,&copy,1,1).count);
    assert(!audio.sample(p,nullptr,1,1).count);
}
}
int main(int argc,char** argv) {
    if(argc!=2)return 2;
    auto bank=clips::Bank::read(argv[1]);
    for(float rate:{.1f,1.f,2.f}) for(bool left:{false,true})
        for(auto style:{InspectStyle::General,InspectStyle::Pickaxe}) for(int fps:{1,3,7})
            play(bank,style,left,rate,fps);
    edges(bank);
    cancellation();
    std::puts("PASS 36 inspection timelines, zero and duplicate frames, restart, rewind, cancellation, mute, volume and channel filters");
}
