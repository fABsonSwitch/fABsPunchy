#include "WaterPlayback.h"
#include "ReactionPlayback.h"
#include "FlightMotion.h"
#include <cstdio>
#include <cstdlib>
#include <limits>
namespace {
using namespace punchy;
using W=WaterPlayback;
using enum W::Phase;
constexpr Selection me{17,1,3,152};
void check(bool x,char const* s) {
    std::printf("%s %s\n",x?"PASS":"FAIL",s);
    if (!x) std::exit(1);
}
bool close(float a,float b) {return std::abs(a-b)<.0001f;}
bool same(glm::mat4 const& a,glm::mat4 const& b) {
    for (int i=0;i<4;++i) if (!(glm::length(a[i]-b[i])<.0001f)) return false;
    return true;
}
void walk(clips::Bank& bank) {
    W w;
    W::Input q;
    auto at=[&](int tick,float partial=0) {return w.update(&bank,me,tick,partial,q);};
    auto run=[&](int a,int b) {for(int i=a;i<b;++i) at(i); return at(b);};
    q.wet=q.shallow=q.support=true;
    auto initial=at(0);
    check(initial.phase==Start && initial.animateMain && !initial.animateOff,"shallow contact starts one arm");
    auto one=run(1,20);
    check(one.phase==Start && close(one.time,1) &&
          same(one.main.arm,Traversal::at(bank.clips.at("new_walk_on_water_start"),1,false).arm),
          "real second start ignores timeline 2.5");
    auto loop=run(21,35);
    check(loop.phase==Loop && close(loop.time,.0417f),"phase preserves .0417s overshoot");
    auto still=run(36,50);
    check(still.phase==Loop && close(loop.time,still.time) && close(still.tuning,0),
          "stationary loop holds, suppresses arm tuning");
    q.offItem=true;
    q.moving=true;
    auto move=run(51,60);
    check(move.animateOff && close(move.time,.5417f) && same(move.off.arm,
          Traversal::at(bank.clips.at("new_walk_on_water_loop"),move.time,true).arm),"moving both hands");
    q.mainBusy=true;
    check(!at(61).animateMain && at(61).animateOff && close(at(61).time,.5917f),
          "busy hand and no duplicate advancement");
    q.mainBusy=false;
    q.support=q.shallow=false;
    check(run(62,81).phase==Loop && run(82,101).phase==Loop && at(102).phase==ToSwim &&
          close(at(104).weight,.5f) && at(106).phase==None,"20 plus 20 grace and .2s swim handoff");
    q.wet=false;
    check(at(107).phase==None,"dry waits for ground support");
    q.drySupport=true;
    auto dry=at(108);
    check(dry.name=="dry_out_right" && close(dry.time,.25f) && close(run(109,128).time,1.35f),
          "offhand dry offset and timeline rate");
    check(run(129,148).phase==Dry && at(149).phase==None,"dry stops at offhand cue");
    w.cancel();
    q={};
    q.wet=q.shallow=q.support=true;
    run(0,38);
    q.wet=q.shallow=false;
    q.drySupport=true;
    check(at(39).phase==End && run(40,59).phase==None,"39 ticks wet plays end without dry");
    w.cancel();
    q.wet=q.shallow=q.leftMain=true;
    run(0,39);
    q.wet=q.shallow=false;
    check(at(40).name=="dry_out_left" && close(at(40).time,0) && run(41,60).animateOff,
          "40 ticks wet dries both hands");
    q.wet=q.shallow=true;
    check(at(61).phase==Start,"wet contact interrupts drying");
    q.mainId="minecraft:fishing_rod";
    check(!at(62).animateMain && at(62).animateOff,"rod masks main arm only");
    q.offId="minecraft:lantern";
    check(at(63).phase==None,"both walk arms suppressed");
    q={};
    q.immersed=q.support=q.wet=true;
    check(at(64).phase==Start,"supported underwater floor");
    q.swimming=true;
    check(at(65).phase==ToSwim,"swimming skips grace");
    check(w.update(&bank,{17,2,0,5},66,0,q).phase==None && !w.update(nullptr,me,67,0,q).animateMain,
          "new dimension and missing bank");
    auto wet=[](int x,int y,int z) {return x==-1 && z==0 && y==3;};
    auto solid=[](int,int y,int) {return y==2;};
    check(W::shallowFeet(-.3f,.3f,-.3f,.3f,2.9f,wet,solid) &&
          !W::shallowFeet(-.3f,.3f,-.3f,.3f,2.9f,[](int,int,int){return true;},solid),
          "negative edges and upper sample with column rejection");
}
void crest(clips::Bank& bank) {
    W::Input w;
    w.touching=true;
    Traversal overlay;
    Traversal::Input q;
    q.forward=1;
    bool steady=true;
    for (int i=0; i<11; ++i) {
        w.wet=i<6 || i==10;
        q.wet=w.wet || w.needsStrokeSupport(true);
        overlay.step(bank,q,1);
        if (i>=5) steady=steady && overlay.current.mode==Traversal::Surface &&
            close(overlay.current.weight[0],1) && close(overlay.current.weight[1],1);
    }
    check(steady,"deep contact maintains both strokes through a four-tick crest");
    check(!w.needsStrokeSupport(true),"native wet already checked");
    w.wet=false;
    q.support=true;
    check(w.needsStrokeSupport(true) && Traversal::select(q)==Traversal::None,
          "floor support still vetoes surface swimming");
    check(!w.needsStrokeSupport(false),"disabled swim skips contact fallback");
    w.shallow=true;
    check(!w.needsStrokeSupport(true),"shallow contact stays with wading");
    w.shallow=false;
    w.immersed=true;
    check(!w.needsStrokeSupport(true),"immersed state retains the dive route");
    w.immersed=w.touching=false;
    q.support=false;
    q.wet=w.needsStrokeSupport(true);
    for (int i=0;i<6;++i) overlay.step(bank,q,1);
    check(overlay.current.mode==Traversal::None,"leaving water releases both arms");
}
void edges(clips::Bank& bank) {
    auto floor=[](int,int y,int){return y==2;};
    auto dry=[](int,int,int){return false;};
    auto dryFloor=W::probeFeet(-.3f,.3f,-.3f,.3f,3,4.8f,true,dry,floor);
    check(dryFloor.drySupport && !dryFloor.touching && !dryFloor.shallow,"dry footprint with solid support");
    auto absent=W::probeFeet(-.3f,.3f,-.3f,.3f,3,4.8f,true,dry,dry);
    check(!absent.drySupport,"a dry but unsupported footprint is not ground");
    for(int x:{-1,0})for(int z:{-1,0}) {
        auto corner=[=](int i,int j,int k){return x==i && j==2 && z==k;};
        auto mixed=W::probeFeet(-.3f,.3f,-.3f,.3f,3,4.8f,true,corner,floor);
        check(!mixed.drySupport && !mixed.touching,"wet support vetoes dry ground in any corner");
    }
    int reads{};
    auto edge=[&](int,int y,int){++reads;return y==4;};
    auto touch=W::probeFeet(.2f,.8f,.2f,.8f,3.6f,5.4f,false,edge,floor);
    check(touch.touching && !touch.shallow && reads==2,"fourth wet height does not start wading");
    reads=0;
    auto shortBox=W::probeFeet(.2f,.8f,.2f,.8f,3.6f,3.97f,false,edge,floor);
    check(!shortBox.touching && reads==1,"cap at box top and deduplicate repeated dry cells");
    auto stream=[](int,int y,int){return y==3;};
    auto shallow=W::probeFeet(.2f,.8f,.2f,.8f,3,4.8f,true,stream,floor);
    check(shallow.touching && shallow.shallow && !shallow.drySupport,"foot-level water and dry floor");
    W state;
    W::Input in;
    in.touching=true;
    auto frame=[&](int tick){return state.update(&bank,me,tick,0,in);};
    for(int i=0;i<39;++i)frame(i);
    check(!state.needsDrySupport(),"39 ticks of edge contact");
    frame(39);
    check(state.needsDrySupport(),"40 ticks of edge contact arm dry-out");
    in.touching=false;
    check(frame(40).phase==W::Phase::None && state.needsDrySupport(),"wait at a wet landing edge");
    in.drySupport=true;
    check(frame(41).phase==W::Phase::Dry && !state.needsDrySupport(),"dry out over the first dry support");
    in.touching=true;
    check(frame(42).phase!=W::Phase::Dry,"water re-entry cancels drying");
}

void falling(clips::Bank& bank) {
    W w;
    W::Input q;
    q.vertical=-.08f;
    q.fallDistance=.5f;
    q.waterBelow=4.5f;
    check(!W::canFall(q),"minimum descent and peak fall are exclusive");
    q.vertical=-.15f;
    q.fallDistance=3.5f;
    q.waterBelow=1.4999f;
    check(!W::canFall(q),"minimum water distance");
    q.waterBelow=1.5f;
    check(W::canFall(q) && close(W::fallBlend(q),.2f),"5 blocks total, near fall blend floor");
    q.waterBelow=120;
    check(close(W::fallBlend(q),.64f),"far fall blend ceiling");
    auto at=[&](int tick) {return w.update(&bank,me,tick,0,q);};
    check(at(0).phase==Fall && close(at(1).weight,.05f/.64f),"actual falling_in_water entry");
    q.waterBelow=-1;
    q.offBusy=true;
    W::Pose p;
    for(int i=2;i<=101;++i) p=at(i);
    check(p.phase==Fall && close(p.time,.0399f) && !p.animateOff && p.animateMain,
          "committed fall loops while descending without repeated ray");
    q.wet=true;
    check(at(102).phase==ToSwim && at(106).phase==None,"contact yields to existing stroke");
    q.wet=false;
    q.gliding=true;
    q.waterBelow=8;
    check(!W::canFall(q),"no water fall while gliding");
}
void sinking() {
    W::Sink sink;
    W::Input q;
    q.immersed=q.wet=true;
    sink.step(q,1.125f);
    check(close(sink.blend,.5f),"submerged idle enters linearly without requiring downward velocity");
    sink.step(q,1.125f);
    for (bool left:{false,true}) {
        float side=left?-1.f:1.f;
        auto pose=glm::rotate(glm::mat4{1},glm::radians(-20.f*side),{0,1,0});
        pose=glm::rotate(pose,-.09f,{1,0,0});
        pose=glm::rotate(pose,.03f*side,{0,0,1});
        pose=glm::translate(pose,{-.6f*side,4.6400003f,-3.168f});
        check(same(sink.travel(left)*armFrame(left),armFrame(left)*pose),
              "idle sink mirrors Java shoulder axes at full weight");
    }
    q.jump=true;
    sink.step(q,.13f);
    check(close(sink.blend,.5f),"held jump exits idle over 0.26 seconds");
    sink.step(q,.13f);
    check(same(sink.travel(false),glm::mat4{1}),"released sink leaves the wrist neutral");
    q.jump=false;
    for (auto field:{&W::Input::support,&W::Input::grounded,&W::Input::swimming,&W::Input::moving,
                     &W::Input::flying,&W::Input::gliding,&W::Input::riding}) {
        q.*field=true;
        sink.step(q,.1f);
        check(!sink.blend,"ground, movement, flight and mounts cannot start submerged idle");
        q.*field=false;
    }
    q.immersed=false;
    sink.step(q,1);
    q.immersed=true;
    sink.step(q,std::numeric_limits<float>::quiet_NaN());
    check(!sink.blend,"surface water and invalid time never accumulate idle weight");
}
void flight() {
    FlightMotion f;
    FlightMotion::Input q{.55f,true};
    check(close(f.target(q),0),"elytra speed threshold");
    q.speed=1.75f;
    f.step(.052f,q);
    check(close(f.blend,.1f),"flight entry follows .52s coefficient");
    f.step(.52f,q);
    auto l=f.local(0,q,true),r=f.local(0,q,false);
    check(close(f.blend,1) && close(l[3].y,5.8f) && close(l[3].x,-r[3].x) &&
          close(l[2].x,std::sin(glm::radians(35.f))) &&
          same(f.travel(0,q,true)*armFrame(true),armFrame(true)*l),"mirrored shoulders at full speed");
    q.wet=true;
    f.step(.12f,q);
    check(close(f.blend,.5f),"water blends over .24s");
    q.wet=false;
    q.gliding=false;
    f.step(.24f,q);
    check(same(f.travel(0,q,false),glm::mat4{1}),"non-glide returns identity");
}
void reactionSpeed(clips::Bank& bank) {
    // Java uses the current speed for the next tick and keeps authored
    // offhand offsets in seconds. Camera resampling cannot advance time.
    for (bool waking : {false,true}) for (bool off : {false,true}) {
        for (float speed : {.1f,.5f,2.75f,5.5f,7.f,11.f,std::numeric_limits<float>::quiet_NaN()}) {
            float rate=std::isfinite(speed)?std::clamp(speed,.5f,7.f)/5.5f:1.f;
            float offset=off?(waking?.1667f:.2083f):0.f;
            float stop=off?(waking?1.9167f:3.1667f):(waking?2.25f:3.5f);
            ReactionPlayback r;
            ReactionPlayback::Input q;
            q.animationSpeed=speed;
            q.offItem=off;
            q.sleeping=waking;
            q.onFire=!waking;
            r.tick(me,10,q);
            q.sleeping=q.onFire=false;
            bool ok=true;
            for (int age=0;age<850;++age) {
                int now=11+age;
                r.tick(me,now,q);
                float time=offset+(float(age)+.25f)*rate*.05f;
                auto p=r.sample(&bank,now,.25f,q);
                r.tick(me,now,q);
                auto again=r.sample(&bank,now,.25f,q);
                ok&=p.active==(time<stop) && p.active==again.active &&
                    (!p.active || (p.name==(waking?"wake_up":"put_out_fire") && close(p.time,time)
                                    && close(p.time,again.time)));
            }
            if (!ok) check(false,"reaction timeline, user rate, clamp, duplicate frames and end");
        }
    }
    check(true,"reaction timeline, user rate, clamp, duplicate frames and end");
    ReactionPlayback r;
    ReactionPlayback::Input q;
    q.sleeping=true;
    r.tick(me,20,q);
    q.sleeping=false;
    r.tick(me,21,q);
    q.animationSpeed=2.75f;
    r.tick(me,31,q);
    auto start=r.sample(&bank,31,0,q);
    r.tick(me,41,q);
    auto later=r.sample(&bank,41,.5f,q);
    check(close(start.time,.5f) && close(later.time,.7625f),"speed change preserves elapsed reaction time");
}
void reactions(clips::Bank& bank) {
    ReactionPlayback r;
    ReactionPlayback::Input q;
    auto at=[&](int tick) {r.tick(me,tick,q);return r.sample(&bank,tick,0,q);};
    q.onFire=true;
    check(!at(0).active,"on fire does not play put out");
    q.equip=true;
    q.onFire=false;
    at(1);
    q.equip=false;
    q.offItem=true;
    auto fire=at(2);
    check(fire.name=="put_out_fire" && close(fire.time,.2083f) && fire.main.itemVisible &&
          at(61).active && !at(62).active,"extinguish edge, deferred equip and offhand window");
    q.sleeping=true;
    r.tick(me,63,q);
    q.sleeping=false;
    auto wake=at(64);
    check(wake.name=="wake_up" && close(wake.time,.1667f) && wake.main.itemVisible &&
          wake.off.itemVisible && !at(99).active,"wake keeps both items and obeys offhand end");
    for (auto name:{"wake_up","throw_item"}) for (auto grip:{clips::LeftGrip,clips::RightGrip}) {
        auto const& scale=bank.clips.at(name).tracks[grip].scale;
        check(curve::sampleValidated(scale,.5f,glm::vec3{1})==glm::vec3{1},
              "scalar zero does not collapse a legacy grip");
    }
    auto const& spear=bank.clips.at("hand_in_spear").tracks[clips::RightGrip].scale;
    check(!spear.empty() && curve::sampleValidated(spear,0,glm::vec3{1})==glm::vec3{0},
          "keyed zero still hides the spear");
    q.sleeping=true;
    r.tick(me,100,q);
    q.sleeping=false;
    q.primaryBusy=true;
    at(101);
    q.primaryBusy=false;
    check(!at(102).active,"no delayed wake over primary");
}
}
int main(int argc,char** argv) {
    if (argc!=2) return 2;
    auto bank=punchy::clips::Bank::read(argv[1]);
    walk(bank);
    edges(bank);
    crest(bank);
    falling(bank);
    sinking();
    flight();
    reactions(bank);
    reactionSpeed(bank);
}
