#pragma once
#include "ClipBank.h"
#include "Motion.h"

namespace punchy::clips {
struct ActionPose {
    Clip const* clip{};
    float time{};
};

// Use the original start, repeat and finish tracks as a group. A missing
// phase must leave the whole stroke on the built-in motion path.
struct Stroke {
    std::string_view start, loop, end;
};
constexpr Stroke miningStroke(std::string_view id) {
    if (id.empty() || id == "minecraft:air")
        return {"new_punch_start", "new_punch_loop", "new_punch_end"};
    if (!id.starts_with("minecraft:")) return {};
    if (id.ends_with("_pickaxe") || id.ends_with("_hoe") || id == "minecraft:mace")
        return {"new_mining_forward_start", "new_mining_forward_loop", "new_mining_forward_end"};
    if (id.ends_with("_axe"))
        return {"new_mining_sideways_start", "new_mining_sideways_loop", "new_mining_sideways_end"};
    if (id.ends_with("_shovel"))
        return {"new_mining_digging_start", "new_mining_digging_loop", "new_mining_digging_end"};
    return {};
}

inline ActionPose actionPose(Bank const& bank, Frame const& frame, Swing const& event,
                             std::uint64_t actor, std::string_view id, float rate) {
    if (!actor || actor != event.actor || event.firstTick < 0 || event.firstTick > event.tick ||
        event.tick > frame.tick || !validFrame(frame) || !std::isfinite(rate) || rate <= 0 ||
        frame.grip != gripFor(id)) return {};
    auto find = [&](std::string_view name) -> Clip const* {
        auto it = bank.clips.find(name);
        return it != bank.clips.end() && it->second.renderable ? &it->second : nullptr;
    };
    auto elapsed = (double(frame.tick - event.firstTick) + frame.partial) * rate / 20.;
    if (event.action == Action::Swing && frame.grip == Grip::Fist) {
        auto punch = find("new_punch_attack");
        if (punch && elapsed * punch->speed < punch->length)
            return {punch, float(elapsed * punch->speed)};
        return {};
    }
    if (event.action != Action::Mine) return {};
    auto names = miningStroke(id);
    if (names.start.empty()) return {};
    auto start = find(names.start), loop = find(names.loop), end = find(names.end);
    if (!start || !loop || !end) return {};
    double lead = double(start->length) / start->speed;
    double period = double(loop->length) / loop->speed;
    if (elapsed < lead) return {start, float(elapsed * start->speed)};
    // Bedrock sends individual accepted swings. Match the repeat window
    // in HandState and leave the loop at its shared pose with the end clip.
    double window = (double(event.tick - event.firstTick) + 8.) * rate / 20.;
    double stop = lead + period * std::max(0., std::ceil((window - lead) / period));
    if (elapsed < stop)
        return {loop, float(std::fmod(elapsed - lead, period) * loop->speed)};
    if ((elapsed - stop) * end->speed < end->length)
        return {end, float((elapsed - stop) * end->speed)};
    return {};
}
} // namespace punchy::clips
