#pragma once
#include "HandProfiles.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <utility>

namespace punchy::editor {
// Only the changed row needs retaining. A mirror captures the destination
// hand, and a drag is one transaction even across many render frames.
struct History {
    struct Change {
        profiles::Target target{};
        profiles::Scope scope{};
        std::string key;
        bool off{};
        int field{-1};
        profiles::Values before{},after{};
        std::uint64_t at{};
    };
    static constexpr int limit=50;
    std::array<Change,limit> rows{};
    int cursor{},count{};
    Change pending{};
    bool active{};

    static std::uint64_t now() {
        using namespace std::chrono;
        return std::uint64_t(duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count());
    }
    void clear() noexcept {cursor=count=0;active=false;}
    void begin(profiles::Target target,profiles::Scope scope,std::string_view key,bool off,int field=-1) {
        pending={target,scope,std::string(key),off,field,profiles::get(target,scope,key,off)};
        active=true;
    }
    void commit(std::uint64_t stamp=now()) {
        if (!active) return;
        active=false;
        auto& c=pending;
        c.after=profiles::get(c.target,c.scope,c.key,c.off);
        if (c.before==c.after) return;
        c.at=stamp;
        // HandEditorPanel.recordField merges only consecutive edits of
        // the same field, hand, target and selection less than 1 s apart.
        if (cursor && c.field>=0) {
            auto& last=rows[cursor-1];
            if (c.field==last.field && c.at-last.at<1000 && c.target==last.target &&
                c.scope==last.scope && c.key==last.key && c.off==last.off && c.before==last.after) {
                last.after=c.after;
                last.at=c.at;
                count=cursor;
                return;
            }
        }
        if (cursor==limit) {
            std::move(rows.begin()+1,rows.end(),rows.begin());
            --cursor;
        }
        rows[cursor++]=std::move(c);
        count=cursor;
    }
    bool step(bool redo) {
        if (active || (redo ? cursor==count : !cursor)) return false;
        auto const& c=rows[redo?cursor:cursor-1];
        if (!profiles::restoreRow(c.target,c.scope,c.key,c.off,redo?c.before:c.after,redo?c.after:c.before)) {
            clear();
            return false;
        }
        cursor+=redo?1:-1;
        return true;
    }
};

// Event ordering survives a press and release between two frames. These
// commands are scoped to the open editor, including when Y belongs to a mod.
struct EditorKeys {
    unsigned modifiers{};
    enum Edit { None, Undo, Redo };
    bool shift() const {return (modifiers&7)!=0;}
    bool ctrl() const {return (modifiers&56)!=0;}
    Edit key(int code,bool down) {
        // Generic, left, right modifiers for Shift, Control and Alt.
        unsigned bit{};
        if (code>=0x10 && code<=0x12) bit=1u<<(3*(code-0x10));
        if (code>=0xa0 && code<=0xa5) bit=2u<<(3*((code-0xa0)/2)+(code&1));
        if (bit) {
            if (down) modifiers|=bit;
            else if (code<=0x12) modifiers&=~(7u*bit);
            else modifiers&=~(bit|(1u<<(3*((code-0xa0)/2))));
        }
        if (!down || !ctrl() || (modifiers&448)) return None;
        if (code=='Y') return Redo;
        if (code=='Z') return shift()?Redo:Undo;
        return None;
    }
};

// RowSpec.Slider rounds from the range minimum using Java Math.round.
// All seven shipped ranges use steps of 1, 1/2, 1/20, 1/100 or 1/200.
inline float sliderValue(double requested,profiles::Range r) {
    if (!(r.step>0) || !std::isfinite(requested)) return r.min;
    double scale=std::round(1./r.step),step=1./scale;
    double lo=std::round(r.min*scale)/scale,hi=std::round(r.max*scale)/scale;
    double index=std::round((std::clamp(requested,lo,hi)-lo)/step);
    return float(std::clamp((std::round(lo*scale)+index)/scale,lo,hi));
}
inline float sliderKey(double value,profiles::Range r,int code,bool shift) {
    if (code==0x24) return r.min; // Home
    if (code==0x23) return r.max; // End
    double delta=1./std::round(1./r.step);
    if (code==0x21 || code==0x22) delta=std::max(delta,.1*(double(r.max)-r.min));
    else if (shift) delta*=10;
    return sliderValue(value+((code==0x25 || code==0x22) ? -delta : delta),r);
}
} // namespace punchy::editor
