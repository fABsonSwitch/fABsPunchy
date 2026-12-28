#pragma once

#include <string_view>

namespace punchy::settings {
inline bool matchesItemPattern(std::string_view pattern, std::string_view id) noexcept {
    // Registry IDs use ASCII. Fold both inputs without allocating on the render path.
    auto lower = [](char c) { return c >= 'A' && c <= 'Z' ? c + ('a' - 'A') : c; };
    if (id.empty()) return false;
    constexpr std::string_view air = "minecraft:air";
    if (id.size() == air.size()) {
        std::size_t i = 0;
        while (i < air.size() && lower(id[i]) == air[i]) ++i;
        if (i == air.size()) return false;
    }

    while (!pattern.empty() && static_cast<unsigned char>(pattern.front()) <= ' ') pattern.remove_prefix(1);
    while (!pattern.empty() && static_cast<unsigned char>(pattern.back()) <= ' ') pattern.remove_suffix(1);
    if (pattern.ends_with(':')) pattern.remove_suffix(1);
    if (pattern.empty()) return false;
    // A bare pattern (including one ending in a single colon) targets the namespace.
    if (pattern.find(':') == pattern.npos) id = id.substr(0, id.find(':'));

    // Only * and ? are special. On a mismatch let the last star consume one more byte.
    std::size_t p = 0, i = 0, star = pattern.npos, retry = 0;
    while (i < id.size()) {
        if (p < pattern.size() && pattern[p] == '*') {
            star = p++;
            retry = i;
        } else if (p < pattern.size() && (pattern[p] == '?' || lower(pattern[p]) == lower(id[i]))) {
            ++p;
            ++i;
        } else if (star != pattern.npos) {
            p = star + 1;
            i = ++retry;
        } else return false;
    }
    while (p < pattern.size() && pattern[p] == '*') ++p;
    return p == pattern.size();
}
} // namespace punchy::settings
