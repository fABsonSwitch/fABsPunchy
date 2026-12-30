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
    check(!gesture.update(Owner::Build, key, 5, 44, Grip::Hammer, Grip::General, true, false, true).actor,
          "unsupported tool stays native");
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
    check(modern.clipName() == "new_inspect_right" && off.clipName() == "new_inspect_left" &&
          rework.clipName() == "sword_inspect_rework_right" && offRework.clipName() == "sword_inspect_rework_left" &&
          classic.clipName() == "sword_inspect_old" && Inspection{}.clipName().empty(),
          "sword and trigger actions resolve their distinct clip names");

    auto dispatch = [](std::string_view main, std::string_view other = {}, bool general = true,
                       bool old = false, bool alternate = false, Owner owner = Owner::Build) {
        return Gesture{}.update(owner, {12,0,1,main.empty() ? -1 : 4}, other.empty() ? -1 : 5, 10,
            gripFor(main), gripFor(other), general, old, true, alternate, main, other);
    };
    constexpr auto pickaxe = "minecraft:diamond_pickaxe";
    constexpr auto horn = "minecraft:goat_horn";
    constexpr auto flower = "minecraft:golden_dandelion";
    check(Gesture{}.update(Owner::Build, {12,0,1,-832}, -1, 10, Grip::General, Grip::Fist,
        true, false, true, false, flower).style == InspectStyle::GoldenDandelion,
        "a negative block item ID still selects the flower inspection");
    constexpr auto sword = "minecraft:iron_sword";
    auto pick = dispatch(pickaxe);
    auto leftPick = dispatch("minecraft:stick", pickaxe);
    check(pick.style == InspectStyle::Pickaxe && !pick.offhand && near(pick.seconds(), 12.651545f) &&
          pick.clipName() == "new_inspect_pickaxe_right" && leftPick.offhand &&
          leftPick.clipName() == "new_inspect_pickaxe_left", "general inspection selects the pickaxe by hand");
    auto sounding = dispatch(horn);
    auto golden = dispatch(flower);
    check(sounding.style == InspectStyle::Horn && sounding.clipName() == "use_horn" &&
          near(sounding.seconds(), 2.6666667f) && dispatch("", horn).offhand,
          "goat horn uses its unsuffixed inspection clip");
    check(golden.style == InspectStyle::GoldenDandelion && golden.clipName() == "golden_dandelion_inspect" &&
          near(golden.seconds(), 6.5f), "golden dandelion uses its explicit item action");
    check(!dispatch("minecraft:dandelion").actor && !dispatch("minecraft:horn").actor &&
          !dispatch("minecraft:diamond").actor && !dispatch("minecraft:iron_spear").actor &&
          !dispatch("epicfight:iron_spear").actor && !dispatch("custom:goat_horn").actor,
          "unmapped items never acquire inspection by substring or unused clip name");
    for (auto item : {pickaxe, horn, flower}) {
        check(!dispatch(item, "", false, true).actor && !dispatch("", item, false, false, true).actor,
              "sword-only keys cannot activate this non-sword");
    }
    auto pair = dispatch(pickaxe, sword);
    auto pairedOld = dispatch(pickaxe, sword, false, true);
    auto pairedRework = dispatch(pickaxe, sword, false, false, true);
    check(pair.style == InspectStyle::Pickaxe && !pair.offhand && pairedOld.offhand &&
          pairedOld.style == InspectStyle::Classic && pairedRework.offhand &&
          pairedRework.style == InspectStyle::Rework, "each key chooses an eligible hand in mixed equipment");
    check(!dispatch(pickaxe, "minecraft:shield").actor && !dispatch("minecraft:bow", horn).actor &&
          !dispatch(pickaxe, "", true, false, false, Owner::Combat).actor &&
          !dispatch(horn, "", true, false, false, Owner::Moves).actor &&
          !dispatch(flower, "", true, false, false, Owner::Legacy).actor,
          "new actions respect reserved hands and provider ownership");
    gesture = {};
    auto direct = [&](int tick, std::string_view item, bool i, bool j) {
        return gesture.update(Owner::Idle, key, -1, tick, Grip::General, Grip::Fist, i, j, true, false, item);
    };
    check(direct(10, horn, true, false).style == InspectStyle::Horn &&
          direct(11, horn, false, true).start == 10 && !direct(12, flower, false, false).actor,
          "irrelevant key leaves an active gesture intact and changed action cancels it");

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
    frame.grip = Grip::Pick;
    check(pose(pick) == pose() && motion_detail::inspectPose(pick.style, .3f, true) == Pose{},
          "missing non-sword animation data never falls through to the classic sword");
    frame.grip = Grip::Blade;
    for (auto action : {pick, sounding, golden}) {
        frame.tick = action.start + int(action.seconds() * 20.f);
        check(action.progress(frame, 1.f) <= 1.f && near(action.progress(frame, .5f), action.progress(frame, 1.f) / 2),
              "non-sword inspection follows the configured animation rate");
        ++frame.tick;
        check(action.progress(frame, 1.f) == 1.f, "non-sword inspection ends on its own timeline");
    }
    frame.tick = 36;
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
    check(pose() == Pose{}, "negative intensity removes sprint motion");
    cfg.sprintArmSwingIntensity = 0.f;
    check(pose() == Pose{}, "zero intensity removes sprint motion");
    cfg.sprintArmSwingIntensity = 1.f;
    cfg.sprintArmSwingSpeed = -1.f;
    auto paused = pose();
    frame.tick = 94;
    check(pose() == paused, "minimum sprint speed stops the cycle");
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
    verify({-.4f, 0.f, 0.f, true, true}, &settings::Config::enableClimbAnimation);
    verify({-.4f, 0.f, 0.f, true, false, true}, &settings::Config::enableSwimAnimation);
    verify({-.4f, 0.f, 0.f, true, false, false, true}, &settings::Config::enableCrawlAnimation);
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
    Inspection tool{1, 1, InspectStyle::Pickaxe};
    check(tool.prop(.7082f).empty() && tool.prop(.7083f) == "minecraft:diamond_ore" &&
          tool.prop(7.4166f) == "minecraft:diamond_ore" && tool.prop(7.4167f) == "minecraft:diamond" &&
          tool.prop(12.f).empty(), "pickaxe prop switch points");
    check(golden.usesSupport(0.f) && golden.usesSupport(1.f) && !golden.usesSupport(6.5f) &&
          golden.prop(1.f).empty() && !sounding.usesSupport(1.f) && sounding.prop(1.f).empty(),
          "flower shows its empty support arm and horn stays one-handed");
    check(!modern.usesSupport(3.7916f) && modern.usesSupport(3.7917f) &&
          modern.prop(4.f).empty() && !modern.usesSupport(9.0417f), "sword uses a bare support hand");
}
