#pragma once

#include "Motion.h"

namespace punchy {
struct LookMotion {
private:
    struct State {
        double seconds{};
        float idle{}, yaw{}, roll{}, pitch{}, height{}, armYaw{};
    } previous{}, current{};
    float lastYaw{}, lastPitch{}, velocity{};
    bool initialized{};

public:
    // One call per 20 Hz tick. Input is hypot(1.5 * strafe, 1.6 * forward)
    // from movement intent. Rotation is absolute, in degrees.
    void step(float yawDegrees, float pitchDegrees, float inputMagnitude) noexcept {
        if (!std::isfinite(yawDegrees) || !std::isfinite(pitchDegrees) || !std::isfinite(inputMagnitude)) {
            *this = {};
            return;
        }
        pitchDegrees = std::clamp(pitchDegrees, -90.f, 90.f);
        if (!initialized) {
            lastYaw = yawDegrees;
            lastPitch = pitchDegrees;
            initialized = true;
        }
        previous = current;
        // MovementStateMachine.normalizeLookDelta uses a 1/60 s reference.
        float turn = float(std::fmod(double(yawDegrees) - lastYaw, 360.));
        if (turn >= 180.f) turn -= 360.f;
        if (turn < -180.f) turn += 360.f;
        turn /= 3.f;
        float tilt = (pitchDegrees - lastPitch) / 3.f;
        lastYaw = yawDegrees;
        lastPitch = pitchDegrees;
        auto approach = [](float& value, float target) { value += .45f * (target - value); };
        current.seconds += .05;
        approach(current.idle, 1.f - std::clamp(inputMagnitude / .2f, 0.f, 1.f));
        approach(current.yaw, -.018f * turn);
        approach(current.roll, .005f * turn);
        approach(current.pitch, -.027625f * tilt);
        approach(current.height, .01105f * pitchDegrees);

        // The arm trails the root on a separate spring, in radians.
        constexpr float limit = 48.f * std::numbers::pi_v<float> / 180.f;
        constexpr float h = 1.f / 120.f;
        auto target = std::clamp(-.03264f * turn, -limit, limit);
        for (int i = 0; i < 6; ++i) {
            velocity += h * (64.f * (target - current.armYaw) - 15.f * velocity);
            current.armYaw += h * velocity;
            if (std::abs(current.armYaw) > limit) {
                if (current.armYaw * velocity > 0.f) velocity = 0.f;
                current.armYaw = std::clamp(current.armYaw, -limit, limit);
            }
        }
    }

    Pose sample(float partial, bool idleEnabled, bool physicsEnabled, bool left) const noexcept {
        if (!initialized || !physicsEnabled || !(partial >= 0.f && partial <= 1.f)) return {};
        auto blend = [&](float State::*field) { return std::lerp(previous.*field, current.*field, partial); };
        auto t = std::lerp(previous.seconds, current.seconds, double(partial));
        auto amplitude = idleEnabled ? 2.6f * blend(&State::idle) : 0.f;
        // Root translations are model pixels. The clock is independent of clip speed.
        float up = blend(&State::height) + .015f * amplitude * float(std::sin(2.7 * t));
        float forward = .020f * amplitude * float(std::sin(1.8 * t + 1.2));
        float pitch = blend(&State::pitch) + .012f * amplitude * float(std::sin(1.5 * t + .5));
        float yaw = -blend(&State::yaw);
        float roll = blend(&State::roll);

        // Convert camera-root rotation to the pivot used by wristMatrix. Bedrock
        // combines the separate arm yaw with the root Euler angles, so the wrist
        // follows the root but does not orbit the camera a second time for arm lag.
        constexpr float degrees = 180.f / std::numbers::pi_v<float>;
        float x = left ? .675f : -.675f;
        constexpr float y = -.55f, z = .96f;
        float py = y * std::cos(pitch) - z * std::sin(pitch);
        float pz = y * std::sin(pitch) + z * std::cos(pitch);
        float rx = x * std::cos(yaw) + pz * std::sin(yaw);
        float rz = pz * std::cos(yaw) - x * std::sin(yaw);
        return {x - (rx * std::cos(roll) - py * std::sin(roll)),
                rx * std::sin(roll) + py * std::cos(roll) - y + up / 16.f,
                z - rz - forward / 16.f,
                -pitch * degrees, (yaw - blend(&State::armYaw)) * degrees, -roll * degrees};
    }
};
} // namespace punchy
