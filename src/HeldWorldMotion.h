#pragma once
#include "HeldWorldData.h"
#include "Settings.h"
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace punchy::held {
inline Entry const* resolve(std::string_view name,settings::Config const& cfg) {
    if (!name.starts_with("minecraft:")) return nullptr;
    name.remove_prefix(10);
    if (!(name.ends_with("chest") || name.ends_with("piston") || name.ends_with("_boat") ||
          name.ends_with("_raft") || name.ends_with("minecart") || name=="enchanting_table")) return nullptr;
    for (auto const& row:entries) {
        if (row.id!=name) continue;
        switch (row.kind) {
        case Kind::Chest:    return cfg.disableChestModels ? nullptr : &row;
        case Kind::Piston:   return cfg.disablePistonModels ? nullptr : &row;
        case Kind::Boat:
        case Kind::Minecart: return cfg.disableBoatMinecartRaftModels ? nullptr : &row;
        case Kind::Table:    return cfg.disableEnchantingTableModels ? nullptr : &row;
        }
    }
    return nullptr;
}

// The Java predicate tests block identity, even when the block isn't powered.
// Include the split Bedrock IDs for the same vanilla states.
constexpr bool redstone(std::string_view id) {
    if (!id.starts_with("minecraft:")) return false;
    id.remove_prefix(10);
    constexpr std::string_view sources[]{
        "redstone_block","redstone_torch","unlit_redstone_torch","redstone_wall_torch","redstone_wire",
        "repeater","powered_repeater","unpowered_repeater","comparator","powered_comparator","unpowered_comparator",
        "lever","observer","daylight_detector","daylight_detector_inverted","target","tripwire_hook",
        "note_block","noteblock","dispenser","dropper","hopper","powered_rail","golden_rail",
        "detector_rail","activator_rail","sculk_sensor","calibrated_sculk_sensor",
    };
    if (id.ends_with("_button") || id.ends_with("_pressure_plate")) return true;
    for (auto source:sources) if (id==source) return true;
    return false;
}

struct Pose {
    float lid{}, lift{}, paddle{}, extension{}, floatHead{}, bookLift{}, open{}, flip{}, time{};
    bool operator==(Pose const&) const = default;
};
struct Inputs {
    int tick{};
    float partial{}, delta{}, vy{}, fall{};
    bool grounded{}, powered{}, shelf{};
    float turn{}; // The single random draw in [0,1] for an eligible page flip.
};

struct Motion {
    enum class Sound { None, Out, In };
    float lids[3]{};
    float lift{}, extension{}, head{}, bookLift{};
    float open{}, lastOpen{}, flip{}, lastFlip{}, flipTarget{}, flipVelocity{};
    int equip{}, seen{}, lastUpdate{-1}, age{};
    bool powered{};
    Sound sound{};

    Pose advance(Entry const& entry,Inputs in) {
        sound=Sound::None;
        auto sat=[](float x){return std::clamp(x,0.f,1.f);};
        auto damp=[s=std::clamp(in.delta,0.f,.1f)*20.f](float base) {
            return 1.f-std::pow(base,s);
        };
        auto target=in.grounded ? 0.f : sat(sat(-in.vy/.3f)+sat(in.fall/2)*.75f);
        Pose p;
        if (entry.kind==Kind::Chest || entry.cargo==Cargo::Chest) {
            auto& lid=lids[entry.kind==Kind::Chest ? 0 : entry.kind==Kind::Boat ? 1 : 2];
            p.lid=lid=std::lerp(lid,target,damp(target>lid?.95f:.30f));
        }
        if (entry.kind==Kind::Boat || entry.kind==Kind::Minecart) {
            auto t=.65f*target;
            lift=std::lerp(lift,t,t>lift?.1f:.12f);
            p.lift=.3f*lift;
            if (entry.kind==Kind::Boat && in.vy<-.01f) p.paddle=std::min(1.275f,-in.vy*1.275f);
        }
        if (entry.kind==Kind::Piston && in.delta>0) {
            p.extension=extension=std::lerp(extension,in.powered?.95f:0.f,damp(.25f));
            auto t=in.grounded ? 0.f : .65f*std::max(sat(-in.vy/.6f),sat(in.fall/6))*1.15f;
            auto factor=damp(t>head?.92f:.65f);
            if (in.grounded && head>0) factor=std::min(1.f,factor*1.5f);
            p.floatHead=head=std::lerp(head,t,factor);
            if (in.powered!=powered) {
                powered=in.powered;
                sound=powered?Sound::Out:Sound::In;
            }
        }
        if (entry.kind==Kind::Table) {
            // Java extracts the interpolated book state before ticking the held copy.
            auto alpha=sat(in.partial);
            p.bookLift=bookLift;
            p.time=float(age)+alpha;
            p.open=std::lerp(lastOpen,open,alpha);
            p.flip=std::lerp(lastFlip,flip,alpha);
            if (in.tick-seen>4) equip=in.tick;
            seen=in.tick;
            bool unfold=seen-equip>=20;
            auto t=.65f*target;
            bookLift=std::lerp(bookLift,t,t>bookLift?.1f:.06f);
            lastOpen=open;
            lastFlip=flip;
            open=std::lerp(open,unfold?1.f:0.f,.18f);
            if (lastUpdate!=in.tick) {
                lastUpdate=in.tick;
                if (unfold && in.shelf) flipTarget+=(sat(in.turn)-.5f)*.6f;
                else flipTarget*=.6f;
                flipVelocity=(flipVelocity+(flipTarget-flip)*.4f)*.9f;
                flip+=flipVelocity;
                ++age;
            }
        }
        return p;
    }
};
} // namespace punchy::held
