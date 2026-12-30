#include "HandProfiles.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <nlohmann/json.hpp>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <fstream>
#include <mutex>
#include <optional>
#include <stdexcept>

namespace punchy::profiles {

Range range(Target target, int index) noexcept {
    bool line = target == Target::Line;
    if (index < 0 || index >= 10) return {};
    if (index < 3) return line ? Range{-32, 32, .05f} : Range{-2, 2, .005f};
    if (index < 6) return line ? Range{-720, 720, 1} : Range{-180, 180, .5f};
    if (index == 6) return line ? Range{.01f, 10, .01f} : Range{.1f, 3, .01f};
    return {-1, 1, .005f};
}

bool editable(Target target, Scope scope, int index) noexcept {
    if (scope < Scope::Item || scope > Scope::All || index < 0 || index >= 10) return false;
    switch (target) {
    case Target::Item: return true;
    case Target::Arm:  return index < 7 && (scope != Scope::All || index < 3 || index == 6);
    case Target::Line: return index < 7 && scope == Scope::Item;
    }
    return false;
}

namespace {
using Json = nlohmann::json;
using View = std::string_view;
using Ptr = std::shared_ptr<Snapshot const>;
using Hands = Snapshot::Hands;
constexpr View air = "minecraft:air";
constexpr View rod = "minecraft:fishing_rod";
constexpr std::array scopesByName{"item", "group", "tag", "all"};
constexpr std::array targetsByName{"item", "arm", "line"};
constexpr std::array fields{&Pose::item, &Pose::arm, &Pose::line};
constexpr size_t maxBytes = 4 * 1024 * 1024;

Ptr const blank = std::make_shared<Snapshot const>();
std::atomic<Ptr> current{blank};
std::mutex writer;
Ptr saved = blank;
std::filesystem::path file;
std::optional<std::string> original;

View tagKey(View key) noexcept {
    return key.starts_with('#') ? key.substr(1) : key;
}

std::string canonical(Scope scope, View key) {
    if (scope == Scope::All) return {};
    if (scope == Scope::Item && key.empty()) key = air;
    if (scope == Scope::Tag) key = tagKey(key);
    if (key.empty() || key.size() > 256) throw std::invalid_argument("Missing or oversized key");
    if (scope == Scope::Group) {
        if (std::any_of(key.begin(), key.end(), [](unsigned char c) { return c < 32; }))
            throw std::invalid_argument("Invalid grip group");
    } else {
        auto colon = key.find(':');
        if (key.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_:/.-") != View::npos ||
            colon == 0 || colon == key.size() - 1 || colon != key.rfind(':'))
            throw std::invalid_argument("Invalid resource ID");
        if (scope == Scope::Item && colon == View::npos) {
            if (key.size() > 246) throw std::invalid_argument("Oversized resource ID");
            return "minecraft:" + std::string(key);
        }
    }
    return std::string(key);
}

bool allowed(Target target, Scope scope, View key) noexcept {
    if (!editable(target, scope, 0)) return false;
    if (target == Target::Line) return key == rod;
    return target == Target::Arm || scope != Scope::Item || key != air;
}

float snapped(float value, Range r) noexcept {
    float steps = std::round(1.f / r.step);
    return std::round(std::clamp(value, r.min, r.max) * steps) / steps;
}

template <typename F>
bool change(Target target, Scope scope, View key, bool off, bool reflect, F apply) noexcept {
    try {
        std::lock_guard lock(writer);
        if (file.empty()) return false;
        auto name = canonical(scope, key);
        if (!allowed(target, scope, name)) return false;
        auto before = read();
        auto next = std::make_shared<Snapshot>(*before);
        auto& table = next->scopes[size_t(scope)];
        auto& hands = table[name];
        auto field = fields[size_t(target)];
        Values values = hands[off].*field;
        apply(values);
        hands[reflect ? !off : off].*field = values;
        if (hands == Hands{}) table.erase(name);
        if (before->scopes != next->scopes) {
            if (saved->scopes == next->scopes) current.store(saved);
            else current.store(std::move(next));
        }
        return true;
    } catch (...) { return false; }
}

std::optional<std::string> loadFile(std::filesystem::path const& path) {
    if (!std::filesystem::exists(path)) return {};
    auto length = std::filesystem::file_size(path);
    if (length > maxBytes) throw std::length_error("Hand profile file too large");
    std::ifstream stream(path, std::ios::binary);
    std::string text(size_t(length), '\0');
    if (!stream.read(text.data(), std::streamsize(length)) || stream.peek() != EOF)
        throw std::runtime_error("Cannot read hand profiles");
    return text;
}

template <size_t N>
size_t namedIndex(Json const& name, std::array<char const*, N> const& names) {
    auto it = std::find(names.begin(), names.end(), name.get<std::string>());
    if (it == names.end()) throw std::invalid_argument("Unknown profile name");
    return size_t(it - names.begin());
}

Ptr decode(std::string const& text) {
    auto doc = Json::parse(text);
    if (doc.size() != 2 || doc.at("version") != 1 || !doc.at("profiles").is_array())
        throw std::invalid_argument("Unrecognized hand profiles");
    auto result = std::make_shared<Snapshot>();
    for (auto const& row : doc.at("profiles")) {
        auto scope = Scope(namedIndex(row.at("scope"), scopesByName));
        auto target = Target(namedIndex(row.at("target"), targetsByName));
        auto key = row.at("key").get<std::string>();
        auto off = row.at("off").get<bool>();
        auto const& values = row.at("values");
        if (row.size() != 5 || canonical(scope, key) != key || !allowed(target, scope, key) ||
            !values.is_array() || values.size() != identity.size())
            throw std::invalid_argument("Invalid hand profile");
        auto& dest = result->scopes[size_t(scope)][key][off].*fields[size_t(target)];
        if (dest != identity) throw std::invalid_argument("Duplicate hand profile");
        for (int i = 0; i < 10; ++i) {
            if (!values.at(i).is_number()) throw std::invalid_argument("Missing numeric hand profile value");
            auto value = values.at(i).get<float>();
            auto r = range(target, i);
            if (!std::isfinite(value) || value < r.min || value > r.max ||
                (!editable(target, scope, i) && value != identity[i]))
                throw std::invalid_argument("Invalid hand profile value");
            dest[i] = snapped(value, r);
        }
        if (dest == identity) throw std::invalid_argument("Empty hand profile");
    }
    return result;
}

std::string encode(Snapshot const& snapshot) {
    Json rows = Json::array();
    for (size_t i = 0; i < snapshot.scopes.size(); ++i) {
        for (auto const& [key, hands] : snapshot.scopes[i]) {
            for (size_t h = 0; h < hands.size(); ++h) {
                for (size_t t = 0; t < fields.size(); ++t) {
                    auto const& values = hands[h].*fields[t];
                    if (values == identity) continue;
                    rows.push_back({{"scope", scopesByName[i]}, {"key", key}, {"off", h != 0},
                                    {"target", targetsByName[t]}, {"values", values}});
                }
            }
        }
    }
    return Json{{"version", 1}, {"profiles", std::move(rows)}}.dump(2) + "\n";
}

bool replaceFile(std::string const& text) {
    if (text.size() > maxBytes) return false;
    std::filesystem::create_directories(file.parent_path());
    auto temp = file;
    temp += L".tmp." + std::to_wstring(GetCurrentProcessId());
    HANDLE handle = CreateFileW(temp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (handle == INVALID_HANDLE_VALUE) return false;
    DWORD written{};
    bool ok = WriteFile(handle, text.data(), DWORD(text.size()), &written, nullptr) &&
              written == text.size() && FlushFileBuffers(handle);
    if (!CloseHandle(handle)) ok = false;
    if (ok && MoveFileExW(temp.c_str(), file.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) return true;
    DeleteFileW(temp.c_str());
    return false;
}
} // namespace

bool Snapshot::empty() const noexcept {
    return std::all_of(scopes.begin(), scopes.end(), [](auto const& table) { return table.empty(); });
}

Pose Snapshot::resolve(View id, bool off, View group, std::span<View const> tags) const noexcept {
    Pose result;
    if (empty()) return result;
    if (id.empty()) id = air;
    // Group and tag edits are live deltas, including the deviation from unit scale.
    auto combine = [&](Scope scope, View key) {
        auto const& table = scopes[size_t(scope)];
        auto it = table.find(key);
        if (it == table.end()) return;
        Pose const& layer = it->second[off];
        for (int i = 0; i < 10; ++i) {
            if (id != air) result.item[i] += layer.item[i] - identity[i];
            result.arm[i] += layer.arm[i] - identity[i];
        }
        if (scope == Scope::Item && id == rod) result.line = layer.line;
    };
    combine(Scope::All, {});
    if (!group.empty()) combine(Scope::Group, group);
    for (size_t i = 0; i < tags.size(); ++i) {
        auto key = tagKey(tags[i]);
        auto prior = tags.first(i);
        if (!std::any_of(prior.begin(), prior.end(), [key](View tag) { return tagKey(tag) == key; }))
            combine(Scope::Tag, key);
    }
    combine(Scope::Item, id);
    for (int i = 0; i < 10; ++i) {
        auto r = range(Target::Item, i);
        result.item[i] = std::clamp(result.item[i], r.min, r.max);
        result.arm[i] = std::clamp(result.arm[i], r.min, r.max);
    }
    return result;
}

Ptr read() noexcept { return current.load(); }

Values get(Target target, Scope scope, View key, bool off) noexcept {
    try {
        auto name = canonical(scope, key);
        if (!allowed(target, scope, name)) return identity;
        auto snap = read();
        auto const& table = snap->scopes[size_t(scope)];
        auto it = table.find(name);
        if (it != table.end()) return it->second[off].*fields[size_t(target)];
    } catch (...) {}
    return identity;
}

bool set(Target target, Scope scope, View key, bool off, int index, float value) noexcept {
    if (!editable(target, scope, index) || !std::isfinite(value)) return false;
    return change(target, scope, key, off, false, [&](Values& v) { v[index] = snapped(value, range(target, index)); });
}

bool reset(Target target, Scope scope, View key, bool off, int index) noexcept {
    if (index != -1 && !editable(target, scope, index)) return false;
    return change(target, scope, key, off, false, [index](Values& v) {
        if (index == -1) v = identity;
        else v[index] = identity[index];
    });
}

bool mirror(Target target, Scope scope, View key, bool off) noexcept {
    return change(target, scope, key, off, true, [](Values& v) {
        for (int i : {0, 4, 5, 7}) v[i] = -v[i];
    });
}

bool restoreRow(Target target, Scope scope, View key, bool off,
                Values const& expected, Values const& replacement) noexcept {
    for (int i = 0; i < int(replacement.size()); ++i) {
        auto value = replacement[i];
        if (!std::isfinite(value) || (!editable(target, scope, i) && value != identity[i]) ||
            snapped(value, range(target, i)) != value) return false;
    }
    return change(target, scope, key, off, false, [&](Values& v) {
        if (v != expected) throw std::invalid_argument("Changed hand adjustment");
        v = replacement;
    });
}

bool start(std::filesystem::path const& configDir) noexcept {
    std::lock_guard lock(writer);
    current.store(blank);
    saved = blank;
    file.clear();
    original.reset();
    try {
        if (configDir.empty()) return false;
        auto path = configDir / "hand_profiles.json";
        auto text = loadFile(path);
        auto snap = text ? decode(*text) : blank;
        file = std::move(path);
        original = std::move(text);
        saved = std::move(snap);
        current.store(saved);
        return true;
    } catch (...) { return false; }
}

void stop() noexcept {
    std::lock_guard lock(writer);
    current.store(blank);
    saved = blank;
    original.reset();
    file.clear();
}

bool dirty() noexcept {
    std::lock_guard lock(writer);
    return read() != saved;
}

bool save() noexcept {
    std::lock_guard lock(writer);
    if (file.empty()) return false;
    auto snap = read();
    if (snap == saved) return true;
    try {
        auto text = encode(*snap);
        if (loadFile(file) != original || !replaceFile(text)) return false;
        original = std::move(text);
        saved = std::move(snap);
        return true;
    } catch (...) { return false; }
}

void cancel() noexcept {
    std::lock_guard lock(writer);
    current.store(saved);
}

} // namespace punchy::profiles
