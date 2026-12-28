#pragma once
#include "ClipBank.h"
#include <algorithm>
#include <cmath>

namespace punchy {
// The selected slot and the stack in the first-person pass can disagree
// for several ticks. Never raise a stale stack or edit either inventory.
struct Equip {
    enum Phase { Idle, Lower, Raise };
    Phase phase{Idle};
    int slot{-1}, previous{-1}, changed{-1};
    double origin{};
    float boost{1};

    float update(int tick, float partial, int next, int drawn, int selected, float rate,
                 bool active, float outSpeed, float inSpeed, float outLength, float inLength) {
        if (!active || drawn < 0 || selected < 0 || !(partial >= 0 && partial <= 1) ||
            !(rate > 0 && std::isfinite(rate)) || !(outSpeed > 0 && inSpeed > 0) ||
            !(outLength > .05f && inLength > 0)) {
            *this = {};
            return 0;
        }
        double now = double(tick) + partial;
        if (slot < 0 || now < origin) {
            *this = {};
            slot = next;
        } else if (slot != next) {
            bool rapid = changed >= 0 && tick - changed <= 4;
            changed = tick;
            slot = next;
            if (phase == Lower) {
                // A second scroll accelerates the current lowering instead
                // of bringing the old item back up for another full stroke.
                origin = now - (now - origin) * boost / 2.6;
                boost = 2.6f;
            } else {
                phase = Lower;
                origin = now;
                boost = rapid ? 2.6f : 1.f;
            }
        }
        if (phase == Lower) {
            float t = .0417f + float((now-origin) * .05) * rate * outSpeed * boost;
            if (drawn != selected || (drawn == previous && t < outLength - .05f)) {
                previous = drawn;
                return std::min(t, outLength);
            }
            phase = Raise;
            origin = now;
        }
        previous = drawn;
        if (phase == Raise) {
            float t = float((now-origin) * .05) * rate * inSpeed;
            if (t < inLength) return t;
            phase = Idle;
        }
        return 0;
    }
};

// The clips are arm and grip deltas in the exported Y-up rig. Reflect
// depth once and rotate the native item around the actual palm contact.
inline clips::Hand equipFrame(clips::Hand const& raw, glm::vec3 palm) {
    static auto const basis = glm::translate(
        glm::scale(glm::mat4{1},glm::vec3{1,1,-1}/16.f),{0,-28,0});
    static auto const inverse = glm::inverse(basis);
    auto arm = basis * raw.arm * inverse;
    auto item = basis * raw.item * inverse;
    auto contact = glm::vec4(palm,1);
    item[3] += arm*contact - item*contact;
    return {arm,item};
}
} // namespace punchy
