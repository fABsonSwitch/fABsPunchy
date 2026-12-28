#include "Timeline.h"
#include "Ownership.h"
#include <cstdio>
#include <cstdlib>
#include <limits>

using namespace punchy;
namespace {
void check(bool ok, char const* name) {
    if (!ok) {
        std::fprintf(stderr, "FAIL %s\n", name);
        std::exit(1);
    }
    std::printf("PASS %s\n", name);
}
}

int main() {
    HandState hand;
    Selection key{44, 0, 2, 69};
    hand.enter(Owner::Build, key, 100);
    hand.accept({44, 100, Action::Mine});
    hand.accept({44, 108, Action::Mine});
    check(hand.swing.firstTick == 100, "held mining keeps one timeline");
    hand.accept({44, 117, Action::Mine});
    check(hand.swing.firstTick == 117, "mining gap starts a fresh lead");
    hand.enter(Owner::Moves, key, 119);
    hand.enter(Owner::Build, key, 120);
    check(!hand.swing.actor, "Moves handoff clears pending actions");
    auto resets = [&](Selection next, int tick) {
        hand.enter(Owner::Build, key, 200);
        hand.accept({44, 200, Action::Mine});
        hand.enter(Owner::Build, next, tick);
        return !hand.swing.actor;
    };
    check(resets({45, 0, 2, 69}, 201), "actor change");
    check(resets({44, 1, 2, 69}, 201), "dimension change");
    check(resets({44, 0, 3, 69}, 201), "same item in a different slot");
    check(resets({44, 0, 2, 70}, 201), "new item in the same slot");
    check(resets(key, 199), "backward seek");

    Frame frame;
    frame.sway = false;
    frame.sprint = true;
    frame.speed = .21f;
    frame.tick = 106;
    check(sample(frame) == Pose{}, "Moves sway claim suppresses only idle and gait");
    Swing punch{44, 100, Action::Swing};
    auto recoil = sampleAction(frame, punch, 44);
    check(recoil.roll > 2 && recoil.y < 0, "punch recovery after contact");
    check(sampleAction(frame, punch, 43) == Pose{}, "skip stale actor recoil");
    frame.tick = 117;
    check(sampleAction(frame, punch, 44) == Pose{}, "punch returns at the authored playback speed");
    frame.tick = 125;
    check(sampleAction(frame, punch, 44) == Pose{}, "punch resolved after 1.2083 seconds");
    frame.tick = 106;
    frame.swing = frame.previousSwing = .4f;
    check(sampleAction(frame, punch, 44).z < -.12f, "Moves sway claim retains attack");
    frame.swing = frame.previousSwing = 0;
    Swing mine{44, 106, Action::Mine, 100};
    frame.grip = Grip::Pick;
    auto pick = sampleAction(frame, mine, 44);
    check(std::abs(mineTiming(Grip::Pick).loop - .28846154f) < .00001f &&
          std::abs(mineTiming(Grip::Shovel).loop - .4347826f) < .00001f,
          "mining cycles use tool-specific playback speeds");
    frame.grip = Grip::Shovel;
    check(pick.z < sampleAction(frame, mine, 44).z, "pick and digging have different lead times");
    frame.tick = 118;
    auto settle = sampleAction(frame, mine, 44);
    check(settle.z < 0 && settle == sampleAction(frame, mine, 44), "mining return remains stable while paused");
    frame.tick = 140;
    check(sampleAction(frame, mine, 44) == Pose{}, "mining release completes");
    frame.tick = 110;
    frame.speed = std::numeric_limits<float>::infinity();
    check(sampleAction(frame, mine, 44) == Pose{}, "invalid frame skips timed layers");

    check(sampleUse(Use::Eat, 32, 32, 0) == Pose{} && sampleUse(Use::Drink, 32, 1, 1) == Pose{},
          "item use starts and finishes neutral");
    check(sampleUse(Use::None, 32, 10, .5f) == Pose{} && sampleUse(Use::Eat, 0, 0, 0) == Pose{} &&
          sampleUse(Use::Drink, 32, 33, 0) == Pose{}, "unsupported and inconsistent use stays native");
    check(sampleUse(Use::Drink, 32, 16, .4f, .5f) != sampleUse(Use::Drink, 32, 16, .4f),
          "speed slider changes consumption motion");
    auto bite = sampleUse(Use::Eat, 32, 16, .4f);
    auto drink = sampleUse(Use::Drink, 32, 16, .4f);
    check(bite.roll < 0 && drink.roll > 0, "food and drink gestures differ");
    check(sampleUse(Use::Eat, 8, 4, 0) != Pose{}, "quick food has a full gesture");
}
