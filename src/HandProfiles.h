#pragma once

#include <array>
#include <filesystem>
#include <map>
#include <memory>
#include <span>
#include <string>
#include <string_view>

namespace punchy::profiles {

enum class Target { Item, Arm, Line };
enum class Scope { Item, Group, Tag, All };

// XYZ offset, XYZ rotation in degrees, uniform scale, XYZ pivot.
using Values = std::array<float, 10>;
inline constexpr Values identity{0, 0, 0, 0, 0, 0, 1, 0, 0, 0};

struct Pose {
    Values item = identity;
    Values arm  = identity;
    Values line = identity;
    bool operator==(Pose const&) const = default;
};

struct Range { float min, max, step; };
Range range(Target, int index) noexcept;
bool editable(Target, Scope, int index) noexcept;

struct Snapshot {
    using Hands = std::array<Pose, 2>;
    using Table = std::map<std::string, Hands, std::less<>>;
    std::array<Table, 4> scopes;

    bool empty() const noexcept;
    // Supply canonical resource IDs. An empty id means the bare hand.
    Pose resolve(std::string_view id, bool off, std::string_view group = {},
                 std::span<std::string_view const> tags = {}) const noexcept;
};

// Changes are previewed immediately. Only save() writes hand_profiles.json.
bool start(std::filesystem::path const& configDir) noexcept;
void stop() noexcept;
std::shared_ptr<Snapshot const> read() noexcept;
bool dirty() noexcept;
bool save() noexcept;
void cancel() noexcept;

// Each editor value belongs to one scope. Matching adjustments combine at render time.
Values get(Target, Scope, std::string_view key, bool off) noexcept;
bool set(Target, Scope, std::string_view key, bool off, int index, float value) noexcept;
bool reset(Target, Scope, std::string_view key, bool off, int index = -1) noexcept;
// The selected hand is the source. The opposite hand receives the reflected pose.
bool mirror(Target, Scope, std::string_view key, bool off) noexcept;
// Restore a single editor transaction without overwriting later changes.
bool restoreRow(Target, Scope, std::string_view key, bool off,
                Values const& expected, Values const& replacement) noexcept;

} // namespace punchy::profiles
