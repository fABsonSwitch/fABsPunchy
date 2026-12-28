#include "BarePunch.h"
#include <cstdio>
#include <cstdlib>

using namespace punchy;

static void check(bool ok, char const* name) {
    std::printf("%s %s\n",ok ? "PASS" : "FAIL",name);
    if (!ok) std::exit(1);
}
static bool closeMatrix(glm::mat4 const& a, glm::mat4 const& b) {
    for (int i=0; i<4; ++i)
        if (!(glm::length(a[i]-b[i]) < .00005f)) return false;
    return true;
}

int main(int argc, char** argv) {
    if (argc != 2) {
        std::fprintf(stderr,"Supply the extracted Punchy 3.2d first directory\n");
        return 2;
    }
    auto const bank = clips::Bank::read(argv[1]);
    auto const& clip = bank.clips.at("new_punch_attack");
    check(!clip.v2 && clip.speed == 1.5f && clip.length == 1.2083f,"single legacy punch");
    BarePunch punch;
    Swing event{42,100,Action::Swing};
    auto sample = [&](int tick, float alpha=0.f, float rate=1.f) {
        return punch.update(&bank,event,42,tick,alpha,rate);
    };
    auto first = sample(100);
    check(first.active && first.time == 0 && closeMatrix(first.travel,glm::mat4(1)),"neutral start");
    auto wind = sample(101,1.f/3);
    auto windLocal = glm::inverse(armFrame()) * wind.travel * armFrame();
    float rawY = .7f + (4.97f-.7f)*(.1f-.0833f)/(.125f-.0833f);
    check(std::abs(windLocal[3].y - .5f*rawY)<.0001f,"advancing smooth entrance");
    auto hit = sample(103,1.f/3);
    auto expected = glm::translate(armFrame(),{0.f,11.4f,3.2f});
    expected = glm::rotate(expected,glm::radians(9.26f),{0,0,1});
    expected = glm::rotate(expected,glm::radians(1.78f),{0,1,0});
    expected = glm::rotate(expected,glm::radians(51.76f),{1,0,0});
    check(std::abs(hit.time-.25f)<.00001f && closeMatrix(hit.travel*armFrame(),expected),
          "legacy pitch yaw roll and translated shoulder");
    check(closeMatrix(hit.travel,sample(103,1.f/3).travel),"sampling the same frame is stable");
    auto bind = emptyArmTravel(glm::mat4(1),1) * armFrame();
    // Right arm reported by Java Punchy 3.2d in model pixels. Allow idle sway.
    auto right = glm::scale(glm::mat4(1),{16,-16,-16}) * bind;
    check(glm::length(glm::vec3(right[3])-glm::vec3{-11.32f,14.29519f,-10.20647f}) < .03f &&
          glm::length(glm::vec3(right[1])-glm::vec3{-.166752f,-.684156f,-.710017f}) < .005f,
          "empty arm matches the sampled idle profile");
    auto extended = glm::scale(glm::mat4(1),{16,-16,-16}) * emptyArmTravel(hit.travel,1) * armFrame();
    check(glm::length(glm::vec3(extended[3])-glm::vec3{-9.8354f,15.2332f,-21.9084f}) < .001f &&
          glm::length(glm::vec3(extended[1])-glm::vec3{-.1552f,.1476f,-.9768f}) < .0002f,
          "strike rotates in the animated shoulder axes with parent-space offsets");
    check(closeMatrix(emptyArmTravel(hit.travel,0),hit.travel),"untuned actions keep authored motion");
    auto recover = sample(113,1.f/3);
    check(recover.active && std::abs(recover.time-1.f)<.00001f && !closeMatrix(recover.travel,glm::mat4(1)),
          "recovery continues past the vanilla swing");
    auto finish = sample(118,.610667f);
    check(finish.active && closeMatrix(finish.travel,glm::mat4(1)) &&
          std::abs(finish.weight-.5f)<.0001f && !sample(122).active,"smooth neutral release");
    event.tick = 150;
    check(closeMatrix(hit.travel,sample(151,2.f/3,2.f).travel),"configured rate scales clip time");
    event.tick = 180;
    sample(180);
    event.tick = 182;
    check(std::abs(sample(182).time-.15f)<.00001f,"early repeat leaves current strike playing");
    event.tick = 184;
    auto prior = sample(185,1.f);
    auto repeat = sample(186);
    check(repeat.time == 0 && closeMatrix(repeat.travel,prior.travel),"one queued repeat with continuous handoff");
    event.tick = 187;
    sample(187);
    check(sample(191).time > 0 && sample(192).time == 0,"second repeated deadline");
    event.tick = 193;
    sample(193);
    check(sample(198).time == 0,"third repeated deadline");
    event.tick = 199;
    sample(199);
    check(sample(203).time == 0,"fractional schedule avoids drift");
    event.action = Action::Mine;
    check(!sample(204).active,"block mining leaves attack path");
    event = {28,205,Action::Swing};
    check(!sample(205).active,"stale actor cannot trigger");
    event = {42,206,Action::Swing};
    check(!sample(205).active && !sample(206,0,0).active,"invalid timing resets");
    clips::Bank empty;
    check(!punch.update(&empty,event,42,206,0,1).active,"no clip falls back to normal motion");
}
