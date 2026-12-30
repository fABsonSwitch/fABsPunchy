#pragma once
#include <array>
#include <cstdint>
#include <mutex>

namespace punchy {
// Only an unmodified key-down may start an action. A physical sample can
// sustain or release it, but cannot turn a rejected chord into a new press.
class ShortcutInput {
public:
    using Keys=std::array<int,32>;
    static constexpr unsigned inspect=1,classic=2,rework=4,editor=8;
    static constexpr bool lookKey(int code) { return code>=0x61 && code<=0x69; }
    static constexpr bool hasLookKey(Keys const& keys) {
        for (int code:keys) if (lookKey(code)) return true;
        return false;
    }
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
    unsigned modifiers{};
    bool fullKeyboard{};

    // The event queue can still contain Ctrl-down, P-down and both releases
    // when the Windows key state already reads "up". Keep the event order.
    // Each group holds generic, left and right virtual-key bits.
    static constexpr unsigned modifier(int code) {
        if (code>=0x10 && code<=0x12) return 1u<<(3*(code-0x10)); // Shift, Ctrl, Alt
        if (code>=0xa0 && code<=0xa5) return 2u<<(3*((code-0xa0)/2)+(code&1));
        if (code==0x5b || code==0x5c) return 1u<<(9+code-0x5b);
        return 0;
    }
public:
    // The return value represents an editor press, including the shortcut
    // that closes its own modal. All other editor controls stay independent.
    bool event(Keys const& bindings,int code,bool down,bool rejected,bool modal) {
        auto key=bit(bindings,code);
        auto mod=modifier(code);
        if (!key && !mod) return false;
        std::lock_guard lock(mutex);
        if (mod) {
            if (down) modifiers|=mod;
            else if (code>=0x10 && code<=0x12) modifiers&=~(7u*mod);
            else if (code>=0xa0 && code<=0xa5) modifiers&=~(mod|modifier(0x10+(code-0xa0)/2));
            else modifiers&=~mod;
            return false;
        }
        if (keys!=bindings) return false;
        if (!down) {
            held&=~key;
            accepted&=~key;
            return false;
        }
        if (held&key) return false;
        held|=key;
        if (rejected || modifiers || (!owner && !modal) || (fullKeyboard && lookKey(code))) return false;
        if (key==editor) {
            accepted=0;
            pending=editor;
            return true;
        }
        if (!modal && !(pending&editor)) {
            accepted|=key;
            pending|=key;
        }
        return false;
    }
    unsigned frame(Keys const& bindings,std::uint64_t actor,unsigned physical,bool modified,
                   bool keyboardLook=false) {
        std::lock_guard lock(mutex);
        if (!actor || owner!=actor || keys!=bindings || fullKeyboard!=keyboardLook) {
            if (!actor || owner!=actor) modifiers=0;
            keys=bindings;
            owner=actor;
            fullKeyboard=keyboardLook;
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
        // Imported actions consume key-down edges, never held repeats.
        auto result=(pending|(accepted&(inspect|classic|rework)))&~editor;
        pending=0;
        return result;
    }
};
} // namespace punchy
