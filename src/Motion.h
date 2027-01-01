#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <string_view>

namespace punchy {

enum class Grip { Fist, Blade, Hammer, Pick, Shovel, General, Reserved };
enum class Action { Swing, Mine, Place, Interact, Throw };

constexpr Grip gripFor(std::string_view id) {
    if (id.empty() || id == "minecraft:air") return Grip::Fist;
    if (id.starts_with("epicfight:")) {
        id.remove_prefix(10);
        if (id == "bokken" || id == "uchigatana") return Grip::Blade;
        auto split = id.find('_');
        if (split == id.npos) return Grip::Reserved;
        auto tier = id.substr(0, split);
        if (tier != "wooden" && tier != "stone" && tier != "golden" && tier != "iron" &&
            tier != "diamond" && tier != "netherite") return Grip::Reserved;
        auto family = id.substr(split + 1);
        if (family == "greatsword" || family == "longsword" || family == "tachi") return Grip::Blade;
        if (family == "dagger" || family == "spear") return Grip::General;
        return Grip::Reserved;
    }
    if (id=="parcool:hook") return Grip::General;
    if (!id.starts_with("minecraft:")) return Grip::Reserved;
    id.remove_prefix(10);
    if (id == "filled_map" || id == "map" || id == "empty_map" || id == "spyglass" ||
        id == "bow" || id == "crossbow" || id == "shield" || id == "trident" ||
        id == "fishing_rod" || id.ends_with("_spear")) return Grip::Reserved;
    if (id.ends_with("_sword")) return Grip::Blade;
    if (id.ends_with("_axe") || id == "mace") return Grip::Hammer;
    if (id.ends_with("_shovel") || id.ends_with("_hoe")) return Grip::Shovel;
    if (id.ends_with("_pickaxe")) return Grip::Pick;
    return Grip::General;
}

// Epic Fight retains paired gloves, skills, combat and custom stances.
// When it releases a recognised weapon, including an Epic Fight spear,
// the normal Punchy slot animation applies. Only vanilla spears override it.
constexpr bool handItem(std::string_view id) {
    return id.starts_with("minecraft:") || id=="parcool:hook" ||
           (id.starts_with("epicfight:") && gripFor(id)!=Grip::Reserved);
}

struct Swing {
    std::uint64_t actor{};
    int tick{};
    Action action{};
    int firstTick{tick};

