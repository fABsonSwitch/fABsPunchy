#include "RidePlayback.h"
#include <cstdio>
#include <cstdlib>

namespace {
using namespace punchy;
using R=RidePlayback;
using enum R::Kind;
constexpr Selection key{1,0,0,1};
void check(bool ok,char const* label) {
    std::printf("%s %s\n",ok?"PASS":"FAIL",label);
    if (!ok) std::exit(1);
}
bool same(glm::mat4 const& a,glm::mat4 const& b) {
    for (int i=0;i<4;++i) if (!(glm::length(a[i]-b[i])<.0001f)) return false;
    return true;
}
glm::mat4 horsePart(glm::vec3 pivot,glm::vec3 pos,glm::vec3 angles) {
    // Java pixel space T(pivot+delta) Rz Ry Rx T(-pivot), then convert
    // the complete part into camera coordinates.
    auto pixels=glm::scale(glm::mat4{1},glm::vec3{1,-1,-1}/16.f);
    auto m=glm::translate(pixels,pivot+pos*glm::vec3{1,-1,1});
    m=glm::rotate(m,glm::radians(angles.z),{0,0,1});
    m=glm::rotate(m,glm::radians(angles.y),{0,1,0});
    m=glm::rotate(m,glm::radians(angles.x),{1,0,0});
    return glm::translate(m,-pivot)*glm::inverse(pixels);
}
void horsePoses(clips::Bank const& bank) {
    {
        R test;
        R::Input q{Horse,7};
        q.side=.001f;
        q.forward=-.0005f;
        check(!test.update(&bank,key,0,1,q).motion,"horse ignores resting stick noise");
        q.steer(false,false,true,true);
        check(test.update(&bank,key,1,1,q).motion>0,"horse detects consumed axis buttons");
        q.steer(false,false,false,false);
        test.cancel();
        check(!test.update(&bank,key,2,1,q).motion,"horse forgets released buttons");
        q.side=-.00101f;
        check(test.update(&bank,key,3,1,q).motion>0,"horse accepts a real analog direction");
    }
    R state;
    R::Input horse{Horse,1};
    auto at=[&](int tick,float alpha=0) {return state.update(&bank,key,tick,alpha,horse);};
    auto const& idle=bank.clips.at("newhorse_riding_idle");
    auto const& mount=bank.clips.at("newhorse_riding_mount");
    auto origin=at(0);
    check(same(origin.main.arm,glm::mat4{1}) && same(origin.off.arm,glm::mat4{1}),
          "mount starts in neutral before entry");
    auto partial=at(1,.4f);
    auto const& cam=mount.tracks[clips::Camera];
    auto const& left=mount.tracks[clips::LeftArm];
    auto half=[](auto const& channel){return curve::sampleValidated(channel,.07f,glm::vec3{0})*.5f;};
    auto head=horsePart({0,0,0},half(cam.position),half(cam.rotation));
    auto arm=horsePart({11,11.4f,-7},half(left.position),half(left.rotation));
    check(same(partial.off.arm,head*arm),"mount enters using raw time and independent camera and arm channels");
    auto atOne=at(20);
    auto mainPosition=curve::sampleValidated(idle.tracks[clips::RightArm].position,1.4f,glm::vec3{0});
    auto main=horsePart({-11,11.4f,-7},mainPosition,{0,0,0});
    check(same(atOne.main.arm,main) && !same(main,glm::mat4{1}),
          "unkeyed right arm keeps 1.4x idle during the stock mount");
    auto held=horsePart({11,11.4f,-7},{0,-3.1f,-7.6f},{-17.3802f,2.4479f,-85.7928f});
    check(same(atOne.off.arm,held),"stock left arm pivots about its actual shoulder");
    auto exit=at(25,.8f);
    float t=1.29f*1.4f;
    auto const& other=idle.tracks[clips::LeftArm];
    auto idlePos=curve::sampleValidated(other.position,t,glm::vec3{0});
    auto idleRot=curve::sampleValidated(other.rotation,t,glm::vec3{0});
    auto endPos=curve::sampleValidated(left.position,mount.length,glm::vec3{0});
    auto endRot=curve::sampleValidated(left.rotation,mount.length,glm::vec3{0});
    auto blend=horsePart({11,11.4f,-7},(idlePos+endPos)*.5f,(idleRot+endRot)*.5f);
    check(same(exit.off.arm,blend),"mount releases into ongoing idle over .18 seconds");
    horse.forward=1;
    auto running=at(60,.5f);
    auto const& loop=bank.clips.at("newhorse_riding_loop");
    auto const& track=loop.tracks[clips::RightArm];
    float u=std::fmod(3.025f*1.1f,loop.length);
    auto direct=horsePart({-11,11.4f,-7},curve::sampleValidated(track.position,u,glm::vec3{0}),
                          curve::sampleValidated(track.rotation,u,glm::vec3{0}));
    check(same(running.main.arm,direct),"moving mount samples the loop at 1.1x");
}

void interactions(clips::Bank const& bank) {
    using Q=R::Input;
    R state;
    Q boat{Boat,17};
    auto at=[&](int tick,float alpha=0) {return state.update(&bank,key,tick,alpha,boat);};
    auto near=[](float a,float b) {return std::abs(a-b)<1.e-5f;};
    check(!Q::occupiesGrip("") && !Q::occupiesGrip("minecraft:shield") &&
          Q::occupiesGrip("minecraft:bow") && Q::occupiesGrip("custom:shield"),
          "only vanilla shield is treated as worn on the forearm");
    boat.mainItem=Q::occupiesGrip("minecraft:iron_sword");
    boat.offItem=Q::occupiesGrip("minecraft:shield");
    boat.paddles(true,false);
    at(0);
    auto held=at(26);
    check(!held.animateMain && held.animateOff && !held.stowOff && held.leftReach>.99f,
          "shield hand rows without a free main hand or hiding shield");
    boat.offBusy=true;
    check(!at(27).oars,"active use keeps both hands when the other holds a sword");
    boat.mainItem=false;
    boat.offBusy=false;
    boat.paddles(false,true);
    auto right=at(59);
    check(right.leftReach<.001f && right.rightReach>.99f && right.animateMain && right.animateOff,
          "right paddle moves with no axis input");
    boat.side=1;
    boat.paddles(true,false);
    auto left=at(91);
    check(left.leftReach>.99f && left.rightReach<.001f,"active paddle bits win over movement axes");
    boat.paddles(false,false);
    right=at(123);
    check(right.leftReach<.001f && right.rightReach>.99f,"quiet paddle bits preserve keyboard steering");
    boat.paddles(true,true);
    boat.forward=-1;
    auto reverse=at(155);
    check(near(reverse.leftReach,.35f) && reverse.rightReach<.001f && reverse.reverse>.99f,
          "reverse left turn overrides both paddle flags");
    boat={Boat,18};
    boat.mainItem=boat.offItem=true;
    check(!at(156).oars,"both items remain visible at rest");
    boat.forward=1;
    auto drop=at(157, .5f);
    check(!drop.animateOff && !drop.stowOff && near(drop.offDrop,.85f/36),
          "second item descends before the oar is taken");
    auto end=at(159,1);
    check(!end.stowOff && near(end.offDrop,.85f),"outgoing stack is visible until the bottom of the dip");
    auto swap=at(160);
    check(swap.stowOff && swap.animateOff && near(swap.offDrop,.85f),
          "only swap to the oar at tick three");
    auto rise=at(162);
    check(rise.stowOff && near(rise.offDrop,.85f/8),"incoming oar uses cubic ease out");
    check(at(164).stowOff && !at(164).offDrop,"oar reaches neutral after seven ticks");
    boat.forward=0;
    int t=165;
    for (;t<205 && !at(t,.5f).offDrop;++t) {}
    check(t<205 && at(t).stowOff,"letting go waits for effort decay and the settle window");
    auto returning=at(t+3);
    check(!returning.stowOff && !returning.animateOff && near(returning.offDrop,.85f),
          "item restores at bottom of return dip");
    check(!at(t+7).offDrop && !at(t+7).oars,"restored stack returns to idle");
    boat.forward=1;
    check(at(t+8,.5f).offDrop>0,"new effort starts another dip");
    boat.mainItem=false;
    auto interrupted=at(t+9);
    check(interrupted.animateMain && !interrupted.stowOff && !interrupted.offDrop,
          "hand frees before handoff and other item is never hidden");
    boat.mainItem=true;
    at(t+10);
    boat.offBusy=true;
    auto busy=at(t+11);
    check(!busy.animateOff && !busy.stowOff && !busy.offDrop,"busy offhand cancels the handoff");
    boat.offBusy=false;
    at(t+12);
    boat.vehicle=21;
    boat.forward=0;
    auto boarded=at(t+13);
    check(!boarded.stowOff && !boarded.offDrop && !boarded.phase,"another boat cannot inherit a pending dip");
}

void look(clips::Bank const& bank) {
    // Independent scalar eye-space calculation. Compare the shoulder,
    // fist and two corners on both arms to the active rowing clips.
    auto expected=[](glm::vec3 v,float pitch,float yaw) {
        auto flip=[](glm::vec3 p){return glm::vec3{-p.x,p.y,-p.z};};
        auto x=[](glm::vec3 p,float degrees){
            auto c=std::cos(glm::radians(degrees)),s=std::sin(glm::radians(degrees));
            return glm::vec3{p.x,c*p.y-s*p.z,s*p.y+c*p.z};
        };
        auto y=[](glm::vec3 p,float degrees){
            auto c=std::cos(glm::radians(degrees)),s=std::sin(glm::radians(degrees));
            return glm::vec3{c*p.x+s*p.z,p.y,-s*p.x+c*p.z};
        };
        glm::vec3 pivot{0,-.188f,-.01f};
        auto p=flip(v)-pivot;
        float a=std::abs(pitch);
        float soft=a<=24 ? pitch : std::copysign(24.f+12.f*float(std::tanh((a-24.)/12.)),pitch);
        auto aimed=x(p,1.88f*soft)+pivot;
        return flip(x(y(x(aimed,-pitch),yaw),pitch));
    };
    bool stable=true;
    int count=0;
    for(float pitch:{-89.f,-46.f,-24.f,-7.f,0.f,16.f,24.f,36.f,89.f}) {
        for(float yaw:{-175.f,-85.f,-3.f,0.f,36.f,153.f}) {
            for(float side:{-1.f,0.f,1.f}) {
                R a,b;
                R::Input q{Boat,17};
                q.side=side;
                q.forward=side==0 ? 1.f : 0.f;
                auto clean=a.update(&bank,key,0,.7f,q);
                q.pitch=pitch;
                q.headYaw=yaw;
                auto turn=b.update(&bank,key,0,.7f,q);
                for(bool left:{false,true}) {
                    auto const& c=left?clean.off:clean.main;
                    auto const& v=left?turn.off:turn.main;
                    stable &= same(v.arm,v.item);
                    for(auto p:{glm::vec3{0},glm::vec3{1,8,0},glm::vec3{2,10,2},glm::vec3{-2,10,-2}}) {
                        auto corner=armFrame(left)*glm::vec4{p,1};
                        auto projected=expected(glm::vec3(c.arm*corner),pitch,yaw);
                        stable &= glm::length(glm::vec3(v.arm*corner)-projected)<1.e-5f;
                        ++count;
                    }
                }
            }
        }
    }
    check(stable && count==1296,"1296 rowing vertices across pitch and yaw in Java eye space");
    R a,b;
    R::Input boat{Boat,17};
    boat.headYaw=179;
    a.update(&bank,key,0,0,boat);
    boat.headYaw=-179;
    auto wrap=a.update(&bank,key,1,.5f,boat);
    boat.headYaw=180;
    b.update(&bank,key,0,0,boat);
    auto fixed=b.update(&bank,key,1,.5f,boat);
    check(same(wrap.main.arm,fixed.main.arm),"yaw interpolation crosses the shortest arc");
    boat.mainBusy=true;
    check(!a.update(&bank,key,2,.5f,boat).animateMain,"looking does not displace busy hands");
    R::Input horse{Horse,5};
    auto first=a.update(&bank,key,3,.7f,horse);
    horse.pitch=-87;
    horse.headYaw=140;
    auto second=b.update(&bank,key,3,.7f,horse);
    check(same(first.main.arm,second.main.arm) && same(first.off.arm,second.off.arm),
          "boat look never affects horses");
}

void transitions(clips::Bank const& bank) {
    R::Boarding boarding;
    R::Input boat{Boat,60};
    check(!boarding.retire({},8,8) && boarding.retire(boat,10,8) &&
          boarding.retire(boat,10,10) && boarding.retire(boat,15,10),
          "the boarding click yields to rowing for the first six ticks");
    check(!boarding.retire(boat,15,11) && !boarding.retire(boat,16,10),
          "fresh interactions and settled seats stay independent");
    boat.vehicle=61;
    check(boarding.retire(boat,17,17) && !boarding.retire({None,61},18,18) &&
          boarding.retire(boat,19,19) && !boarding.retire({Horse,62},20,19),
          "changing boat, losing control, regaining the seat and mounting a horse");
    auto const& idle=bank.clips.at("newhorse_riding_idle");
    for (bool off:{false,true}) {
        R state,reference;
        R::Input horse{Horse,23};
        auto at=[&](int tick, bool occupied) {
            auto q=horse;
            if (occupied) q.claim(off,false,0);
            return state.update(&bank,key,tick,.5f,q);
        };
        for (int t=0;t<55;++t) {
            auto natural=reference.update(&bank,key,t,.5f,horse);
            auto pose=at(t,t>=30);
            if (t>=30 && (off ? pose.animateOff : pose.animateMain))
                check(false,"a foreground hand must keep its pose");
            if (!same(off?natural.main.arm:natural.off.arm,off?pose.main.arm:pose.off.arm))
                check(false,"the free arm must keep the exact mounting clock");
        }
        auto restored=at(55,false);
        auto const& c=idle.tracks[off?clips::LeftArm:clips::RightArm];
        float t=idle.time(55.5f*.05f);
        float w=.5f*(1.f-std::exp(-.05f/.12f));
        auto pose=horsePart({off?11.f:-11.f,11.4f,-7.f},
            curve::sampleValidated(c.position,t,glm::vec3{0})*w,
            curve::sampleValidated(c.rotation,t,glm::vec3{0})*w);
        auto held=off?restored.off:restored.main;
        check(same(held.arm,pose) && same(held.arm,held.item),
              "horse grip recovers from an absolute action over the 0.12 s riding filter");
        horse.vehicle=24;
        check(same(at(56,false).main.arm,reference.update(&bank,key,56,.5f,horse).main.arm),
              "new mount clears the previous action weight");
    }
}
void run(clips::Bank& bank) {
    auto near=[](float a,float b) {return std::abs(a-b)<1.e-5f;};
    transitions(bank);
    look(bank);
    interactions(bank);
    R state;
    auto at=[&](int tick,R::Input q,float alpha=0) {return state.update(&bank,key,tick,alpha,q);};
    R::Input horse{Horse,1};
    check(at(0,horse).mounting && at(24,horse).mounting && !at(28,horse).mounting,"horse mount transition");
    horsePoses(bank);
    auto idle=at(30,horse);
    auto const& c=bank.clips.at("newhorse_riding_idle");
    auto position=curve::sampleValidated(c.tracks[clips::RightArm].position,c.time(1.5f),glm::vec3{0});
    auto direct=horsePart({-11,11.4f,-7},position,{0,0,0});
    check(idle.motion==0 && same(idle.main.arm,direct),"horse idle from v2 bank");
    horse.speed=.02f;
    check(at(31,horse).motion==0,"horse movement threshold");
    horse.speed=.03f;
    auto move=at(46,horse,.5f);
    check(move.motion>.99f && !same(idle.main.arm,move.main.arm),"horse movement smoothing");
    check(same(at(46,horse,.5f).main.arm,move.main.arm),"repeat frame stable");
    horse.speed=0;
    horse.mainBusy=true;
    check(!at(47,horse).animateMain && at(70,horse).animateOff && at(70,horse).motion<.001f,
          "foreground blocks its arm, horse returns to rest");
    R::Input boat{Boat,2};
    auto still=at(71,boat);
    check(still.oars && still.phase==0 && same(still.main.arm,Traversal::at(bank.clips.at("oar_rest"),0,false).arm),
          "oar rest");
    boat.forward=1;
    auto next=at(72,boat,1);
    check(next.leftReach>0 && next.leftReach<1 && near(next.phase,.0625f),
          "first physical stroke locks to a sixteenth of a turn");
    auto pull=at(93,boat);
    check(pull.leftReach>.99f && pull.rightReach>.99f && pull.reverse==0 &&
          !same(pull.main.arm,still.main.arm),"full stroke");
    boat.forward=-1;
    auto back=at(124,boat);
    check(back.reverse>.99f && std::abs(back.leftReach-.35f)<.001f,"reverse reduced stroke");
    boat.forward=0;
    boat.side=1;
    auto turn=at(155,boat);
    check(turn.leftReach<.001f && turn.rightReach>.99f && turn.reverse<.001f,"one paddle turn");
    boat.mainItem=true;
    auto occupied=at(180,boat);
    check(!occupied.animateMain && occupied.animateOff && occupied.leftReach>.99f,"single free hand rows");
    boat.offItem=true;
    check(at(182,boat).stowOff,"stow off item under effort");
    boat.side=0;
    auto settle=at(217,boat);
    check(!settle.stowOff && !settle.oars,"unstow after effort drops");
    boat={Boat,3};
    boat.hasPaddles=boat.paddleLeft=true;
    boat.phaseLeft=.75f;
    auto lock=at(218,boat,1);
    check(std::abs(lock.phase-.75f)<.0001f,"optional paddle marker lock");
    check(!at(219,{}).oars,"dismount resets");
    {
        R::Input tap{Boat,41};
        tap.steer(false,false,true,false);
        R rider;
        auto first=rider.update(&bank,key,0,1,tap);
        check(!first.leftReach && near(first.rightReach,.13862449f) && near(first.phase,.0625f),
              "left turn pulls the right paddle on the first tap");
        tap={Boat,41};
        auto release=rider.update(&bank,key,1,1,tap);
        check(release.rightReach>first.rightReach && !release.leftReach,
              "released tap carries only the moving arm");
        for(int n=2;n<65;++n)rider.update(&bank,key,n,1,tap);
        tap.side=.001f;
        tap.forward=-.0001f;
        tap.steer(false,false,false,true);
        auto other=rider.update(&bank,key,65,1,tap);
        check(!other.rightReach && near(other.leftReach,.13862449f) && near(other.phase,.0625f),
              "opposite tap starts a fresh paddle clock after a stop");
        tap={Boat,41};
        tap.side=-.5f;
        tap.paddles(true,true);
        tap.steer(false,true,true,false);
        check(tap.forward<0 && tap.side==-.5f,"reverse key fills only the silent axis");
        auto backward=rider.update(&bank,key,66,1,tap);
        check(backward.reverse>0 && backward.rightReach>0,"backstroke overrides both paddle bits");
    }
    bool rigid=true;
    for (int i=0;i<360;++i) {
        auto p=at(220+i,i<180 ? R::Input{Horse,1,.1f} : R::Input{Boat,2,0,1},.5f);
        rigid &= p.animateMain && p.animateOff && same(p.main.item,p.main.arm) &&
                 same(p.off.item,p.off.arm) && std::abs(glm::determinant(p.main.arm)-1)<.001f &&
                 std::abs(glm::determinant(p.off.arm)-1)<.001f;
    }
    check(rigid,"360 rigid overlay samples");
    for(float yaw:{-180.f,-90.f,0.f,90.f,180.f,270.f}) {
        check(R::Input::boatLook(yaw,yaw+90.f)==0.f,"forward view stays centred on a stock hull");
        check(R::Input::boatLook(yaw-30.f,yaw+90.f)==-30.f,"port look tracks the hull");
        check(R::Input::boatLook(yaw+360.f+20.f,yaw+90.f)==20.f,"wrapped starboard look");
    }
    bank.clips.erase("oar_row");
    check(!at(580,boat).oars,"missing row clip");
}
}
int main(int argc,char** argv) {
    if (argc!=2) return 2;
    auto bank=punchy::clips::Bank::read(argv[1]);
    run(bank);
}
