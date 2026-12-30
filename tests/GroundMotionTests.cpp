#include "GroundMotion.h"
#include "AirMotion.h"
#include <cstdio>
#include <cstdlib>
#include <limits>

using namespace punchy;
void verify(bool test, char const* name) {
    std::printf("%s %s\n",test ? "PASS" : "FAIL", name);
    if (!test) std::exit(1);
}
int main() {
    AirMotion crouch;
    crouch.sneak.step(true);
    verify(std::abs(crouch.sneak.value+.0126f)<.000001f &&
           std::abs(crouch.sneak.sample(.5f)+.0063f)<.000001f,"crouch advances once and interpolates");
    auto gait=glm::translate(glm::mat4{1},{.125f,.2f,.05f});
    for (bool left:{false,true}) {
        verify(crouch.travel(gait,1.f,left,false)==gait && crouch.travel(gait,1.f,left)!=gait,
               "arm physics off skips crouch while preserving walking");
        crouch.height=.03f;
        verify(crouch.travel(gait,1.f,left,false)==gait,"arm physics off also skips jump spring");
        crouch.height=0.f;
    }
    for (int i=0;i<160;++i) crouch.sneak.step(true);
    verify(std::abs(crouch.sneak.value+.12f)<.000001f,"holding sneak settles to the authored depth");
    crouch.sneak.step(false);
    verify(crouch.sneak.velocity>.4f,"releasing sneak gives one upward impulse");
    for (int i=0;i<160;++i) crouch.sneak.step(false);
    verify(crouch.sneak.value==0.f && crouch.sneak.velocity==0.f,"standing returns to exact neutral");
    crouch.step(true,-.4f,1.f);
    verify(crouch.travel(gait,1.f,false,false)!=gait,"arm physics off keeps the falling orbit");
    AirMotion jump;
    jump.frame(.1f,false,false,true,.42f,0.f);
    verify(!jump.retainStride() && std::abs(jump.velocity+1.30666667f)<1.e-6f &&
           std::abs(jump.height+.04355556f)<1.e-6f, "jump impulse caps render dt at 1/30");
    AirMotion bounce;
    bounce.frame(.1f,false,false,false,.42f,0.f);
    verify(bounce.velocity==.5f*jump.velocity,"uncommanded launch receives half impulse");
    for (int n=0;n<30;++n) jump.frame(1.f/60,false,false,false,-.23f,.6f);
    auto beforeLanding=jump.velocity;
    jump.frame(1.f/60,true,false,false,0,0);
    verify(jump.retainStride() && jump.velocity > beforeLanding+1.5f,"landing adds recovery impulse");
    for(int n=0;n<180;++n) jump.frame(1.f/60,true,false,false,0,0);
    verify(jump.height==0 && jump.velocity==0,"landing settles fully");
    AirMotion skim;
    skim.frame(.01f,false,false,false,-.01f,.01f);
    skim.frame(.01f,true,false,false,0,0);
    verify(skim.velocity==0,"single-frame ground jitter is silent");
    AirMotion slime;
    slime.frame(.01f,false,true,true,.42f,0);
    verify(slime.velocity==0,"slime bounce does not trigger jump impulse");
    slime.frame(.01f,false,false,false,-.25f,.5f);
    slime.frame(.01f,true,true,false,0,0);
    verify(std::abs(slime.velocity-(2.4f*.675f*.84f))<1.e-6f,"slime landing scales with drop height");
    AirMotion ledge;
    ledge.frame(.01f,false,false,false,-.25f,.5f);
    verify(ledge.retainStride(),"short drop preserves walking");
    ledge.frame(.01f,false,false,false,-.25f,3.f);
    verify(!ledge.retainStride(),"three block drop freezes stride");
    ledge.step(true,-1.f,3.f);
    verify(ledge.now.blend==.3125f && std::abs(ledge.omega+1.68025f)<.00001f,
           "fall orbit advances on simulation ticks");
    ledge.step(false,-1.f,3.f);
    verify(ledge.now.blend==.234375f,"fall orbit releases on ground");
    StrideDistance stride;
    verify(stride.sample(89,612.5f,-3507.3147f)==0.f &&
           std::abs(stride.sample(90,612.5f,-3507.1255f)-.1892f)<.0003f &&
           std::abs(stride.sample(90,612.5f,-3507.02f)-.1892f)<.0003f &&
           std::abs(stride.sample(91,612.5f,-3506.9363f)-.1892f)<.0003f,
           "stride uses complete tick positions and ignores repeated renders");
    verify(std::abs(stride.sample(93,612.5f,-3506.5363f)-.2f)<.0003f &&
           stride.sample(94,650,-3600)==0.f && stride.sample(101,650,-3601)==0.f &&
           stride.sample(20,651,-3601)==0.f,
           "stride averages skipped frames and resets on teleport, long gap or clock reset");
    // Fresh 50 ms step of the Java 3.2d arm solver, with blend, speed and
    // intensity set to one. Minecraft uses a 65536-entry trig table.
    Pose const reference[] = {
        { .201711759f,0,.005880408f,.003221493f,.021102941f,.023757905f},
        { .510466933f,0,-.003734421f,.041587230f,.022581179f,.015517320f},
        { .349886566f,0,-.002211174f,.028933415f,.008640707f,-.001494339f},
        { .201711759f,0,.005880408f,.003221493f,-.001532425f,.008664848f},
        { .510466933f,0,-.003734421f,-.028219575f,-.003625321f,-.004888867f},
        { .349886566f,0,-.002211174f,-.046501093f,-.007727231f,-.022502046f},
        {0,.050205912f,.010317669f,-.008551997f,.232486635f,.035095792f},
        {0,1.185789704f,-.032641374f,-.059663184f,.233547956f,.023624845f},
        {0,.840323567f,-.031825136f,-.097499102f,.219168022f,-.002890262f},
        {0,.050205912f,.010317669f,-.008551997f,-.214121357f,.009982678f},
        {0,.204320788f,-.032641374f,-.111188643f,-.212392211f,-.012965044f},
        {0,-.220269501f,-.031825136f,-.104231037f,-.218656406f,-.032550789f}
    };
    float angle{}, offset{};
    for (int i=0;i<12;++i) {
        float phase = float(i%3);
        bool left = i%6<3;
        auto v = i<6 ? GroundMotion::walkTarget(phase,1,left)*.4f :
                       GroundMotion::sprintTarget(phase,1,1,1,left)*.48f;
        auto e = reference[i];
        angle = std::max({angle,std::abs(v.pitch-e.pitch),std::abs(v.yaw-e.yaw),std::abs(v.roll-e.roll)});
        offset = std::max({offset,std::abs(v.x-e.x),std::abs(v.y-e.y),std::abs(v.z-e.z)});
    }
    std::printf("Max error %.9g rad, %.9g px\n",angle,offset);
    verify(angle < .000003f && offset < .00003f,"Java walk and sprint reference poses for both arms");
    GroundMotion g;
    bool continuous = true;
    for (int i=0;i<120;++i) {
        auto before = g.sample(1,false);
        g.step(0,1,.25f,i>=60,true,true,{});
        continuous &= g.sample(0,false)==before;
    }
    verify(continuous,"tick boundaries stay continuous through sprint onset");
    auto local = [](glm::mat4 m, bool left) {
        return glm::inverse(armFrame(left)) * m * armFrame(left);
    };
    auto hand = local(g.sample(.5f,false),false);
    verify(hand[0].z > .28f && local(g.sample(.5f,true),true)[0].z < -.28f,
           "sprint turns both arms inward in shoulder space");
    auto palm = glm::vec4{-1,8,0,1};
    verify(glm::length(armFrame() * palm - glm::vec4{-.707098f,-.627302f,.933749f,1}) < .00001f,
           "resting palm matches the Java arm bind");
    auto tool = glm::vec4{-1,10,-2,1};
    verify(glm::length(armFrame() * tool - glm::vec4{-.717398f,-.482342f,1.034400f,1}) < .00001f,
           "held item origin matches the Java hand joint");
    auto swing = armTravel({1,2,3,0,0,std::numbers::pi_v<float>/2},.5f,1,false);
    verify(glm::length(local(swing,false) * tool - glm::vec4{-11.5f,1,1,1}) < .00001f,
           "movement translates before rotation and applies the arm offset afterwards");
    auto held = g.sample(.3f,false);
    verify(held == g.sample(.3f,false),"repeated samples never advance the clock");
    for (int i=0;i<60;++i) g.step(0,1,.25f,true,true,true,{}, {false,true});
    auto sword = local(g.sample(1,false),false);
    verify(std::abs(sword[0].z)<.0001f && std::abs(sword[0].y)<.0001f && local(g.sample(1,true),true)[0].z < -.28f,
           "sprint lateral gate affects only the hand with the restricted item");
    for (int i=0;i<240;++i) g.step(0,0,0,false,true,true,{});
    auto rest = g.sample(1,false);
    verify(std::abs(rest[0].z) < .0001f && std::abs(rest[3].z)<.0001f,"sprint settles after stopping");
    verify(GroundMotion::sprintTarget(1,1,1,-1,false)==Pose{},"nonpositive sprint intensity disables swing");
    g.step(0,0,std::numeric_limits<float>::quiet_NaN(),true,true,true,{});
    verify(g.sample(1,false)==glm::mat4{1},"bad distance resets gait");
}
