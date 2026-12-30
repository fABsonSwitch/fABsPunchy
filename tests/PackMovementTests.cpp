#include "PackMovement.h"
#include <cstdio>
#include <cstdlib>

namespace {
using namespace punchy;
void check(bool ok,char const* why) {
    if (!ok) { std::fprintf(stderr,"FAIL %s\n",why); std::exit(1); }
}
}
int main(int argc,char** argv) {
    using namespace punchy;
    auto bank=clips::Bank::read(argc>1 ? argv[1] : "build/animation-cache/punchy32d/first");
    for (auto name:{"sprint","sprint_left","sprint_right","jump","land"}) {
        auto const& clip=bank.clips.at(std::string("punchy_moves_")+name);
        check(clip.renderable && clip.v2 && clip.speed==1.1f,"stock v2 movement clips");
    }
    PackMovement state;
    PackMovement::Input in{};
    in.ground=true;
    state.step(bank,in);
    check(state.active() && state.sample(bank,1,false).procedural==1,"procedural idle");
    in.forward=1; in.speed=.14f;
    state.step(bank,in);
    check(state.sample(bank,1,true).procedural==1,"disabled walk leaves procedural movement");
    in.sprint=true; in.speed=.27f;
    for (float side:{0.f,1.f,-1.f}) {
        state.reset();
        in.side=side;
        state.step(bank,in);
        auto const& clip=bank.clips.at(side==0.f?"punchy_moves_sprint":
                                      side>0?"punchy_moves_sprint_left":"punchy_moves_sprint_right");
        for (bool left:{false,true}) {
            auto p=state.sample(bank,1,left);
            check(p.procedural==0,"sprint owns gait");
            auto const& ch=clip.tracks[left ? clips::LeftArm : clips::RightArm];
            auto expected=curve::sampleValidated(ch.position,.05f*1.9f*1.1f,{})*glm::vec3{1,-1,1};
            check(glm::length(p.position-expected)<.0001f,"directional sprint on the authored clock");
        }
    }
    in={};
    in.ground=true;
    state.reset();
    state.step(bank,in);
    in.ground=false; in.vy=.42f;
    for (int i=0;i<10;++i) {
        state.step(bank,in);
        for (bool left:{false,true}) for (int n=0;n<=10;++n) {
            auto p=state.sample(bank,n/10.f,left);
            auto transform=p.transform(left);
            check(p.procedural>=0 && p.procedural<=1 && std::abs(glm::determinant(transform)-1)<.0001f,
                  "finite rigid arm through jump");
        }
    }
    auto q=state.sample(bank,1,false);
    auto const& channel=bank.clips.at("punchy_moves_jump").tracks[clips::RightArm];
    check(glm::length(q.position-curve::sampleValidated(channel.position,.5f,{})*glm::vec3{1,-1,1})<.0001f,
          "jump uses elapsed seconds without loop rate");
    in.ground=true;
    state.step(bank,in);
    check(state.sample(bank,1,false).procedural==0,"land replaces jump");
    for (int i=0;i<12;++i) state.step(bank,in);
    check(state.sample(bank,1,false).procedural==1,"land hands back movement");
    state.step(clips::Bank{},in);
    check(!state.active(),"empty bank returns to procedural");
    std::puts("PASS both arms, stock five clips, three directions, rate, jump, landing and fallback");
}
