#include "Ownership.h"

#include <cstdio>
#include <cstdlib>
#include <limits>
#include <string>

using namespace punchy;

namespace {
void check(bool passed, char const* name) {
    if (!passed) {
        std::fprintf(stderr, "FAIL %s\n", name);
        std::exit(1);
    }
    std::printf("PASS %s\n", name);
}

bool bounded(Pose const& p) {
    return std::abs(p.x) < .22f && std::abs(p.y) < .22f && std::abs(p.z) < .22f &&
           std::abs(p.pitch) < 30 && std::abs(p.yaw) < 30 && std::abs(p.roll) < 30;
}
}

int main() {
    bool weapons = true;
    for (auto tier : {"wooden", "stone", "golden", "iron", "diamond", "netherite"}) {
        std::string base = std::string("epicfight:") + tier + "_";
        for (auto name : {"greatsword", "longsword", "tachi"}) weapons &= gripFor(base + name) == Grip::Blade;
        for (auto name : {"dagger", "spear"}) weapons &= gripFor(base + name) == Grip::General;
    }
    check(weapons && gripFor("epicfight:bokken") == Grip::Blade &&
          gripFor("epicfight:uchigatana") == Grip::Blade, "eligible Epic Fight weapons");
    check(gripFor("epicfight:glove") == Grip::Reserved && gripFor("epicfight:iron_staff") == Grip::Reserved &&
          gripFor("other:iron_dagger") == Grip::Reserved && gripFor("epicfight:extra_tachi") == Grip::Reserved,
          "unsupported families stay with their own renderer");
    HandState hand;
    check(hand.enter(resolve(false, nullptr)), "standalone owns motion");
    hand.swing = {23, 100, Action::Mine};
    check(!hand.enter(resolve(true, nullptr)), "legacy provider owns both modes");
    check(hand.swing.actor == 0, "provider load clears mining hint");
    check(hand.enter(resolve(true, [] { return 0; })), "build resumes motion");
    hand.swing = {23, 100, Action::Place};
    check(hand.enter(Owner::Build) && hand.swing.action == Action::Place, "stable owner preserves action");
    check(!hand.enter(resolve(true, [] { return 1; })), "combat owns both hands");
    check(!hand.enter(resolve(true, [] { return -1; })), "unknown mode conservatively yields");
    check(hand.enter(Owner::Build) && hand.swing.action == Action::Swing, "build cannot replay old placement");
    check(hand.enter(resolve(false, nullptr)), "unload resumes standalone");
    check(gripFor("") == Grip::Fist && gripFor("minecraft:air") == Grip::Fist, "empty hand");
    check(gripFor("minecraft:wooden_sword") == Grip::Blade &&
          gripFor("minecraft:iron_pickaxe") == Grip::Pick && gripFor("minecraft:mace") == Grip::Hammer &&
          gripFor("minecraft:stone_axe") == Grip::Hammer && gripFor("minecraft:golden_hoe") == Grip::Shovel &&
          gripFor("minecraft:diamond_shovel") == Grip::Shovel && gripFor("minecraft:stone") == Grip::General,
          "tool families");
    check(gripFor("minecraft:filled_map") == Grip::Reserved && gripFor("minecraft:bow") == Grip::Reserved &&
          gripFor("minecraft:shield") == Grip::Reserved && gripFor("mod:iron_sword") == Grip::Reserved,
          "special and foreign items");
    Swing mining{52, 100, Action::Mine};
    check(mining.forFrame(52, 112) == Action::Mine && mining.forFrame(52, 113) == Action::Swing &&
          mining.forFrame(12, 102) == Action::Swing && mining.forFrame(52, 99) == Action::Swing,
          "source expires across owner change, time and rewind");
    check(phase(.75f, 0, .5f) == .875f && phase(.875f, .125f, .75f) == .0625f, "swing wrap");
    Frame f;
    check(sample(f) == Pose{}, "initial rest");
    f.previousSwing = f.swing = .39f;
    auto punch = sample(f);
    check(punch.z < -.13f && punch.x < 0 && punch.roll < 0, "forward punch");
    f.grip = Grip::Blade;
    check(sample(f).x < punch.x && sample(f).roll < punch.roll, "blade arc");
    f.grip = Grip::Pick;
    f.action = Action::Mine;
    auto pick = sample(f);
    check(pick.pitch < -10 && pick.y < -.04f, "pick impact");
    f.grip = Grip::Shovel;
    check(sample(f).x < pick.x, "digging arc");
    f.grip = Grip::Hammer;
    check(sample(f).pitch < pick.pitch, "heavy impact");
    f.action = Action::Place;
    auto place = sample(f);
    f.action = Action::Interact;
    check(place.z < sample(f).z && place.roll == 0, "placement and interaction reach");
    f.action = Action::Throw;
    check(sample(f).z < place.z, "throw reach");
    f.grip = Grip::Reserved;
    f.speed = .17f;
    check(sample(f) == Pose{}, "reserved pass stays unchanged");
    f = {};
    f.previousHeight = 1;
    f.height = 0;
    f.partial = .5f;
    check(sample(f).roll == -4.5f, "equip interpolation");
    f = {};
    f.previousSwing = .84f;
    f.partial = 1.f;
    auto end = sample(f);
    f = {};
    f.tick = 1;
    check(end == sample(f), "last swing frame returns to locomotion");
    auto idle = sample(f);
    f.speed = .2f;
    auto walk = sample(f);
    f.sprint = true;
    auto run = sample(f);
    check(idle != walk && walk != run, "idle, walk and sprint");
    f.tick = 204;
    (void)sample(f);
    f.tick = 1;
    check(sample(f) == run && sample(f) == run, "seek and repeat are deterministic");
    f.tick = 2'000'000'000;
    auto late = sample(f);
    f.partial = .5f;
    check(sample(f) != late, "long session sub-tick precision");
    f.partial = std::numeric_limits<float>::quiet_NaN();
    check(sample(f) == Pose{}, "invalid interpolation fails closed");
    f = {};
    f.speed = std::numeric_limits<float>::infinity();
    check(sample(f) == Pose{}, "invalid velocity fails closed");
    bool ok = true;
    for (auto grip : {Grip::Fist, Grip::Blade, Grip::Pick, Grip::Shovel, Grip::Hammer, Grip::General})
        for (auto act : {Action::Swing, Action::Mine, Action::Interact, Action::Place, Action::Throw})
            for (int i = 0; i < 1000; ++i) {
                float t = (i % 100) / 100.f;
                ok &= bounded(sample({i, t, .3f, true, grip, act, t, t, 0.f, 1.f}));
            }
    check(ok, "30,000 sampled poses stay within translation and rotation limits");
}