    Action forFrame(std::uint64_t owner, int now) const {
        auto age = static_cast<std::int64_t>(now) - tick;
        return owner == actor && age >= 0 && age <= 12 ? action : Action::Swing;
    }
};

struct Frame {
    int tick{};
    float partial{}, speed{};
    bool sprint{};
    Grip grip{};
    Action action{};
    float previousSwing{}, swing{}, previousHeight{1}, height{1};
    bool sway{true};
};

struct Pose {
    float x{}, y{}, z{};           // blocks in the first-person pass
    float pitch{}, yaw{}, roll{};  // degrees
    bool operator==(Pose const&) const = default;
};

inline Pose operator+(Pose a, Pose b) {
    return {a.x + b.x, a.y + b.y, a.z + b.z, a.pitch + b.pitch, a.yaw + b.yaw, a.roll + b.roll};
}
inline Pose operator*(Pose p, float weight) {
    return {p.x * weight, p.y * weight, p.z * weight, p.pitch * weight, p.yaw * weight, p.roll * weight};
}
inline Pose forSide(Pose p, bool left) {
    if (left) { p.x = -p.x; p.yaw = -p.yaw; p.roll = -p.roll; }
    return p;
}

struct MotionInput {
    float vertical{}, yawDelta{}, pitchDelta{}; // blocks per tick and degrees per tick
    bool falling{}, climbing{}, swimming{}, crawling{};
};

struct MotionTuning {
    float rate{1.f}, sprintIntensity{1.f}, sprintRate{1.f};
    bool idle{true}, walk{true}, sprint{true}, opposite{};
};

inline float smooth(float t) {
    t = std::clamp(t, 0.f, 1.f);
    return t * t * (3.f - 2.f * t);
}

// Bedrock resets to zero on the final tick. Interpolate towards completion
// across that edge, otherwise the arm would travel backwards through impact.
inline float phase(float old, float now, float alpha) {
    auto next = now < old ? now + 1.f : now;
    auto t = std::lerp(old, next, alpha);
    return t > 1.f ? t - 1.f : t;
}

inline bool validFrame(Frame const& f) {
    auto unit = [](float x) { return x >= 0 && x <= 1; };
    return f.grip != Grip::Reserved && f.tick >= 0 && unit(f.partial) && std::isfinite(f.speed) &&
           unit(f.previousSwing) && unit(f.swing) && unit(f.previousHeight) && unit(f.height);
}

inline float cycleAngle(Frame const& f, double ticks, double rate) {
    // Reduce the integer tick before converting to float. This keeps the
    // partial frame significant in very long-running worlds.
    double phase = std::fmod((double(f.tick) + f.partial) * rate, ticks);
    return float(2. * std::numbers::pi * phase / ticks);
}

inline Pose sample(Frame const& f, MotionTuning const& tuning) {
    if (!validFrame(f)) return {};

    float moving = smooth(f.speed / .19f);
    float stride = f.sway && (f.sprint ? tuning.sprint : tuning.walk) ? moving : 0.f;
    float gait = cycleAngle(f, f.sprint ? 10. : 14., tuning.rate * (f.sprint ? tuning.sprintRate : 1.f));
    float energy = stride * (f.sprint ? 1.55f * tuning.sprintIntensity : 1.f);
    if (tuning.opposite) energy = -energy;
    float lateral = energy * std::sin(gait);
    float bounce = std::abs(energy) * std::cos(2.f * gait);
    float rest = f.sway && tuning.idle ? (1.f - moving) * std::sin(cycleAngle(f, 60., tuning.rate)) : 0.f;
    float equip = smooth(1.f - std::lerp(f.previousHeight, f.height, f.partial));
    Pose out{
        .016f * lateral + .025f * equip,
        .005f * rest + .009f * bounce - .028f * equip,
        .007f * lateral + .022f * equip,
        .6f * rest + 1.8f * bounce - 6.f * equip,
        1.1f * lateral,
        1.8f * lateral - 9.f * equip
    };
    if (f.sprint) {
        // Shoulder travel drives the forearm. Its rotation trails the
        // forward stroke while the torso rises twice per gait cycle.
        float forearm = energy * std::sin(gait - .35f);
        out.z += .020f * forearm;
        out.y -= .007f * std::abs(lateral);
        out.pitch += 3.7f * forearm;
        out.roll += 1.4f * lateral;
    }

    float t = phase(f.previousSwing, f.swing, f.partial);
    // Independent anticipation, contact and follow-through envelopes.
    auto pulse = [t](float start, float peak, float end) {
        return smooth((t - start) / (peak - start)) * smooth((end - t) / (end - peak));
    };
    float wind = pulse(0.f, .14f, .34f);
    float hit = pulse(.13f, .39f, .84f);
    float settle = pulse(.4f, .67f, 1.f);
    if (f.action == Action::Place || f.action == Action::Interact || f.action == Action::Throw) {
        float reach = f.action == Action::Throw ? 1.5f : f.action == Action::Place ? 1.f : .6f;
        out.z -= reach * .07f * hit;
        out.y += .018f * wind - .012f * settle;
        out.pitch += reach * (4.f * wind - 5.f * hit);
    } else if (f.grip == Grip::Fist) {
        out.x += .025f * wind - .065f * hit;
        out.y += .026f * hit - .015f * settle;
        out.z += .036f * wind - .14f * hit;
        out.yaw += 6.f * hit;
        out.roll += 4.f * wind - 13.f * hit + 2.f * settle;
    } else if (f.grip == Grip::Blade && f.action != Action::Mine) {
        out.x += .035f * wind - .104f * hit;
        out.z -= .065f * hit;
        out.yaw += 10.f * hit - 5.f * wind;
        out.roll += 11.f * wind - 18.f * hit - 7.f * settle;
    } else {
        float weight = f.grip == Grip::Hammer ? 1.3f : f.grip == Grip::General ? .65f : 1.f;
        float dig = f.grip == Grip::Shovel ? 1.f : 0.f;
        float drive = f.action == Action::Mine ? 1.f : .72f;
        out.x -= (.028f + .036f * dig) * hit;
        out.y += weight * (.048f * wind - .05f * hit) + dig * .045f * settle;
        out.z -= drive * (.07f * hit - .025f * settle);
        out.pitch += weight * (9.f * wind - 12.f * hit + 2.f * settle);
        out.roll -= (5.f + 9.f * dig) * hit;
    }
    return out;
}
inline Pose sample(Frame const& f) { return sample(f, {}); }
} // namespace punchy
