#pragma once

#include "Ownership.h"
#include "Settings.h"
#include "Timeline.h"
#include <string_view>

namespace punchy {
enum class InspectStyle { None, General, Rework, Classic, Pickaxe, Horn, GoldenDandelion, Pack };
struct TriggerPress { std::uint32_t token{}; bool left{}; };

// General inspection uses the item's own action. The two extra sword
// bindings are independent and cannot trigger a non-sword action.
constexpr InspectStyle inspectAction(Grip grip, std::string_view id) {
    if (grip == Grip::Blade) return InspectStyle::General;
    if (grip == Grip::Pick) return InspectStyle::Pickaxe;
    if (grip == Grip::General) {
        if (id == "minecraft:goat_horn") return InspectStyle::Horn;
        if (id == "minecraft:golden_dandelion") return InspectStyle::GoldenDandelion;
    }
    return InspectStyle::None;
}

constexpr bool swordInspection(InspectStyle style) {
    return style == InspectStyle::General || style == InspectStyle::Rework || style == InspectStyle::Classic;
}

struct Inspection {
    std::uint64_t actor{};
    int start{};
    InspectStyle style{};
    bool offhand{};
    float replayProgress{-1.f};
    float replacementSeconds{};
    std::uint32_t trigger{};
    constexpr bool usesSupport(float time) const {
        // golden_dandelion_inspect is dual_handed with no hidden-offhand
        // event. Its support track withdraws the bare arm after two seconds.
        return (style == InspectStyle::GoldenDandelion && time >= 0.f && time < 6.5f) ||
               (style == InspectStyle::General && time >= 3.7917f && time < 9.0417f) ||
               (style == InspectStyle::Pickaxe && time >= .7083f && time < 12.f);
    }
    // Sword inspections also have procedural poses. Other inspections need
    // their own clip or the hands would stay idle until the timer ends.
    constexpr bool playable(bool clipAvailable) const {
        return swordInspection(style) || (style!=InspectStyle::None && (!offhand || offhandClip()) && clipAvailable);
    }
    // With an item in the offhand its arm follows every dual-handed clip.
    // Horn and classic sword clips leave that hand at rest.
    constexpr bool movesOffhand(float time, bool occupied) const {
        return !occupied ? usesSupport(time) : style == InspectStyle::General ||
            style == InspectStyle::Rework || style == InspectStyle::Pickaxe || style == InspectStyle::GoldenDandelion;
    }
    // The sword and pickaxe clips put the held offhand item away between
    // their hide or prop cue and the final show cue.
    constexpr bool showsOffhandItem(float time) const {
        if (style == InspectStyle::General) return time < .5833f || time >= 9.0417f;
        return style != InspectStyle::Pickaxe || time < .7083f || time >= 12.f;
    }
    constexpr std::string_view prop(float time) const {
        if (style != InspectStyle::Pickaxe || !usesSupport(time)) return {};
        return time < 7.4167f ? "minecraft:diamond_ore" : "minecraft:diamond";
    }
    // 3.2d has left-hand grips for these clips only. The flower and classic
    // sword clips animate the item in the right hand alone.
    constexpr bool offhandClip() const {
        return offhand && (style == InspectStyle::Pack || style == InspectStyle::General || style == InspectStyle::Rework ||
                           style == InspectStyle::Pickaxe || style == InspectStyle::Horn);
    }
    constexpr std::string_view clipName() const {
        switch (style) {
        case InspectStyle::General: return offhand ? "new_inspect_left" : "new_inspect_right";
        case InspectStyle::Rework: return offhand ? "sword_inspect_rework_left" : "sword_inspect_rework_right";
        case InspectStyle::Classic: return "sword_inspect_old";
        case InspectStyle::Pickaxe: return offhand ? "new_inspect_pickaxe_left" : "new_inspect_pickaxe_right";
        case InspectStyle::Horn: return "use_horn";
        case InspectStyle::GoldenDandelion: return "golden_dandelion_inspect";
        default: return {};
        }
    }
    constexpr float seconds() const {
        if (replacementSeconds>0) return replacementSeconds;
        // Clip length divided by the speed selected at the start of its timeline.
        switch (style) {
        case InspectStyle::General: return 11.25f / 1.1f;
        case InspectStyle::Rework: return 19.125f / 1.1f;
        case InspectStyle::Classic: return 19.9167f / 2.f;
        case InspectStyle::Pickaxe: return 13.9167f / 1.1f;
        case InspectStyle::Horn: return 4.f / 1.5f;
        case InspectStyle::GoldenDandelion: return 6.5f;
        default: return 0.f;
        }
    }
    // One clock for the grip, the free hand and the shoulder anchor.
    float progress(Frame const& f, float rate) const {
        if (actor && replayProgress>=0.f && replayProgress<=1.f) return replayProgress;
        if (!actor || seconds() <= 0 || f.tick < start || !validFrame(f) ||
            !std::isfinite(rate) || rate <= 0) return 1.f;
        double elapsed = (double(f.tick) - start + f.partial) * rate / 20.;
        return float(std::min(1., elapsed / seconds()));
    }
};

// Per local player, serialized with the swing snapshots. A held key never
// retriggers when a menu closes or a combat provider releases the hands.
class Gesture {
public:
    // Lower also covers the ticks before the selected stack is drawn.
    enum class Draw { Ready, Raise, Lower };
private:
    Selection main{};
    int other{-1}, last{-1};
    Owner owner{};
    bool generalDown{}, oldDown{}, reworkDown{};
    bool waitGeneral{}, waitOld{}, waitRework{};
    Inspection current{};
public:
    void cancel() { current = {}; }
    Inspection bindReplacement(float duration) {
        if (current.actor) current.replacementSeconds=duration;
        return current;
    }
    Inspection update(Owner next, Selection key, int offId, int tick, Grip primary, Grip secondary,
                      bool general, bool classic, bool allowed, bool rework = false,
                      std::string_view mainId = {}, std::string_view offhandId = {},
                      float partial = 0.f, float rate = 1.f, Draw draw = Draw::Ready,TriggerPress custom = {}) {
        bool startGeneral = general && !generalDown;
        bool startClassic = classic && !oldDown;
        bool startRework = rework && !reworkDown;
        generalDown = general;
        oldDown = classic;
        reworkDown = rework;
        bool owns = next == Owner::Standalone || next == Owner::Build || next == Owner::Idle;
        // Bedrock assigns negative runtime item IDs to some blocks, including
        // plants. The caller reports an empty stack as Grip::Fist.
        auto first = inspectAction(primary, mainId);
        auto second = inspectAction(secondary, offhandId);
        bool eligible = allowed && owns && key.actor && tick >= 0 &&
                        primary != Grip::Reserved && secondary != Grip::Reserved;
        auto target = current.offhand ? second : first;
        auto required = swordInspection(current.style) ? InspectStyle::General : current.style;
        if (!eligible || main != key || other != offId || owner != next || tick < last ||
            (current.style!=InspectStyle::Pack && target!=required)) cancel();
        // Return the hands to locomotion and item actions on the same frame
        // that the authored clip finishes. Preserve key edges until release.
        if (current.actor && current.progress(Frame{tick,partial},rate)>=1.f) cancel();
        // A press during a draw starts once the selected item is ready. The
        // two sword bindings may interrupt its raise, as they do in 3.2d.
        if (!eligible || owner != next || tick < last) waitGeneral = waitOld = waitRework = false;
        waitGeneral |= eligible && startGeneral;
        waitOld |= eligible && startClassic;
        waitRework |= eligible && startRework;
        startGeneral = waitGeneral && draw == Draw::Ready;
        startClassic = waitOld && draw != Draw::Lower;
        startRework = waitRework && draw != Draw::Lower;
        if (startGeneral) waitGeneral = false;
        if (startClassic) waitOld = false;
        if (startRework) waitRework = false;
        last = tick;
        main = key;
        other = offId;
        owner = next;
        if (eligible && startGeneral && (first != InspectStyle::None || second != InspectStyle::None)) {
            bool offhand = first == InspectStyle::None;
            current = {key.actor, tick, offhand ? second : first, offhand};
        } else if (eligible && (startClassic || startRework) &&
                   (first == InspectStyle::General || second == InspectStyle::General)) {
            current = {key.actor, tick, startClassic ? InspectStyle::Classic : InspectStyle::Rework,
                       first != InspectStyle::General};
        } else if (eligible && custom.token && draw!=Draw::Lower) {
            current={key.actor,tick,InspectStyle::Pack,custom.left};
            current.trigger=custom.token;
        }
        return current;
    }
};

namespace motion_detail {
inline MotionTuning tuning(settings::Config const& c, bool off) {
    auto range = [](float value, float base, float low, float high) {
        return std::isfinite(value) ? std::clamp(value, low, high) : base;
    };
    // MovementStateMachine disables sprint sway at nonpositive intensity.
    // Keep the signed slider position in the config, never reverse the arm.
    return {range(c.animationSpeed, 5.5f, .5f, 7.f) / 5.5f,
            range(c.sprintArmSwingIntensity, 1.f, 0.f, 1.f),
            1.f + range(c.sprintArmSwingSpeed, 0.f, -1.f, 1.f),
            c.enableSway, c.enableCustomWalk, c.enableSprintArmSwing, off};
}

// All movement is sampled from the simulation tick, never the render rate.
// The opposite arm is half a stroke behind on climbs and front crawl.
inline Pose traverse(Frame const& f, MotionInput const& input, MotionTuning const& tune,
                     settings::Config const& cfg) {
    if (!f.sway) return {};
    auto cycle = [&](double seconds) {
        return cycleAngle(f, seconds * 20., tune.rate) + (tune.opposite ? std::numbers::pi_v<float> : 0.f);
    };
    if (input.climbing && cfg.enableClimbAnimation) {
        float angle = cycle(2. / 1.6);
        float reach = smooth(std::abs(input.vertical) / .11f);
        float high = reach * std::sin(angle);
        float pull = reach * std::cos(angle);
        return {-.052f + .019f * pull, .105f + .089f * high, -.045f + .05f * pull,
                12.f + 11.f * high, 4.f + 3.f * pull, -8.f + 6.f * high};
    }
    if (input.swimming && cfg.enableSwimAnimation) {
        float angle = cycle(1.5417);
        float effort = .35f + .65f * smooth(f.speed / .12f);
        float forward = effort * std::cos(angle);
        float sweep = effort * std::sin(angle);
        return {-.053f + .092f * sweep, -.022f + .074f * forward, -.09f - .095f * forward,
                7.f + 13.f * forward, 5.f - 10.f * sweep, -17.f + 12.f * sweep};
    }
    if (input.crawling && cfg.enableCrawlAnimation) {
        float angle = cycle(3.4167);
        float effort = smooth(f.speed / .06f);
        float forward = effort * std::cos(angle);
        float lift = effort * std::max(0.f, std::sin(angle));
        return {-.042f - .018f * lift, -.060f + .042f * lift, -.082f - .079f * forward,
                -12.f + 7.f * forward, 3.f * lift, -13.f + 4.f * forward};
    }
    if (input.falling && !input.climbing && !input.swimming && !input.crawling && cfg.enableFallArmAnimation) {
        float fall = smooth((-input.vertical - .06f) / .52f);
        float drift = std::sin(cycle(1.5)) * fall;
        return {.045f * fall, .113f * fall + .012f * drift, .031f * fall,
                12.f * fall + 2.f * drift, -6.f * fall, 16.f * fall + 3.f * drift};
    }
    return {};
}

inline Pose inertia(MotionInput const& input) {
    // Camera-space lag shared by both arms. Cap snap turns and wrap across
    // the north seam before sampling. Positive camera pitch looks down.
    float yaw = std::clamp(std::remainder(input.yawDelta, 360.f) / 22.f, -1.f, 1.f);
    float pitch = std::clamp(input.pitchDelta / 20.f, -1.f, 1.f);
    float lift = std::clamp(input.vertical / .42f, -1.f, 1.f);
    return {-.038f * yaw, .028f * pitch - .017f * lift, -.009f * std::abs(yaw),
            4.f * pitch - 2.f * lift, 5.f * yaw, -3.f * yaw};
}

// Original procedural sword study. The holder first raises the hilt,
// turns each flat toward the camera and sights along the edge. The empty
// support hand follows the guard instead of repeating the blade's rotation.
inline Pose inspectPose(InspectStyle style, float u, bool supporting) {
    if (!swordInspection(style)) return {};
    auto band = [u](float a, float b, float c, float d) {
        return smooth((u - a) / (b - a)) * smooth((d - u) / (d - c));
    };
    constexpr float tau = 2.f * std::numbers::pi_v<float>;
    float breath = std::sin(tau * 5.5f * u);
    float twist = std::sin(tau * 3.f * u);
    if (style == InspectStyle::General) {
        if (supporting) {
            float support = band(3.7917f / 11.25f, .40f, .74f, 9.0417f / 11.25f);
            return {-.135f * support, .080f * support, -.083f * support,
                    12.f * support, 10.f * support, -18.f * support};
        }
        float lift = band(0.f, .09f, .83f, 1.f);
        float turn = band(.09f, .20f, .24f, .32f);
        float center = band(.21f, .33f, .55f, .66f);
        float edge = band(.35f, .45f, .55f, .63f);
        float lower = band(.61f, .69f, .74f, .84f);
        return {-.122f * lift - .095f * center + .018f * turn,
                lift * (.092f + .012f * breath) + .047f * center - .175f * lower,
                -.077f * lift + .039f * center - .028f * edge,
                9.f * lift - 12.f * turn + 9.f * center - 25.f * lower,
                6.f * lift - 21.f * turn + 41.f * edge,
                lift * (-14.f + 5.f * twist) - 25.f * turn + 15.f * edge + 33.f * lower};
    }
    if (style == InspectStyle::Rework) {
        if (supporting) return {};
        float raised = band(0.f, .06f, .93f, 1.f);
        float flat = band(.065f, .16f, .26f, .38f);
        float turn = band(.29f, .4f, .50f, .60f);
        float sight = band(.52f, .63f, .75f, .85f);
        float flourish = band(.79f, .86f, .88f, .96f);
        return {raised * (-.154f + .023f * twist) - .069f * flat + .058f * sight,
                raised * (.111f + .013f * breath) + .068f * turn - .053f * flourish,
                -.079f * raised + .046f * turn - .092f * sight,
                9.f * raised + 13.f * flat - 14.f * turn + 20.f * sight,
                7.f * raised - 23.f * flat + 31.f * turn - 13.f * sight,
                raised * (-16.f + 5.f * twist) - 21.f * flat + 33.f * turn + 47.f * flourish};
    }
    float lift = band(0.f, .085f, .90f, 1.f);
    float edge = band(.11f, .24f, .39f, .54f);
    float reverse = band(.45f, .56f, .68f, .81f);
    float lower = band(.73f, .80f, .85f, .93f);
    if (supporting) {
        float brace = band(.12f, .23f, .39f, .48f) + .72f * lower;
        return {-.11f * brace, .065f * brace, -.049f * brace, 9.f * brace, 11.f * brace, -13.f * brace};
    }
    return {-.107f * lift - .078f * edge + .043f * reverse,
            lift * (.087f + .014f * breath) + .059f * edge - .037f * lower,
            -.064f * lift - .053f * reverse + .032f * lower,
            6.f * lift + 17.f * edge - 9.f * reverse,
            5.f * lift + 24.f * edge - 29.f * reverse,
            lift * (-9.f + 6.f * twist) - 34.f * edge + 19.f * reverse + 23.f * lower};
}
} // namespace motion_detail

inline Pose sampleHand(Frame const& f, Swing const& event, std::uint64_t actor, settings::Config const& cfg,
                       MotionInput const& input, Inspection const& inspect, bool offhand, bool physicalLeft,
                       Pose const* movement = nullptr) {
    if (!cfg.enableMod || !actor || !validFrame(f) || !std::isfinite(input.vertical) ||
        !std::isfinite(input.yawDelta) || !std::isfinite(input.pitchDelta)) return {};
    auto tune = motion_detail::tuning(cfg, offhand);
    auto extra = motion_detail::traverse(f, input, tune, cfg);
    if (movement || extra != Pose{}) tune.walk = tune.sprint = tune.idle = false;
    Pose pose = sampleAction(f, event, actor, tune) + extra;
    if (inspect.actor == actor && inspect.start <= f.tick && swordInspection(inspect.style) &&
        !f.swing && !f.previousSwing && (inspect.offhand == offhand ? f.grip == Grip::Blade : f.grip == Grip::Fist)) {
        float u = inspect.progress(f, tune.rate);
        if (u < 1.f) {
            float blend = smooth(u / .045f) * smooth((1.f - u) / .055f);
            pose = pose * (1.f - .77f * blend) +
                   motion_detail::inspectPose(inspect.style, u, offhand != inspect.offhand);
        }
    }
    pose = forSide(pose, physicalLeft);
    if (f.sway && movement) pose = pose + *movement;
    else if (f.sway && !cfg.disableArmPhysics) pose = pose + motion_detail::inertia(input);
    return pose;
}
} // namespace punchy
