#pragma once

#include "Motion.h"

namespace punchy {
// Seconds at 20 simulation ticks per second. Contact still follows the
// engine's actual swing. These phases shape the elbow and wrist aftermath.
struct Timing { float lead, loop, release; };
constexpr Timing mineTiming(Grip grip) {
    switch (grip) {
    case Grip::Fist: return {.25f / 1.7f, .4583f / 1.7f, 1.4167f};
    case Grip::Shovel: return {.75f / 2.8f, 1.f / 2.3f, 1.2083f / 1.1f};
    case Grip::Blade:
    case Grip::Hammer: return {.25f / 1.5f, .4583f / 1.7f, 1.1667f};
    case Grip::General: return {.25f / 2.1f, 1.0417f / 3.1f, 1.9167f / 2.1f};
    default: return {.2917f / 1.5f, .75f / 2.6f, 1.2083f};
    }
}

inline Pose sampleAction(Frame const& frame, Swing const& event, std::uint64_t actor, MotionTuning const& tuning) {
    Pose p = sample(frame, tuning);
    if (!event.actor || actor != event.actor || event.firstTick > event.tick || frame.tick < event.tick ||
        !validFrame(frame)) return p;
    float age = (float(std::int64_t(frame.tick) - event.tick) + frame.partial) * .05f;
    if (event.action == Action::Swing && frame.grip == Grip::Fist) {
        // A single extended recoil, with no second forward strike.
        constexpr float release = 1.2083f;
        float t = age * tuning.rate * 1.5f;
        float weight = smooth((t - .12f) / .15f) * smooth((release - t) / (release - .27f));
        p.x += .014f * weight;
        p.y -= .016f * weight;
        p.roll += 3.f * weight;
    } else if (event.action == Action::Mine) {
        auto timing = mineTiming(frame.grip);
        // Eight ticks allow a continuous mining sequence across the
        // individual vanilla swings. Missed repeats ease out from here.
        constexpr float gap = 8.f / 20.f;
        // The repeat threshold follows input ticks, even when clips are sped up.
        float tail = std::max(age - gap, 0.f) * tuning.rate;
        if (tail >= timing.release) return p;
        double elapsed = (double(std::int64_t(frame.tick) - event.firstTick) + frame.partial) * tuning.rate / 20.;
        float blend = smooth(float(elapsed) / timing.lead) * smooth(1.f - tail / timing.release);
        double loop = std::max(0., elapsed - timing.lead) / timing.loop;
        float turn = float(std::sin(2. * std::numbers::pi * loop));
        p.x -= .018f * blend;
        p.y += .012f * blend * turn;
        p.z -= blend * (.016f + .008f * turn);
        p.yaw += blend * (1.7f + 1.1f * turn);
    }
    return p;
}
inline Pose sampleAction(Frame const& frame, Swing const& event, std::uint64_t actor) {
    return sampleAction(frame, event, actor, {});
}

enum class Use { None, Eat, Drink };
inline Pose sampleUse(Use use, int duration, int remaining, float partial, float rate = 1.f) {
    if (!std::isfinite(rate) || rate <= 0 || use == Use::None || duration <= 0 || remaining <= 0 || remaining > duration ||
        !(partial >= 0 && partial <= 1)) return {};
    Timing timing = use == Use::Eat ? Timing{.25f, 1.125f, .6667f} : Timing{.375f, 1.4583f, 1.25f};
    // Scale only the visual timeline. Consumption still follows native ticks.
    float secondsPerTick = .05f * 1.1f * rate;
    float elapsed = (duration - remaining + partial) * secondsPerTick;
    float left = (remaining - partial) * secondsPerTick;
    // Compress entry and exit for quick foods so native consumption and
    // stack replacement always end at a neutral additional transform.
    float blend = smooth(elapsed / std::min(timing.lead, duration * secondsPerTick * .4f)) *
                  smooth(left / std::min(timing.release, duration * secondsPerTick * .4f));
    float cycle = std::max(0.f, elapsed - timing.lead) / timing.loop;
    float tilt = std::sin(2.f * std::numbers::pi_v<float> * cycle * (use == Use::Eat ? 4.f : 2.f));
    if (use == Use::Eat)
        return {-.012f * blend, .009f * blend * tilt, .008f * blend,
                blend * (1.5f + 1.2f * tilt), 0, -2.f * blend};
    return {-.014f * blend, .016f * blend, .006f * blend * tilt,
            blend * (5.f + 1.5f * tilt), -1.f * blend, 3.f * blend};
}
} // namespace punchy
