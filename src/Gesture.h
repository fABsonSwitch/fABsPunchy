#pragma once

#include "Ownership.h"
#include "Settings.h"
#include "Timeline.h"

namespace punchy {
enum class InspectStyle { None, Rework, Classic };

struct Inspection {
    std::uint64_t actor{};
    int start{};
    InspectStyle style{};
    bool offhand{};
    constexpr float seconds() const {
        // The modern inspection runs at about twice the file clock in the
        // 3.2d client. The final recovery is visible at 8.5s at normal speed.
        return style == InspectStyle::Rework ? 19.125f / (2.f * 1.1f) : style == InspectStyle::Classic ? 19.9167f / 2.f : 0.f;
    }
    // One clock for the grip, the free hand and the shoulder anchor.
    float progress(Frame const& f, float rate) const {
        if (!actor || seconds() <= 0 || f.tick < start || !validFrame(f) ||
            !std::isfinite(rate) || rate <= 0) return 1.f;
        double elapsed = (double(f.tick) - start + f.partial) * rate / 20.;
        return float(std::min(1., elapsed / seconds()));
    }
};

// Per local player, serialized with the swing snapshots. A held key never
// retriggers when a menu closes or a combat provider releases the hands.
class Gesture {
    Selection main{};
    int other{-1}, last{-1};
    Owner owner{};
    bool modernDown{}, oldDown{};
    Inspection current{};
public:
    void cancel() { current = {}; }
    Inspection update(Owner next, Selection key, int offId, int tick, Grip primary, Grip secondary,
                      bool rework, bool classic, bool allowed) {
        bool startRework = rework && !modernDown;
        bool startClassic = classic && !oldDown;
        modernDown = rework;
        oldDown = classic;
        bool owns = next == Owner::Standalone || next == Owner::Build || next == Owner::Idle;
        bool blade = primary == Grip::Blade && key.item >= 0;
        bool offBlade = secondary == Grip::Blade && offId >= 0;
        bool eligible = allowed && owns && key.actor && tick >= 0 && (blade || offBlade) &&
                        primary != Grip::Reserved && secondary != Grip::Reserved;
        if (!eligible || main != key || other != offId || owner != next || tick < last) cancel();
        last = tick;
        main = key;
        other = offId;
        owner = next;
        if (eligible && (startRework || startClassic))
            current = {key.actor, tick, startRework ? InspectStyle::Rework : InspectStyle::Classic, !blade};
        return current;
    }
};

namespace motion_detail {
inline MotionTuning tuning(settings::Config const& c, bool off) {
    auto range = [](float value, float base, float low, float high) {
        return std::isfinite(value) ? std::clamp(value, low, high) : base;
    };
    return {range(c.animationSpeed, 5.5f, .1f, 11.f) / 5.5f,
            range(c.sprintArmSwingIntensity, 1.f, -4.f, 4.f),
            1.f + range(c.sprintArmSwingSpeed, 0.f, -.9f, 2.f),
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
    if (input.falling && cfg.enableFallArmAnimation) {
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
    auto band = [u](float a, float b, float c, float d) {
        return smooth((u - a) / (b - a)) * smooth((d - u) / (d - c));
    };
    constexpr float tau = 2.f * std::numbers::pi_v<float>;
    float breath = std::sin(tau * 5.5f * u);
    float twist = std::sin(tau * 3.f * u);
    if (style == InspectStyle::Rework) {
        float raised = band(0.f, .06f, .93f, 1.f);
        float flat = band(.065f, .16f, .26f, .38f);
        float turn = band(.29f, .4f, .50f, .60f);
        float sight = band(.52f, .63f, .75f, .85f);
        float flourish = band(.79f, .86f, .88f, .96f);
        if (supporting) {
            float grasp = band(.03f, .12f, .25f, .34f) + band(.51f, .62f, .74f, .83f);
            return {-.137f * grasp, .085f * grasp + .014f * turn, -.11f * grasp,
                    18.f * grasp, 10.f * grasp, -21.f * grasp + 4.f * turn};
        }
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
                       MotionInput const& input, Inspection const& inspect, bool offhand, bool physicalLeft) {
    if (!cfg.enableMod || !actor || !validFrame(f) || !std::isfinite(input.vertical) ||
        !std::isfinite(input.yawDelta) || !std::isfinite(input.pitchDelta)) return {};
    auto tune = motion_detail::tuning(cfg, offhand);
    auto extra = motion_detail::traverse(f, input, tune, cfg);
    if (extra != Pose{}) tune.walk = tune.sprint = tune.idle = false;
    Pose pose = sampleAction(f, event, actor, tune) + extra;
    if (inspect.actor == actor && inspect.start <= f.tick && inspect.seconds() > 0 &&
        !f.swing && !f.previousSwing && (inspect.offhand == offhand ? f.grip == Grip::Blade : f.grip == Grip::Fist)) {
        float u = inspect.progress(f, tune.rate);
        if (u < 1.f) {
            float blend = smooth(u / .045f) * smooth((1.f - u) / .055f);
            pose = pose * (1.f - .77f * blend) +
                   motion_detail::inspectPose(inspect.style, u, offhand != inspect.offhand);
        }
    }
    pose = forSide(pose, physicalLeft);
    if (f.sway && !cfg.disableArmPhysics) pose = pose + motion_detail::inertia(input);
    return pose;
}
} // namespace punchy
