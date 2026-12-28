#include "ClipBank.h"
#include "Equip.h"
#include "Transform.h"
#include "ActionClips.h"
#include "SupportCheck.h"
#include <cstdio>
#include <stdexcept>
#include <fstream>
#include <iomanip>

static void checkActions(punchy::clips::Bank const& bank) {
    using namespace punchy;
    using namespace punchy::clips;
    auto sample = [&](std::string_view id, Swing event, int tick, float alpha = 0.f, float rate = 1.f) {
        Frame frame{tick, alpha, 0.f, false, gripFor(id)};
        return actionPose(bank, frame, event, 11, id, rate);
    };
    Swing punch{11, 100, Action::Swing};
    auto strike = sample("", punch, 104, .5f);
    if (strike.clip != &bank.clips.at("new_punch_attack") || std::abs(strike.time - .3375f) > .00001f ||
        sample("", punch, 117).clip || sample("", punch, 109, 0, 2.f).clip ||
        sample("", punch, 99).clip || sample("", {12,100,Action::Swing}, 100).clip ||
        sample("", {11,100,Action::Place}, 101).clip || sample("", punch, 100, 0, 0).clip)
        throw std::runtime_error("Punch timing or ownership");
    Swing mine{11, 100, Action::Mine};
    if (sample("minecraft:iron_sword", mine, 100).clip ||
        sample("epicfight:iron_longsword", mine, 100).clip || sample("mod:custom_axe", mine, 100).clip)
        throw std::runtime_error("Unexpected mining override");
    auto stroke = [&](std::string_view id, std::string prefix) {
        auto& start = bank.clips.at(prefix + "_start");
        auto& loop = bank.clips.at(prefix + "_loop");
        auto& end = bank.clips.at(prefix + "_end");
        if (sample(id, mine, 100).clip != &start || sample(id, {11,118,Action::Mine,100}, 118).clip != &loop ||
            sample(id, mine, 117).clip != &end || sample(id, mine, 150).clip)
            throw std::runtime_error("Phase selection: " + prefix);
        auto previous = sample(id, {11,118,Action::Mine,100}, 117);
        if (previous.clip) throw std::runtime_error("Future mining event");
        auto before = sample(id, mine, 107, 1);
        auto repeat = sample(id, {11,108,Action::Mine,100}, 108);
        if (repeat.clip != before.clip || repeat.time != before.time)
            throw std::runtime_error("Repeated input restarted the stroke");
    };
    stroke("", "new_punch");
    stroke("minecraft:iron_axe", "new_mining_sideways");
    stroke("minecraft:diamond_shovel", "new_mining_digging");
    stroke("minecraft:iron_pickaxe", "new_mining_forward");
    stroke("minecraft:netherite_hoe", "new_mining_forward");
    stroke("minecraft:mace", "new_mining_forward");
    std::puts("PASS punching and 6 mining routes, repeat boundaries, exclusions and recovery");
}

int main(int argc, char** argv) try {
    using namespace punchy::clips;
    if (argc != 2) return 1;
    auto bank = Bank::read(argv[1]);
    if (bank.clips.size() != 224 || bank.keys != 38029) return 2;
    if (bank.eventsOnly.size() != 1 || bank.eventsOnly.at("new_inspect_spear").renderable ||
        bank.eventsOnly.at("new_inspect_spear").cues.size() != 1)
        throw std::runtime_error("Missing event-only spear entry");
    int sounds = 0, commands = 0, loops = 0, holds = 0;
    for (auto const* collection : {&bank.clips, &bank.eventsOnly}) {
        for (auto const& [name, entry] : *collection) {
            loops += entry.loop;
            holds += entry.holdLast;
            float last = -1;
            for (auto const& cue : entry.cues) {
                if (cue.time < last || cue.time > entry.length)
                    throw std::runtime_error("Cue ordering: " + name);
                last = cue.time;
                if (cue.kind == Cue::Sound) ++sounds;
                else ++commands;
            }
        }
    }
    if (sounds != 60 || commands != 296 || loops != 46 || holds != 35)
        throw std::runtime_error("Incomplete timeline or loop metadata");
    auto const& pet = bank.clips.at("hamster_pet");
    for (float t : {11.0417f, 11.05f, 11.0833f, 11.25f, 11.375f, 11.45f, 11.5f}) {
        auto left = bank.sample(pet,t,true);
        auto right = bank.sample(pet,t,false);
        auto visible = t <= 11.0417f || t >= 11.5f;
        if (left.itemVisible != visible || !right.itemVisible || glm::length(left.item[3]) > 1000.f ||
            rebase(left,bank.rig.sides[1],true).itemVisible != visible)
            throw std::runtime_error("Unsafe off-screen item transform");
    }
    std::puts("PASS 1 event-only entry, 296 timeline and 60 sound cues, hold/loop modes and hidden prop");
    checkActions(bank);
    {
        using namespace punchy;
        auto const& out = bank.clips.at("hand_out");
        auto const& in = bank.clips.at("hand_in");
        if (out.speed != 2 || in.speed != 2 || out.length != .375f || in.length != 2)
            throw std::runtime_error("Equip timeline changed");
        auto palm = palmPosition(armModelFrame());
        auto grip = glm::vec4(palm,1);
        auto pose = [&](Clip const& clip, float time) {
            return equipFrame(bank.sample(clip,time,false),palm);
        };
        auto end = pose(out,out.length).arm;
        auto begin = pose(in,0).arm;
        for (int i=0; i<4; ++i)
            if (glm::length(end[i]-begin[i])>1.e-4f)
                throw std::runtime_error("Hand jumps at stack replacement");
        for (auto clip : {&out,&in}) {
            for(int i=0; i<=2048; ++i) {
                auto hand = pose(*clip,clip->length*i/2048.f);
                if (!(glm::length((hand.item-hand.arm)*grip) < 1.e-5f))
                    throw std::runtime_error("Lost palm contact");
            }
        }
        std::puts("PASS 4098 equip poses, shared wrist boundary and 2x timeline");
    }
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
        if (!clip.renderable) throw std::runtime_error("Quarantined " + name);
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
                {
                    check << name << '\t' << left << '\t' << t;
                    if (!hand.itemVisible) check << "\thidden";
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
