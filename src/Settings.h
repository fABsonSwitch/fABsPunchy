#pragma once

#include "MixPreferences.h"
#include <filesystem>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace punchy::settings {
struct Config {
    bool enableMod{true};
    bool autoPerspective{};
    bool builtInModSupport{true};
    std::vector<std::string> apiDisabledIds;
    bool providerEnabled(std::string_view id) const noexcept;
    bool showArms{true};
    bool showEmptyOffhand{};
    bool interfaceSounds{true};
    bool items3D{true};
    bool enableSway{true};
    bool disableArmPhysics{};
    bool disableNativeItemPhysics{};
    bool disableResourcePackModelParts{};
    bool disableBoatFirstPersonAnimations{};
    bool disableBoatMinecartRaftModels{};
    bool disableChestModels{};
    bool disablePistonModels{};
    bool disableEnchantingTableModels{};
    bool disableNewKeyframeMoves{true};
    bool enableCustomWalk{true};
    bool enableSprintArmSwing{true};
    bool enableFallArmAnimation{true};
    bool enableClimbAnimation{true};
    bool enableSwimAnimation{true};
    bool enableCrawlAnimation{true};
    bool enableElytraFlightAnimation{true};
    bool enableCameraAnimations{true};
    bool enableFreezeShake{true};
    bool enableFreezeArmOverlay{true};
    bool enableMud{true};
    bool enableBurn{true};
    bool renderArmorArmsFP{true};
    bool enableParticles{true};
    bool enableModelPartsGlow{true};
    bool enableBlurGlowAtDark{true};
    bool disableEnhancedFireArmEffects{};
    float animationSpeed{5.5f};
    float inspectVolume{1.f};
    float sprintArmSwingIntensity{1.f};
    float sprintArmSwingSpeed{}; // Zero is the normal pace.
    // Windows virtual keys. Leave the reworked sword action unbound to avoid G conflicts.
    int inspectKey{'I'}, inspectOldKey{'J'}, inspectReworkKey{}, editorKey{'P'};
    std::array<int,mix::MaxTriggers> triggerKeys{};
    mix::Preferences animationMix;
    std::vector<std::string> itemBlacklist;
    // Derived from the exact minecraft:air sentinel, outside wildcard matching.
    bool emptyHandVanilla{};
    using Dual = std::map<std::string, bool, std::less<>>;
    Dual blacklistApplyDualHanded;
    enum class Scope { None, Hand, Both };
    Scope exclusion(std::string_view id) const noexcept;
    bool blocked(std::string_view id) const noexcept;
    bool blockedHand(std::string_view id, std::string_view other) const noexcept;
};

// Keep a single immutable snapshot for all decisions in a render pass.
std::shared_ptr<Config const> read() noexcept;
bool start(std::filesystem::path const& configDir,std::vector<mix::Row> rows={},
           std::vector<mix::Trigger> triggers={}) noexcept;
bool stop() noexcept;
} // namespace punchy::settings
