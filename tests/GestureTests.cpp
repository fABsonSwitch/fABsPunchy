#include "Gesture.h"
#include <cstdio>
#include <cstdlib>
#include <limits>

using namespace punchy;
namespace {
void check(bool ok, char const* message) {
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", message);
    if (!ok) std::exit(1);
}
bool near(float a, float b) { return std::abs(a - b) < .00001f; }
bool bounded(Pose p) {
    return std::abs(p.x) < .4f && std::abs(p.y) < .4f && std::abs(p.z) < .4f &&
        std::abs(p.pitch) < 70.f && std::abs(p.yaw) < 70.f && std::abs(p.roll) < 70.f;
}
}

int main() {
    Gesture gesture;
    Selection key{12, 0, 1, 4};
    auto press = [&](int tick, bool i, bool j, bool allowed = true, Owner owner = Owner::Build, bool rework = false) {
        return gesture.update(owner, key, -1, tick, Grip::Blade, Grip::Fist, i, j, allowed, rework);
    };
    auto rework = press(10, false, false, true, Owner::Build, true);
    check(rework.style == InspectStyle::Rework && near(rework.seconds(), 17.386364f), "reworked sword timing");
    check(press(11, false, false, true, Owner::Build, true).start == 10, "rework hold does not restart");
    check(!press(12, false, false, true, Owner::Combat, true).actor &&
          !press(13, false, false, true, Owner::Build, true).actor, "rework held through combat cannot restart");
    gesture = {};
    check(press(9, true, true, true, Owner::Build, true).style == InspectStyle::General,
          "general wins simultaneous input");
    gesture = {};
    auto modern = press(10, true, false);
    check(modern.actor == 12 && !modern.offhand && modern.style == InspectStyle::General &&
          near(modern.seconds(), 10.227273f), "general inspection timing");
    check(press(19, true, false).start == 10 && press(23, false, false).start == 10, "held key and release preserve start");
    auto classic = press(25, false, true);
    check(classic.style == InspectStyle::Classic && near(classic.seconds(), 9.95835f), "classic sword timing");
    check(!press(26, false, true, false).actor && !press(27, false, true).actor, "menu and input held during return");
    press(28, false, false);
    press(29, true, false);
    gesture.cancel();
    check(!press(30, true, false).actor, "swing cancels with no autorepeat");
    for (auto owner : {Owner::Combat, Owner::Legacy, Owner::Moves}) {
        press(31, false, false);
        press(32, true, false);
        check(!press(33, true, false, true, owner).actor && !press(34, true, false).actor,
              "provider claim clears inspect and held key");
    }
    press(36, false, false);
    press(37, true, false);
    check(!press(36, false, false).actor, "rewind clears inspect");
    press(40, true, false);
    ++key.slot;
    check(!press(41, false, false).actor, "same sword slot switch clears inspect");
    press(42, true, false);
    check(!gesture.update(Owner::Build, key, 5, 43, Grip::Blade, Grip::General, false, false, true).actor,
          "second hand change clears inspection");
    check(!gesture.update(Owner::Build, key, 5, 44, Grip::Pick, Grip::General, true, false, true).actor,
          "no sword stays native");
    gesture = {};
    auto off = gesture.update(Owner::Idle, {12,0,0,-1}, 4, 10, Grip::Fist, Grip::Blade, true, false, true);
    check(off.actor && off.offhand && off.style == InspectStyle::General, "offhand blade receives inspection");
    auto offRework = gesture.update(Owner::Idle, {12,0,0,-1}, 4, 10, Grip::Fist, Grip::Blade, true, false, true, true);
    check(offRework.offhand && offRework.style == InspectStyle::Rework, "rework has an independent rising edge");
    check(!gesture.update(Owner::Idle, key, 5, 11, Grip::Blade, Grip::Reserved, false, true, true).actor,
          "reserved second hand stays native");
    gesture = {};
    check(!gesture.update(Owner::Idle, key, 5, 12, Grip::Blade, Grip::Blade, true, false, true).offhand,
          "main blade takes priority with two swords");

    settings::Config cfg;
    Frame frame;
    frame.tick = 36;
    frame.grip = Grip::Blade;
    frame.sway = false;
    MotionInput input{};
    auto pose = [&](Inspection inspect = {}, bool other = false, bool left = false) {
        return sampleHand(frame, {}, 12, cfg, input, inspect, other, left);
    };
    auto held = pose(modern);
    check(held.x < -.1f && held.y > .05f && held != pose(classic) && held != pose(rework) &&
          pose(classic) != pose(rework), "three distinct sword gestures");
    check(pose(off, true, true) == forSide(held, true) && pose(off) == Pose{}, "left sword mirrors the right grip");
    frame.grip = Grip::Fist;
    check(pose(modern, true, true) == Pose{}, "empty hand stays hidden before the general support window");
    frame.tick = 100;
    auto support = pose(modern, true, true);
    check(support.x > .1f && support != forSide(held, true) && pose(off) == forSide(support, true),
          "free hand supports the blade independently");
    check(pose(rework, true, true) == Pose{}, "rework keeps empty support hidden");
    frame.tick = 175;
    check(pose(modern, true, true) == Pose{}, "empty hand withdraws after the general support window");
    frame.tick = 100;
    frame.grip = Grip::General;
    check(pose(modern, true, true) == Pose{}, "occupied support hand keeps its item");
    frame.grip = Grip::Blade;
    frame.tick = 10;
    check(pose(modern) == Pose{}, "inspection starts neutral");
    frame.tick = 214;
    frame.partial = .5f;
    check(modern.progress(frame, 1.f) < 1.f, "inspection includes the final fractional tick");
    frame.tick = 215;
    check(modern.progress(frame, 1.f) == 1.f && pose(modern) == Pose{}, "general inspection respects its clip rate");
    frame.tick = 357;
    check(rework.progress(frame, 1.f) < 1.f, "rework is still running after seventeen seconds");
    frame.tick = 358;
    check(rework.progress(frame, 1.f) == 1.f && pose(rework) == Pose{}, "rework uses the full timeline");
    frame.tick = 225;
    check(pose(classic) == Pose{}, "classic inspection finishes");
    frame.tick = 62;
    frame.partial = 0.f;
    cfg.animationSpeed = 2.75f;
    check(pose(modern) == held, "half speed samples the same motion at double age");
    cfg = {};
    frame.tick = 36;
    check(pose(modern) == held && pose(modern) == held, "repeated render and seek preserve pose");
    cfg.enableMod = false;
    check(pose(modern) == Pose{}, "master switch suppresses gesture");
    cfg = {};
    frame = {};
    frame.tick = 4;
    auto idle = pose();
    cfg.enableSway = false;
    check(idle != Pose{} && pose() == Pose{}, "idle sway can be disabled");
    frame.speed = .2f;
    auto walk = pose();
    cfg.enableCustomWalk = false;
    check(walk != Pose{} && pose() == Pose{}, "walking switch");
    frame.sprint = true;
    auto sprint = pose();
    auto opposite = pose({}, true, true);
    check(near(opposite.z, -sprint.z) && near(opposite.y, sprint.y), "alternating sprint and synchronized vertical bob");
    cfg.sprintArmSwingIntensity = -1.f;
    check(near(pose().z, -sprint.z), "negative intensity reverses swing");
    cfg.sprintArmSwingIntensity = 0.f;
    check(pose() == Pose{}, "zero intensity removes sprint motion");
    cfg.sprintArmSwingIntensity = 1.f;
    cfg.sprintArmSwingSpeed = 1.f;
    frame.tick = 2;
    check(pose() == sprint, "sprint pace offset");
    cfg.enableSprintArmSwing = false;
    check(pose() == Pose{}, "sprint switch");
    input = {.24f, 15.f, -9.f};
    check(pose() != Pose{}, "camera and vertical lag");
    input.yawDelta = -345.f;
    auto wrapped = pose();
    input.yawDelta = 15.f;
    check(wrapped == pose(), "yaw wrap avoids full-circle impulse");
    cfg.disableArmPhysics = true;
    check(pose() == Pose{}, "physics switch");
    auto verify = [&](MotionInput motion, bool settings::Config::* flag) {
        input = motion;
        auto action = pose();
        cfg.*flag = false;
        check(action != Pose{} && pose() == Pose{}, "movement-specific animation toggle");
        cfg.*flag = true;
    };
    verify({-.6f, 0.f, 0.f, true}, &settings::Config::enableFallArmAnimation);
    verify({.1f, 0.f, 0.f, false, true}, &settings::Config::enableClimbAnimation);
    verify({0.f, 0.f, 0.f, false, false, true}, &settings::Config::enableSwimAnimation);
    verify({0.f, 0.f, 0.f, false, false, false, true}, &settings::Config::enableCrawlAnimation);
    frame.sway = false;
    check(pose() == Pose{}, "Moves suppresses traversal sway");
    frame.swing = frame.previousSwing = .4f;
    check(pose().z < -.1f, "Moves retains explicit contact");
    input.vertical = std::numeric_limits<float>::quiet_NaN();
    check(pose() == Pose{}, "invalid velocity fails closed");
    frame = {};
    cfg = {};
    frame.sprint = true;
    frame.grip = Grip::Blade;
    frame.speed = .25f;
    bool safe = true;
    for (auto clip : {modern, rework, classic}) {
        for (int i = 0; i < 9000; ++i) {
            frame.tick = clip.start + i / 20;
            frame.partial = float(i % 20) / 20.f;
            input = {.4f, 20.f, 12.f};
            safe &= bounded(pose(clip));
        }
    }
    check(safe, "27,000 inspection poses bounded during movement");
}
