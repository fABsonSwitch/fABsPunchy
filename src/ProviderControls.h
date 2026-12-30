#pragma once
#include <atomic>
#include <map>
#include <mutex>
#include <string>
#include <string_view>

namespace punchy::providers {
// The client and grip bridge share this internal table. No module callback
// or provider-owned memory is retained. A slot outlives menu registration.
struct Row {
    std::string id;
    std::string option;
};
using Filter = bool(*)(std::string_view) noexcept;
using Listener = void(*)(Row&) noexcept;
inline std::atomic<Filter> filter{};
inline std::mutex mutex;
inline std::map<std::string, Row, std::less<>> rows;
inline Listener listener{};

inline bool enabled(std::string_view id) noexcept {
    auto f=filter.load();
    return !f || f(id);
}
inline void announce(std::string const& id) noexcept {
    try {
        std::lock_guard lock(mutex);
        if (rows.contains(id)) return;
        auto [entry,added]=rows.emplace(id,Row{id,"grip_"+std::to_string(rows.size())});
        if (added && listener) listener(entry->second);
    } catch (...) {} // Registration succeeds even if optional menu rows cannot be created.
}
inline void listen(Listener fn) {
    std::lock_guard lock(mutex);
    listener=fn;
    if (fn) for (auto& entry:rows) fn(entry.second);
}
} // namespace punchy::providers
