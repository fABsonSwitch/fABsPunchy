#pragma once
#include "ConsumePlayback.h"
#include <memory>

namespace punchy {
// The animation can outlive the use action. Hold a visual copy for that
// interval, without writing to the player's inventory or hand controller.
template<typename Stack>
class ConsumeDisplay {
    using Copy = std::shared_ptr<Stack const>;
    ConsumePlayback playback;
    Copy original, observed;
    Selection previous{};
    int last{-1};
    std::uint64_t revision{};
    bool sourceLeft{};
    Owner owner{};
    float speed{};
    void const* world{};
    static bool same(Stack const& a,Stack const& b) {
        return a.isNull() ? b.isNull() : !b.isNull() && a.sameItemAndAuxAndBlockData(b) && a.hasSameUserData(b);
    }
public:
    struct Frame {
        ConsumePlayback::Pose pose{};
        Copy visual;
        bool completed{};
    };
    bool playing() const {return playback.playing();}
    void clear() {*this={};}
    Frame update(clips::Bank const* bank, Selection key, void const* level, Owner provider, int tick, float partial,
                 float rate, Stack const& main, Stack const& off, Stack const& inUse,
                 Use kind, bool active, bool held, bool left, bool allowed, int potionTicks=-1) {
        if (!allowed || !bank || !level || !key.actor || tick<0 ||
            (provider!=Owner::Standalone && provider!=Owner::Build && provider!=Owner::Idle)) {
            clear();
            return {};
        }
        if (tick<last || tick-std::int64_t(last)>4 || key.actor!=previous.actor || key.dimension!=previous.dimension ||
            provider!=owner || speed!=rate || level!=world) clear();
        last=tick;
        previous=key;
        owner=provider;
        speed=rate;
        world=level;
        if (active && (kind==Use::None || inUse.isNull() || !same(inUse,left?off:main))) {
            clear();
            return {};
        }
        bool hand=active?left:sourceLeft;
        auto const& selected=hand?off:main;
        key.item=selected.isNull()?-1:selected.getId();
        bool swapped=original && !same(*original,selected) && same(*original,hand?main:off);
        // Holding Use through a same-slot replacement is not proof of a
        // finished drink. Preserve only an empty hand or a returned bottle.
        if (!active && original && !selected.isNull() && !same(*original,selected) &&
            !potions::drink(original->getTypeName(),sourceLeft).empty() &&
            selected.getTypeName()!="minecraft:glass_bottle") swapped=true;
        bool starts=active && held;
        if (!playback.playing() && !starts) {
            auto pose=playback.update(bank,key,{},tick,partial,rate,{Use::None,false,held});
            return {pose};
        }
        // Equality ignores count, but detects auxiliary values and user data.
        // A copy on change also distinguishes different potion effects.
        if (!observed || !same(*observed,selected)) {
            observed=std::make_shared<Stack>(selected);
            ++revision;
        }
        auto pose=playback.update(bank,key,selected.isNull()?std::string{}:selected.getTypeName(),tick,partial,rate,
                                  {kind,active,held,hand,swapped,false,revision,potionTicks});
        if (!pose.active) {
            original.reset();
            observed.reset();
            return {pose};
        }
        if (starts) {
            original=observed;
            sourceLeft=left;
        }
        if (!original) {clear();return {};}
        bool completed=pose.phase==ConsumePlayback::Phase::End && pose.forceOriginal && !same(*original,*observed);
        return {pose,pose.forceOriginal?original:observed,completed};
    }
};
} // namespace punchy
