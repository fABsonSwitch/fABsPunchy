#include "ClipBank.h"
#include <cstdio>
#include <stdexcept>
#include <fstream>
#include <iomanip>

int main(int argc, char** argv) try {
    using namespace punchy::clips;
    if (argc != 2) return 1;
    auto bank = Bank::read(argv[1]);
    if (bank.clips.size() != 224 || bank.keys != 38029) return 2;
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
