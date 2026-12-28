#include "ClipBank.h"
#include "SupportCheck.h"
#include <cstdio>
#include <stdexcept>
#include <fstream>
#include <iomanip>

int main(int argc, char** argv) try {
    using namespace punchy::clips;
    if (argc != 2) return 1;
    auto bank = Bank::read(argv[1]);
    if (bank.clips.size() != 224 || bank.keys != 38029) return 2;
    for (bool pick : {false, true}) {
        auto const& inspect = bank.clips.at(pick ? "new_inspect_pickaxe_right" : "new_inspect_right");
        if (inspect.tracks[LeftArm].rotation.empty()) throw std::runtime_error("Missing left-arm inspection track");
        auto player = firstPersonFrame();
        auto palm = glm::vec3{0,-.206f,-.018f} + .05859375f * (player *
            (glm::vec3{-8.5f,12,12} + support_test::playerBone({95,48,-115}) * glm::vec3{1,8,0}));
        for (int i = 0; i < 2049; ++i) {
            float t = std::lerp(pick ? .7083f : 3.7917f, pick ? 12.f : 9.0417f, float(i)/2049.f);
            auto raw = rebase(bank.sample(inspect, t, false), bank.rig.sides[0], false);
            auto main = frameInspection(raw);
            auto left = rebase(bank.sample(inspect, t, true), bank.rig.sides[1], true);
            auto off = frameSupport(raw, main, left);
            auto arm = alignSupport(off.arm);
            constexpr glm::vec4 l{.675f,-.55f,.96f,1}, r{-.675f,-.55f,.96f,1};
            auto actual = arm * glm::vec4(palm,1);
            auto diamond = supportProp(off, false);
            if (glm::length(diamond * glm::vec4(8,-8,0,1) - off.item*l) > 1.e-5f)
                throw std::runtime_error("Incorrect sprite centre");
            auto ore = supportProp(off, true);
            if (glm::length(ore[3] - off.item*l) > 1.e-5f)
                throw std::runtime_error("Incorrect block centre");
            if (!support_test::follows(main.arm, arm) ||
                glm::length((actual - main.arm*r) - (left.arm*l - raw.arm*r)) > 1.e-5f ||
                glm::length((off.item*l - actual) - (left.item*l - left.arm*l)) > 1.e-5f)
                throw std::runtime_error("Supporting sleeve left its track at " + std::to_string(t));
        }
    }
    std::puts("PASS 4098 sword and pickaxe support poses, relative wrist and prop offsets");
    std::ofstream check("build/pose-check.tsv");
    check << std::setprecision(9);
    unsigned samples = 0;
    for (auto const& [name, clip] : bank.clips) {
        if (!clip.renderable) std::printf("QUARANTINE %s\n",name.c_str());
        for (bool left : {false, true}) {
            auto side = bank.rig.sides[left];
            Channels bind;
            auto rest = bind.local(0, side.shoulder, side.rest);
            for (unsigned k = 0; k <= 60; ++k) {
                float t = clip.length * float(k) / 60.f;
                auto hand = bank.sample(clip, t, left);
                for (auto matrix : {hand.arm, hand.item})
                    for (int i = 0; i < 4; ++i)
                        for (int j = 0; j < 4; ++j)
                            if (!std::isfinite(matrix[i][j])) throw std::runtime_error(name);
                if (k % 10 == 0) {
                    check << name << '\t' << left << '\t' << t;
                    for (auto endpoint : {side.wrist, side.wrist + glm::vec3{1.5f,-.4f,-9.5f}}) {
                        auto p = hand.item * rest * glm::vec4(endpoint, 1);
                        check << '\t' << p.x << '\t' << p.y << '\t' << p.z;
                    }
                    check << '\n';
                }
                ++samples;
            }
        }
    }
    if (!check) return 3;
    std::printf("PASS %zu clips %zu keys %u finite two-sided pose samples\n",bank.clips.size(),bank.keys,samples);
} catch(std::exception const& e) {
    std::fprintf(stderr,"%s\n",e.what());
    return 4;
}
