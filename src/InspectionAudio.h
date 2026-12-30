#pragma once
#include "ClipBank.h"
#include "Gesture.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <string_view>

namespace punchy {
// The Java animation manager stops only sounds started by the interrupted
// playback. Keep handles on the render thread, apart from keyboard state.
// A missing or replaced engine must never receive the previous one's IDs.
class ClipVoices {
public:
    struct Playback {
        std::uint64_t actor{};
        int start{};
        InspectStyle style{};
        bool left{};
        std::uint32_t trigger{};
        double end{};
        bool operator==(Playback const&) const = default;
    };
    static Playback inspection(Inspection const& i,float rate) {
        if (!i.actor || !(rate>0) || i.replayProgress>=0) return {};
        return {i.actor,i.start,i.style,i.offhand,i.trigger,i.start+20.*i.seconds()/rate};
    }
private:
    std::array<std::uint64_t,13> handles{};
    std::size_t count{};
    Playback owner{};
    void const* engine{};
    void const* level{};
public:
    template<class Stop> void reconcile(void const* world,double now,Playback next,Stop stop) {
        if (!count || (world==level && owner==next && now>=owner.start && now<owner.end)) return;
        if (level==world && now>=owner.start && now<owner.end)
            for (std::size_t i=0;i<count;++i) stop(engine,handles[i]);
        count=0;
    }
    void retain(void const* backend,void const* world,Playback current,std::uint64_t handle) {
        if (!backend || !world || !current.actor || !handle || handle==~std::uint64_t{}) return;
        if (backend!=engine || world!=level || current!=owner) count=0;
        engine=backend; level=world; owner=current;
        if (count<handles.size() && std::find(handles.begin(),handles.begin()+count,handle)==handles.begin()+count)
            handles[count++]=handle;
    }
};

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
            owner.style!=action.style || owner.offhand!=action.offhand || owner.trigger!=action.trigger) {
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
