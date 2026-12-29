#pragma once

#include "mc/legacy/ActorRuntimeID.h"
#include "mc/world/actor/Actor.h"
#include "mc/world/item/ItemStack.h"
#include <optional>
#include <string_view>

namespace punchy {

// One cache per local view. The renderer may borrow the result until the
// next prop or actor change. Clear it when the inspection or world ends.
class InspectProp {
    std::optional<::ItemStack> stack;
    ::ActorRuntimeID owner{};
    ::ILevel const* level{};
    std::string_view selected{};

public:
    void clear() noexcept {
        stack.reset();
        selected = {};
        owner = {};
        level = nullptr;
    }

    [[nodiscard]] ::ItemStack const* get(::Actor& actor, std::string_view id) noexcept {
        // Only known animation props are supported. Keep a view
        // into a literal, never the caller's temporary item name.
        constexpr std::string_view ore = "minecraft:diamond_ore";
        constexpr std::string_view diamond = "minecraft:diamond";
        constexpr std::string_view arrow = "minecraft:arrow";
        constexpr std::string_view flint = "minecraft:flint";
        if ((id != ore && id != diamond && id != arrow && id != flint) || !actor.hasRuntimeID()) {
            clear();
            return nullptr;
        }
        auto const entity = actor.getRuntimeID();
        auto const* world = actor.mLevel;
        if (selected != id || owner != entity || level != world) {
            clear();
            selected = id == ore ? ore : id == arrow ? arrow : id == flint ? flint : diamond;
            owner = entity;
            level = world;
            // Cache failed lookups too. Do not allocate every frame if the
            // registry cannot resolve this prop in the current view.
            try {
                auto& item = stack.emplace();
                item.reinit(selected, 1, 0);
                if (item.isNull() || item.getTypeName() != selected) stack.reset();
            } catch (...) {
                stack.reset();
            }
        }
        return stack && !stack->isNull() ? &*stack : nullptr;
    }
};
} // namespace punchy

