#include "ClipBank.h"
#include "Equip.h"
#include "Transform.h"
#include "ActionClips.h"
#include "SupportCheck.h"
#include "Traversal.h"
#include <cstdio>
#include <stdexcept>
#include <fstream>
#include <iomanip>

static void checkTraversal(punchy::clips::Bank const& bank) {
    using namespace punchy;
    using T = Traversal;
    auto require = [](bool ok,char const* msg) { if (!ok) throw std::runtime_error(msg); };
    T::Input q{};
    q.ladder = true;
    require(T::select(q)==T::None,"standing against a ladder");
    q.vertical=-.08f;
    require(T::select(q)==T::Down,"descending");
    q.forward=1;
    require(T::select(q)==T::Ladder,"forward takes priority on ladder");
    T overlay;
    for (int i=0; i<5; ++i) overlay.step(bank,q,1);
    require(std::abs(overlay.current.phase-.20)<.0001,"climb speed");
    q.forward=0;
    overlay.step(bank,q,1);
    require(std::abs(overlay.current.phase-.16)<.0001,"reverse climb direction");
    q={};
    q.wet=q.support=true;
    q.side=1;
    require(T::select(q)==T::None,"no swimming while wading");
    q.support=false;
    for (int i=0; i<6; ++i) overlay.step(bank,q,1);
    require(overlay.sample(bank,1,false).weight==1 && overlay.sample(bank,1,true).weight==0,
            "left strafe strokes with right arm only");
    q.immersed=true;
    q.forward=1;
    auto last = overlay.current.phase;
    overlay.step(bank,q,1);
    require(overlay.current.mode==T::Dive &&
        std::abs(overlay.current.phase-last-.03/1.5417)<.0001,"submerging preserves the swim phase");
    q.sprint=true;
    last = overlay.current.phase;
    overlay.step(bank,q,1);
    require(std::abs(overlay.current.phase-last-.05/1.5417)<.0001,"sprint stroke speed");
    q.mainBusy=true;
    overlay.step(bank,q,1);
    require(overlay.sample(bank,1,false).weight==0 && overlay.sample(bank,1,true).weight>0,
            "busy main hand suppresses only its stroke");
    for (int i=0; i<7; ++i) overlay.step(bank,{},1);
    require(overlay.current.mode==T::None,"stopping releases hands");
    q={};
    q.wet=true;
    q.side=.001f;
    q.forward=-.0008f;
    require(!q.waterIntent().any() && T::select(q)==T::None,"resting stick drift");
    q.keys.right=true;
    overlay.step(bank,q,1);
    require(overlay.current.mode==T::Surface && overlay.current.weight[0]==0 &&
            overlay.current.weight[1]>0,"direction key after axis consumption");
    q.side=.002f;
    require(q.waterIntent().left && !q.waterIntent().right,"analog input overrides its own axis");
    q.keys.down=true;
    q.side=0;
    q.keys.right=false;
    require(q.waterIntent().any() && T::select(q)==T::None,"reverse input cancels passive sinking");
    q.keys.left=q.keys.right=true;
    q.immersed=true;
    overlay.step(bank,q,1);
    require(overlay.current.mode==T::Dive && overlay.current.weight[0]>0 &&
            overlay.current.weight[1]>0,"opposite side keys engage both strokes");
    for (auto mode : {T::Ladder,T::Dive,T::Surface}) {
        auto clip = T::find(bank,mode);
        require(clip,"missing traversal clip");
        for (int i=0; i<=512; ++i) {
            float t = float(i)*clip->length/512.f;
            auto right = T::at(*clip,t,false);
            auto left = T::at(*clip,t,true);
            auto sleeve = travelSleeve(right.arm,left.arm);
            auto pos = glm::vec3{5,2,0}+sleeve.shift*glm::vec3{1,-1,1};
            auto model = right.arm * armModelFrame() * glm::translate(glm::mat4{1},pos) *
                glm::mat4(support_test::playerBone(sleeve.turn+glm::vec3{95,48,-115}));
            for (int c=0;c<4;++c)
                require(glm::length(model[c]-(left.arm*armFrame(true))[c])<1.e-5f,"supporting sleeve drift");
            auto palm = T::gripFrame(false)[3];
            require(glm::length(right.arm*palm-right.item*palm)<1.e-5f,"traversal grip drift");
            if (!i) {
                auto origin = glm::inverse(armFrame())*right.arm*armFrame();
                glm::vec3 start = mode==T::Ladder ? glm::vec3{5,6,-7} :
                    glm::vec3{-3,-1,mode==T::Dive ? -3.f : -2.5f};
                require(glm::length(glm::vec3(origin[3])-start)<1.e-5f,"legacy shoulder axes");
            }
        }
    }
    std::puts("PASS reverse climbing, water depth, strafe, sprint and 1539 supporting arm and grip poses");
}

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
    bool const base = bank.clips.size()==224 && bank.keys==38029;
    bool const overlay = bank.clips.size()==237 && bank.keys==40025;
    if (!base && !overlay) return 2;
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
    if (sounds != 60 || commands != (overlay ? 312 : 296) ||
        loops != (overlay ? 50 : 46) || holds != (overlay ? 38 : 35))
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
    std::printf("PASS 1 event-only entry, %d timeline and %d sound cues, hold/loop modes and hidden prop\n",commands,sounds);
    checkTraversal(bank);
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
