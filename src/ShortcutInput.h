#pragma once
#include <array>
#include <cstdint>
#include <mutex>

namespace punchy {
// Only an unmodified key-down may start an action. A physical sample can
// sustain or release it, but cannot turn a rejected chord into a new press.
class ShortcutInput {
public:
    using Keys=std::array<int,4>;
    static constexpr unsigned inspect=1,classic=2,rework=4,editor=8;
    static unsigned bit(Keys const& keys,int code) {
        if (code>0) for (unsigned i=0;i<keys.size();++i)
            if (code==keys[i]) return 1u<<i;
        return 0;
    }
private:
    std::mutex mutex;
    Keys keys{};
    std::uint64_t owner{};
    unsigned held{},accepted{},pending{};
public:
    // The return value represents an editor press, including the shortcut
    // that closes its own modal. All other editor controls stay independent.
    bool event(Keys const& bindings,int code,bool down,bool rejected,bool modal) {
        auto key=bit(bindings,code);
        if (!key) return false;
        std::lock_guard lock(mutex);
        if (keys!=bindings) return false;
        if (!down) {
            held&=~key;
            accepted&=~key;
            return false;
        }
        if (held&key) return false;
        held|=key;
        if (rejected || (!owner && !modal)) return false;
        if (key==editor) return true;
        if (!modal) {
            accepted|=key;
            pending|=key;
        }
        return false;
    }
    unsigned frame(Keys const& bindings,std::uint64_t actor,unsigned physical,bool modified) {
        std::lock_guard lock(mutex);
        if (!actor || owner!=actor || keys!=bindings) {
            keys=bindings;
            owner=actor;
            held=physical;
            accepted=pending=0;
            return 0;
        }
        held&=physical;
        accepted&=held;
        if (modified) {
            held|=physical;
            accepted=pending=0;
        }
        auto result=pending|accepted;
        pending=0;
        return result;
    }
};
} // namespace punchy
