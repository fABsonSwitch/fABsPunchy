#include "Mobility.h"
#include <cstdio>
#include <cstdlib>
#include <limits>

namespace {
using namespace punchy;
void check(bool ok,char const* label) {
    std::printf("%s %s\n",ok?"PASS":"FAIL",label);
    if (!ok) std::exit(1);
}
bool close(float a,float b) {return std::abs(a-b)<.0001f;}
bool same(glm::mat4 const& a,glm::mat4 const& b) {
    for (int i=0;i<4;++i) if (!(glm::length(a[i]-b[i])<.0001f)) return false;
    return true;
}
void glideLanding(clips::Bank const& bank) {
    Mobility m;
    Mobility::Input in;
    auto& f=in.flight;
    auto frame=[&](int tick,float partial=.301f) {
        Traversal::Layer arms[2]{};
        m.update(&bank,{3,0,1,28},-1,tick,partial,in,arms,{});
        return arms[1];
    };
    f.gliding=f.wings=true;
    f.speed=2.598f;
    f.vertical=-2.598f;
    auto air=frame(5000);
    auto gliding=m;
    f.grounded=true;
    f.speed=f.vertical=0;
    auto contact=in;
    check(air.weight==1 && frame(5001).weight==1 && m.flight.landing<0 &&
          same(frame(5001,.95f).hand.arm,air.hand.arm),
          "grounded elytra contact holds the last support pose for one trailing glide tick");
    auto pending=m;
    f.gliding=false;
    f.speed=.078f;
    f.vertical=-.078f;
    auto first=frame(5002);
    check(first.weight==1 && same(first.hand.arm,air.hand.arm) && m.flight.landing>=0 &&
          same(frame(5002).hand.arm,first.hand.arm) && !same(frame(5003).hand.arm,first.hand.arm) &&
          frame(5004).weight==1 && !frame(5005).weight && !frame(5006).weight,
          "after glide clears, a single hand_out completes from the held support pose");
    m=pending;
    in=contact;
    check(!frame(5002).weight && !m.flight.bare,"a stuck glide bit cannot keep a grounded hand alive");
    m=gliding;
    f.vertical=f.speed=1.978f;
    check(!frame(5001).weight && !m.flight.bare,"upward bounce skips the landing hold");
    m=pending;
    f.grounded=f.gliding=false;
    check(!frame(5002).weight && !m.flight.bare,"leaving the ground cancels a pending landing");
    m=pending;
    f.gliding=true;
    check(frame(5002).weight==1 && m.flight.landing<0,"resuming a real glide restores flight support");
    for (int i=0;i<9;++i) {
        for (int stage=0;stage<2;++stage) {
            m=stage ? pending : gliding;
            in=contact;
            f.gliding=!stage;
            switch (i) {
            case 0: f.wet=true; break;
            case 1: f.swimming=true; break;
            case 2: f.flying=true; break;
            case 3: f.wings=false; break;
            case 4: f.offChanging=true; break;
            case 5: in.water.offBusy=true; break;
            case 6: in.water.offItem=true; break;
            case 7: f.vertical=std::numeric_limits<float>::quiet_NaN(); break;
            case 8: f.vertical=.42f; break;
            }
            frame(5001+stage);
            if (m.flight.bare || m.flight.landing>=0 || m.flight.support.valid)
                check(false,"a blocked landing retained flight support");
        }
    }
    check(true,"water, swimming, flight, removed wings, busy hands and upward motion cancel either stage");
}
void flightSupport(clips::Bank& bank) {
    int samples{};
    for (unsigned bits=0;bits<256;++bits) {
        for (float speed:{.549f,.55f,.551f,1.15f,1.75f,2.f}) {
            FlightMotion::Input f;
            f.gliding=bool(bits&1);
            f.flying=bool(bits&2);
            f.grounded=bool(bits&4);
            f.wet=bool(bits&8);
            f.swimming=bool(bits&16);
            f.swimTrack=bool(bits&32);
            f.suppressWalkSway=bool(bits&64);
            f.disabled=bool(bits&128);
            f.speed=speed;
            f.wings=true;
            bool eligible=(bits&~2u)==1;
            float lift=eligible ? std::clamp((speed-.55f)/1.2f,0.f,1.f) : 0;
            FlightMotion state;
            auto hand=state.emptyArm(bank,1,.5f,f,false,false);
            if (!close(FlightMotion::target(f),lift) || bool(hand)!=(eligible && speed>=.55f)) std::exit(1);
            ++samples;
        }
    }
    check(samples==1536,"real glide, creative flight, speed, perspective ownership and wet gates");
    Mobility m;
    Mobility::Input in;
    Selection key{3,0,1,28};
    in.dt=.025f;
    auto& f=in.flight;
    {
        Mobility glide;
        Mobility::Input air;
        air.flight.gliding=true;
        air.flight.speed=1.75f;
        Traversal::Layer arms[2]{};
        for (auto weight:{.001f,.1f,.25f,.5f}) {
            glide.last=0;
            glide.previous=key;
            glide.from.glide=glide.to.glide=weight;
            auto p=glide.update(&bank,key,-1,0,.5f,air,arms,{});
            auto expected=weight<=.001f ? 1.f : weight==.1f ? .53242491f : weight==.25f ? .0974592f : 0.f;
            check(close(p.tuning[0],expected) && close(p.tuning[1],expected),
                  "both arm offsets follow the Java flight pose easing");
        }
    }
    auto frame=[&](int tick,float partial=0.f) {
        Traversal::Layer arms[2]{};
        m.update(&bank,key,-1,tick,partial,in,arms,{});
        return arms[1];
    };
    f.gliding=f.wings=true;
    f.speed=.549f;
    check(!frame(1).weight,"slow glide does not reveal an empty hand");
    f.speed=.55f;
    check(frame(2).weight==1,"show empty support at the inclusive elytra threshold");
    f.speed=1.75f;
    for(int t=3;t<35;++t) frame(t);
    auto full=frame(35);
    check(same(full.hand.arm,m.flight.travel(35,f,true)) &&
          same(full.hand.arm,frame(35).hand.arm),"left-hand flight transform and repeated frame");
    f.speed=.2f;
    f.gliding=false;
    auto slow=frame(36);
    check(slow.weight==1,"slowdown after glide keeps support while wearing wings");
    f.grounded=true;
    auto landing=frame(37);
    check(landing.weight==1 && same(landing.hand.arm,slow.hand.arm) &&
          same(frame(37).hand.arm,slow.hand.arm),"landing starts at last visible hand");
    auto lower=frame(38);
    check(lower.weight==1 && !same(lower.hand.arm,landing.hand.arm) &&
          frame(39,.8f).weight==1 && !frame(39,.9f).weight && !frame(40).weight,
          "authored hand_out closes only once at clip length minus .05 seconds");
    f.grounded=false;
    f.flying=true;
    f.speed=2.f;
    check(!frame(41).weight,"creative flight alone does not reveal support");
    f.flying=false;
    f.gliding=true;
    frame(42);
    f.wings=f.gliding=false;
    check(!frame(43).weight,"removing wings clears the latch");
    f.wings=f.gliding=true;
    frame(44);
    in.water.offItem=true;
    auto held=frame(45);
    check(!m.flight.bare && held.weight && same(held.hand.item,held.hand.arm),
          "an occupied hand continues on the ordinary held flight path");
    in.water.offItem=false;
    f.offChanging=true;
    check(!frame(46).weight,"offhand equip transition owns its arm");
    f.offChanging=false;
    in.water.offBusy=true;
    check(!frame(47).weight,"a busy offhand is never overwritten");
    in.water.offBusy=false;
    f.wet=true;
    check(!frame(48).weight,"do not replace a water stroke");
    f.wet=false;
    in.ride.vehicle=42;
    check(!frame(49).weight,"riding prevents stale flight support");
    in.ride.vehicle=0;
    frame(50);
    key.actor++;
    f.gliding=false;
    check(!frame(51).weight,"no flight hand across player changes");
    f.gliding=true;
    frame(52);
    auto clip=bank.clips.extract("hand_out");
    f.gliding=false;
    f.grounded=true;
    check(!frame(53).weight && !m.flight.bare,"missing landing clip falls back safely");
    bank.clips.insert(std::move(clip));
}

void lantern() {
    using L=LanternMotion;
    for (bool left:{false,true}) {
        auto const& bind=armFrame(left);
        auto arm=glm::mat4{1};
        auto item=arm;
        L::apply(arm,item,{},left);
        auto tuned=arm*bind;
        float sign=left?-1.f:1.f;
        auto expected=glm::translate(glm::mat4{1},glm::vec3{0,.14396882f,.100000024f})*bind;
        expected=glm::rotate(expected,glm::radians(-23.463028f),{1,0,0});
        expected=glm::rotate(expected,glm::radians(-99.80545f*sign),{0,1,0});
        expected=glm::rotate(expected,glm::radians(-sign),{0,0,1});
        check(same(tuned,expected) && same(arm,item),left?"left profile once":"right profile once");
        auto turned=L::swing(item,{31.f,-17.f},left);
        auto hook=glm::vec4(L::hook(left),1);
        check(!same(turned,item) && glm::length(item*hook-turned*hook)<1.e-5f,
              left?"left lantern hangs at fixed hook":"right lantern hangs at fixed hook");
        check(same(L::arm(arm,left,0),arm),"tuning can be suppressed independently");
    }
    L spring;
    L::Input q;
    q.yaw=179;
    q.pitch=80;
    q.grounded=true;
    check(close(spring.sample(0,0,.016f,q).x,55),"initial gravity constrained to 55 degrees");
    q.yaw=-179;
    q.pitch=0;
    auto swing=spring.sample(1,.75f,.016f,q);
    check(swing.z>0 && swing.z<.15f && close(swing.z,spring.sample(1,.75f,.032f,q).z),
          "camera wrap and duplicate frame");
    q.grounded=false;
    q.vertical=.4f;
    auto jump=spring.sample(2,1,.016f,q);
    check(jump.x<swing.x,"jump counter-rotation");
    q.grounded=true;
    q.vertical=0;
    for (int i=3;i<302;++i) spring.sample(i,1,.03f,q);
    check(close(spring.angle.x,0) && close(spring.angle.z,0),"settles after landing");
    bool bounded=true;
    for (int i=302;i<1900;++i) {
        q.yaw+=i%2==0 ? -71.f:53.f;
        q.pitch=90.f*std::sin(float(i));
        q.forward=float(i%5)*.15f;
        q.lateral=std::cos(.37f*i);
        q.walkSpeed=.8f;
        q.walkPhase=.65f*i;
        q.vertical=.75f*std::sin(.125f*i);
        auto a=spring.sample(i,.5f,.016f,q);
        bounded&=std::abs(a.x)<=55 && std::abs(a.z)<=55;
    }
    check(bounded,"1598 motion samples remain within physical stops");
    q.pitch=std::numeric_limits<float>::quiet_NaN();
    spring.sample(1900,1,.016f,q);
    check(!spring.initialized,"nonfinite input discards spring state");
}
void mountedActions(clips::Bank const& bank) {
    constexpr Selection key{3,0,2,411};
    using K=RidePlayback::Kind;
    for (auto kind:{K::Horse,K::Boat}) for (bool off:{false,true}) {
        Mobility state;
        Mobility::Input input;
        input.water.riding=true;
        input.water.mainBusy=input.water.offBusy=true;
        input.ride={kind,33};
        input.ride.forward=1;
        input.ride.claim(off);
        Traversal::Layer arms[2]{};
        auto frame=[&](int tick) {
            arms[0]=arms[1]={};
            return state.update(&bank,key,-1,tick,.5f,input,arms,{});
        };
        for (int t=0;t<38;++t) frame(t);
        auto pose=frame(38);
        check(!pose.mountedPartner[off] && !arms[off].weight &&
              pose.mountedPartner[!off] && arms[!off].weight==1 &&
              !same(arms[!off].hand.arm,glm::mat4{1}) &&
              same(arms[!off].hand.arm,arms[!off].hand.item),
              "one-handed actions preserve the other wrist and grip on mounts");
        input.ride.claim(off,true);
        pose=frame(39);
        check(!arms[0].weight && !arms[1].weight && !pose.mountedPartner[0] &&
              !pose.mountedPartner[1] && !pose.hideOff && !pose.offDrop,
              "two-handed clips retain both arms without hiding a stack");
        input.ride={K::None,33};
        pose=frame(40);
        check(!pose.mountedPartner[0] && !pose.mountedPartner[1] &&
              !arms[0].weight && !arms[1].weight,"passenger seat never supplies a driver pose");
        input.ride={kind,35};
        input.water.mainBusy=input.water.offBusy=false;
        pose=frame(41);
        check(!pose.mountedPartner[0] && !pose.mountedPartner[1] &&
              arms[0].weight==1 && arms[1].weight==1,"return to ordinary mounted pose after use");
    }
}
void submerged(clips::Bank const& bank) {
    Selection key{7,0,1,411};
    Mobility state;
    Mobility::Input q;
    q.water.wet=q.water.immersed=q.swimEnabled=true;
    q.dt=.025f;
    Traversal::Layer arms[2]{};
    auto frame=[&](int tick,float partial=0.f) {
        arms[0]=arms[1]={};
        state.update(&bank,key,-1,tick,partial,q,arms,{});
    };
    for(int i=0;i<=90;++i) frame(i/2,.5f*(i%2));
    check(close(state.sink.blend,1) && arms[0].weight==1 && !arms[1].weight &&
          same(arms[0].hand.arm,arms[0].hand.item),"idle reaches both wrist and item without exposing another hand");
    q.water.offItem=true;
    q.water.mainBusy=true;
    frame(45);
    check(!arms[0].weight && arms[1].weight==1 && same(arms[1].hand.arm,state.sink.travel(true)),
          "busy hand keeps priority over sinking while the other holds a stack");
    q.water.mainBusy=false;
    q.water.jump=true;
    frame(46,.5f);
    float afterJump=state.sink.blend;
    frame(46,.5f);
    check(close(state.sink.blend,afterJump) && afterJump<1,"repeated render cannot accelerate the sink exit");
    q.water.jump=false;
    q.swimEnabled=false;
    frame(47);
    check(!state.sink.blend && !arms[0].weight && !arms[1].weight,"disabling swim removes the idle sink");
    q.swimEnabled=true;
    frame(48);
    q.ride.vehicle=17;
    frame(49);
    check(!state.sink.blend && !arms[0].weight,"passenger seat clears the submerged pose");
}
void clocks(clips::Bank const& bank) {
    Selection key{8,0,3,411};
    Mobility slow,fast;
    Mobility::Input q;
    q.swimEnabled=true;
    q.flight.gliding=true;
    q.flight.speed=1.75f;
    auto sample=[&](Mobility& state,int tick,float partial,float dt) {
        q.dt=dt;
        Traversal::Layer arms[2]{};
        state.update(&bank,key,-1,tick,partial,q,arms,{});
        return arms[0].hand.arm;
    };
    bool exact=true;
    float glide{},sink{};
    for (int t=0;t<100;++t) {
        if (t==20) {
            q.flight.gliding=false;
            q.water.immersed=q.water.wet=q.flight.wet=true;
        }
        if (t==80) q.water.jump=true;
        float target=t<20?1.f:0.f;
        float nextGlide=glide+(target-glide)*(.05f/(t<20?.52f:.24f));
        float nextSink=std::clamp(sink+.05f/(t>=20 && t<80?2.25f:-.26f),0.f,1.f);
        for(int j=0;j<6;++j) sample(fast,t,j*.125f,.00625f);
        auto a=sample(slow,t,.75f,.05f);
        auto b=sample(fast,t,.75f,.00625f);
        exact &= same(a,b) && same(b,sample(fast,t,.75f,1.f)) &&
            close(slow.flight.blend,std::lerp(glide,nextGlide,.75f)) &&
            close(fast.sink.blend,std::lerp(sink,nextSink,.75f));
        glide=nextGlide;
        sink=nextSink;
    }
    check(exact,"100 matched ticks of elytra, submerged idle, jump, pause and variable frame rates");
    q.water.jump=false;
    sample(slow,102,.5f,.04f);
    check(close(slow.sink.blend,2.5f*.05f/2.25f),"short skipped-frame gap follows game ticks");
    sample(slow,7,0,1.f);
    check(!slow.sink.blend && !slow.flight.blend,"rewinding clears previous movement samples");
}
void world(clips::Bank const& bank) {
    constexpr Selection me{1,0,3,411};
    Mobility m;
    Mobility::Input q;
    Traversal::Layer arms[2]{};
    ReactionPlayback::Pose reaction;
    auto frame=[&](int tick,float dive=0.f) {
        arms[0]={};arms[1]={};
        if (dive>0) {
            auto const& clip=bank.clips.at("swiming");
            arms[0]={Traversal::at(clip,.35f,false),dive};
            arms[1]={Traversal::at(clip,.35f,true),dive};
        }
        return m.update(&bank,me,510,tick,.5f,q,arms,reaction);
    };
    q.swimEnabled=true;
    q.dt=.016f;
    q.water.wet=q.water.support=q.water.shallow=true;
    q.water.moving=q.water.offItem=true;
    q.lanternMain=true;
    q.motion.pitch=25;
    q.water.mainId="minecraft:waxed_oxidized_copper_lantern";
    q.water.offId="minecraft:stick";
    Mobility::Pose p;
    for(int t=0;t<55;++t) p=frame(t);
    check(arms[0].weight==0 && arms[1].weight==1 && close(p.tuning[0],1) && close(p.tuning[1],0),
          "waxed copper arm retains tuning while other arm wades");
    q.water.wet=q.water.shallow=false;
    q.water.drySupport=true;
    p=frame(55);
    check(!arms[0].weight && arms[1].weight>0,"dry-out respects lantern mask");
    q.water.wet=q.water.swimming=q.water.immersed=q.dive=true;
    q.water.support=q.water.drySupport=false;
    for(int t=56;t<73;++t) p=frame(t,1.f);
    check(arms[0].weight==1 && same(arms[0].hand.arm,Traversal::at(bank.clips.at("swiming"),.35f,false).arm) &&
          close(p.tuning[0],0),"full submersion allows swim on lantern hand and fades profile");
    q.water={};
    q.dive=false;
    for(int t=73;t<95;++t) p=frame(t);
    check(close(p.tuning[0],1) && close(p.lantern[0].x,25),"leaving water restores tuning");
    q.disablePhysics=true;
    check(close(frame(95).lantern[0].x,0),"physics setting preserves static profile only");
    for (auto id:{"minecraft:lantern","minecraft:soul_lantern","minecraft:copper_lantern",
                  "minecraft:exposed_copper_lantern","minecraft:weathered_copper_lantern","minecraft:oxidized_copper_lantern",
                  "minecraft:waxed_copper_lantern","minecraft:waxed_exposed_copper_lantern",
                  "minecraft:waxed_weathered_copper_lantern","minecraft:waxed_oxidized_copper_lantern"})
        check(WaterPlayback::suppressWalk(id) && !WaterPlayback::suppressSwim(id),id);
    check(!WaterPlayback::suppressWalk("minecraft:sea_lantern") &&
          !WaterPlayback::suppressWalk("example:copper_lantern"),"unrelated lantern names retain normal handling");
    q={};
    q.ride.kind=RidePlayback::Kind::Boat;
    q.ride.vehicle=87;
    q.ride.forward=1;
    frame(96);
    check(arms[0].weight==1 && arms[1].weight==1,"boat arms enter render layers");
    q.ride.mainItem=q.ride.offItem=true;
    for(int t=97;t<110;++t) p=frame(t);
    check(!arms[0].weight && arms[1].weight==1 && p.hideOff,"rowing stows occupied offhand");
    q.ride.disableRowing();
    p=frame(109);
    check(!arms[0].weight && !arms[1].weight && !p.hideOff && q.ride.vehicle==87,
          "disabling first-person rowing releases both arms without dismounting");
    q.ride.kind=RidePlayback::Kind::Horse;
    q.ride.disableRowing();
    check(q.ride.kind==RidePlayback::Kind::Horse,"the boat option leaves mounted riders alone");
    q.ride={};
    q.water.offBusy=q.water.mainBusy=true;
    frame(110);
    check(!arms[0].weight && !arms[1].weight,"actions keep ownership");
    q={};
    ReactionPlayback wake;
    ReactionPlayback::Input edge;
    edge.sleeping=edge.offItem=true;
    wake.tick(me,110,edge);
    edge.sleeping=false;
    wake.tick(me,111,edge);
    reaction=wake.sample(&bank,111,.5f,edge);
    p=frame(111);
    check(reaction.active && !p.hideMain && !p.hideOff && arms[0].weight==1 && arms[1].weight==1,
          "wake retains both held meshes on their moving arms");
    reaction.main.itemVisible=reaction.off.itemVisible=false;
    p=frame(111);
    check(p.hideMain && p.hideOff && arms[0].weight==1 && arms[1].weight==1,
          "explicitly hidden reaction meshes still disappear");
    reaction={};
    q.flight={1.75f,true};
    q.dt=.016f;
    for(int t=112;t<134;++t) p=frame(t);
    check(arms[0].weight==1 && same(arms[0].hand.arm,arms[0].hand.item) &&
          !same(arms[0].hand.arm,glm::mat4{1}),"flight attaches the held item");
    m.update(nullptr,me,-1,134,.5f,q,arms,{});
    check(!m.flight.blend && !m.lantern[0].initialized,"provider cancellation clears motion state");
}
}
int main(int argc,char** argv) {
    if (argc!=2) return 2;
    auto bank=punchy::clips::Bank::read(argv[1]);
    lantern();
    mountedActions(bank);
    submerged(bank);
    clocks(bank);
    world(bank);
    glideLanding(bank);
    flightSupport(bank);
}
