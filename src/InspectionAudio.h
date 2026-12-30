#pragma once
#include "ClipBank.h"
#include "Gesture.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <string_view>

namespace punchy {
// First-person inspection effects only. Never dispatch an arbitrary sound
// name from a clip. The two shipped pickaxe tracks each have 13 cues.
class InspectionAudio {
    struct Event { std::string_view effect; char const* sound; };
    static constexpr Event events[]{
        {"firstspinv2","fabs_punchy.inspect.firstspinv2"}, {"spin2","fabs_punchy.inspect.spin2"},
        {"move3","fabs_punchy.inspect.move3"}, {"sword-attack2","fabs_punchy.inspect.sword_attack2"},
        {"lastspinv2","fabs_punchy.inspect.lastspinv2"}, {"move1","fabs_punchy.inspect.move1"},
        {"move2","fabs_punchy.inspect.move2"}, {"move4","fabs_punchy.inspect.move4"},
        {"move32","fabs_punchy.inspect.move32"}, {"hitrockv2","fabs_punchy.inspect.hitrockv2"},
        {"diamond","fabs_punchy.inspect.diamond"}
    };
    Inspection owner{};
    std::size_t next{};
public:
    struct Batch {
        std::array<char const*,13> sounds{};
        std::size_t count{};
        float volume{};
        template<class Play>
        void dispatch(Play const& play) const {
            for (std::size_t i=0;i<count;++i) play(sounds[i],volume,1.f);
        }
    };
    Batch sample(Inspection const& action, clips::Clip const* clip, float progress, float gain) {
        if (!action.actor || !clip || !clip->renderable || !(clip->length>0.f) ||
            (action.replacementSeconds<=0 && action.style!=InspectStyle::General && action.style!=InspectStyle::Pickaxe)) {
            *this={};
            return {};
        }
        if (!(progress>=0 && progress<=1)) return {};
        if (owner.actor!=action.actor || owner.start!=action.start ||
            owner.style!=action.style || owner.offhand!=action.offhand) {
            owner=action;
            next=0;
        }
        Batch result;
        // McClipSounds scales UI effects by .25. The controller advances
        // even at volume zero so unmuting cannot replay skipped effects.
        if (std::isfinite(gain) && gain>.001f) result.volume=.25f*std::min(1.f,gain);
        float time=progress*clip->length;
        while (next<clip->cues.size() && clip->cues[next].time<=time) {
            auto const& cue=clip->cues[next++];
            if (cue.kind!=clips::Cue::Sound || !result.volume || result.count>=result.sounds.size()) continue;
            for (auto const& e:events) if (cue.value==e.effect) {
                result.sounds[result.count++]=e.sound;
                break;
            }
        }
        return result;
    }
};
} // namespace punchy
