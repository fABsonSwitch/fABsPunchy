#include "Crawl.h"
#include <cstdio>
#include <cstdlib>

using namespace punchy;

static void check(bool ok, char const* label) {
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", label);
    if (!ok) std::exit(1);
}
static bool nearValue(float a, float b) { return std::abs(a - b) < .00001f; }

int main(int argc, char** argv) {
    if (argc != 2) {
        std::fprintf(stderr, "Supply the extracted Punchy 3.2d first directory\n");
        return 2;
    }
    auto const bank = clips::Bank::read(argv[1]);
    auto const& clip = bank.clips.at("crawl");
    check(!clip.v2 && nearValue(clip.length, 3.4167f) &&
          !bank.clips.contains("crawl_backward") && !bank.clips.contains("crawl_left") &&
          !bank.clips.contains("crawl_right"), "single legacy crawl loop");

    Crawl state;
    auto tick = [&](bool crawling = true, bool grounded = true, bool empty = false) {
        state.step(&bank, crawling, grounded, 0, 0, 0, 0, 0, empty, true);
    };
    tick(true, false);
    check(!state.sample(1,false).active, "crawl requires ground on entry");
    tick();
    auto start = state.sample(1,false);
    check(start.active && start.weight == 1 && nearValue(start.arm[3].y, 7.6f) &&
          nearValue(start.arm[1].z, std::sin(glm::radians(22.f))) &&
          nearValue(state.sample(1,true).arm[2].x, 1.f), "legacy lift axes and opposite empty palm");
    tick(true,true,true);
    check(nearValue(state.sample(1,false).arm[2].x, 0), "item change starts at previous palm angle");
    for (int i = 0; i < 3; ++i) tick(true,true,true);
    check(nearValue(state.sample(.5f,false).arm[2].x, -std::sqrt(.5f)), "palm halfway through turn");
    for (int i = 0; i < 2; ++i) tick(true,true,true);
    check(nearValue(state.sample(1,false).arm[2].x, -1.f), "empty palm finishes in five ticks");

    Crawl back, side, moving;
    back.step(&bank,true,true,-1,0,0,-.05f,0,false,true);
    side.step(&bank,true,true,0,1,.05f,0,0,false,true);
    moving.step(&bank,true,true,1,0,-.05f,0,90,false,true);
    constexpr float first = .015860252f; // .6 * .05 blocks / (.55361052 blocks/s * 3.4167 s)
    check(nearValue(back.cycle(.5f),1-first*.5f) && nearValue(moving.cycle(1),first) &&
          side.cycle(1)==0, "reverse seam, yaw and strafe fallback");
    for (int i = 0; i < 15; ++i) moving.step(&bank,true,true,1,0,0,0,0,false,true);
    check(moving.cycle(0)==moving.cycle(1) && moving.cycle(1)>first, "motion eases to rest against wall");
    for (int i = 0; i < 6; ++i) tick(true,false);
    check(state.sample(1,true).weight == 1, "six airborne ticks allowed");
    tick(true,false);
    tick(false);
    tick(false);
    auto right = state.sample(.5f,false), left = state.sample(.5f,true);
    check(nearValue(right.weight,.5f) && nearValue(right.arm[3].y,3.8f) && !right.withdraw &&
          left.withdraw && nearValue(left.drop,.6f), "exit fades main arm and lowers empty support");
    for (int i = 0; i < 3; ++i) tick(false);
    check(!state.sample(0,false).active, "exit completes after five ticks");
    state.step(&bank,true,true,1,0,0,.05f,0,false,false);
    state.step(&bank,false,true,0,0,0,0,0,false,false);
    check(!state.sample(.5f,true).withdraw, "occupied offhand fades normally");
    tick();
    check(state.cycle(1)==0 && state.sample(1,true).weight==1, "reentry resets phase during exit");
    state.step(nullptr,true,true,0,0,0,0,0,false,false);
    check(!state.sample(1,false).active, "bank removal clears pose");
}
