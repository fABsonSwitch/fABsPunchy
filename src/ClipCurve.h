#pragma once

#include <algorithm>
#include <cmath>
#include <numbers>
#include <span>

#include <glm/vec3.hpp>

namespace punchy::curve {

enum class Mode { Linear, CatmullRom, InOutSine, OutBack };

struct Key {
    float time{};
    glm::vec3 pre{0.f}, post{0.f};
    Mode mode{Mode::Linear};
};

namespace detail {
inline bool finite(glm::vec3 const& value) noexcept {
    return std::isfinite(value.x) && std::isfinite(value.y) && std::isfinite(value.z);
}

// The neighboring points determine tangents, while the segment duration
// determines how quickly the curve is traversed.
inline glm::dvec3 cubic(glm::dvec3 a, glm::dvec3 b, glm::dvec3 c, glm::dvec3 d, double t) noexcept {
    auto start = (c - a) * .5;
    auto end = (d - b) * .5;
    auto delta = c - b;
    return b + t * (start + t * (3. * delta - 2. * start - end + t * (start + end - 2. * delta)));
}
} // namespace detail

// An empty channel is valid. A jump belongs in pre/post on one key.
inline bool valid(std::span<Key const> keys) noexcept {
    Key const* previous = nullptr;
    for (auto const& key : keys) {
        if (!std::isfinite(key.time) || (previous && key.time <= previous->time) ||
            !detail::finite(key.pre) || !detail::finite(key.post) ||
            key.mode < Mode::Linear || key.mode > Mode::OutBack) return false;
        previous = &key;
    }
    return true;
}

// Numeric channels only. Times are in seconds. Looping and angle wrapping,
// when appropriate, belong to the caller.
inline glm::vec3 sampleValidated(std::span<Key const> keys, float seconds, glm::vec3 fallback) noexcept {
    if (keys.empty() || !std::isfinite(seconds)) return fallback;
    if (seconds < keys.front().time) return keys.front().pre;
    if (seconds >= keys.back().time) return keys.back().post;

    auto next = std::upper_bound(keys.begin(), keys.end(), seconds,
        [](float time, Key const& key) { return time < key.time; });
    auto const& left = *(next - 1);
    auto const& right = *next;
    if (seconds == left.time) return left.post;

    double t = (double(seconds) - left.time) / (double(right.time) - left.time);
    glm::dvec3 const from{left.post}, to{right.pre};
    glm::dvec3 value;
    if (left.mode == Mode::CatmullRom || right.mode == Mode::CatmullRom) {
        // Duplicate an endpoint at a boundary or jump so the curve never
        // borrows a tangent from the far side of a discontinuity.
        auto before = next - 1 == keys.begin() || left.pre != left.post ? left.post : (next - 2)->post;
        auto after = next + 1 == keys.end() || right.pre != right.post ? right.pre : (next + 1)->pre;
        value = detail::cubic(before, from, to, after, t);
    } else {
        if (right.mode == Mode::InOutSine) {
            t = .5 - .5 * std::cos(std::numbers::pi * t);
        } else if (right.mode == Mode::OutBack) {
            constexpr double overshoot = 1.70158;
            double u = t - 1.;
            t = 1. + u * u * (overshoot + (overshoot + 1.) * u);
        }
        value = from + t * (to - from);
    }
    glm::vec3 result{value};
    return detail::finite(result) ? result : fallback;
}

inline glm::vec3 sample(std::span<Key const> keys, float seconds, glm::vec3 fallback) noexcept {
    return valid(keys) ? sampleValidated(keys, seconds, fallback) : fallback;
}
} // namespace punchy::curve
