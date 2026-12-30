#pragma once
#include "ClipBank.h"
#include "Gesture.h"

namespace punchy::inspect_timing {
inline clips::Clip const* findClip(clips::Bank const* bank,std::string_view name,bool left=false,
                                   std::uint32_t trigger=0) {
    if (!bank || (!trigger && name.empty())) return nullptr;
    auto mix=clips::MixLookup::active;
    auto selected=trigger ? (mix && mix->bank==bank ? mix->trigger(trigger,left) : nullptr)
                          : bank->pick(name,name.starts_with("sword_inspect")?"triggerable":"inspect",left);
    if (!selected || !selected->renderable || !(selected->length>0)) return nullptr;
    auto const& arm=selected->tracks[left ? clips::LeftArm : clips::RightArm];
    return arm.position.empty() && arm.rotation.empty() ? nullptr : selected;
}

// TriggerableStateMachine polls matching main-hand entries before offhand.
inline TriggerPress choose(clips::Bank const* bank,std::vector<mix::Trigger> const& controls,
                           unsigned edges,bool main,bool off) {
    for (int left:{0,1}) {
        if (left?!off:!main) continue;
        for (std::size_t i=0;i<controls.size() && i<mix::MaxTriggers;++i)
            if ((edges&(1u<<i)) && findClip(bank,{},left!=0,controls[i].token))
                return {controls[i].token,left!=0};
    }
    return {};
}

// Re-evaluate a recording with the same local mix as the live renderer.
// The replay packet already stores the global animation rate. The clip's
// own speed belongs in the duration, exactly once.
inline bool replacement(clips::Bank const& bank,std::string_view name,clips::Clip const& clip) {
    auto base=bank.clips.find(name);
    return base==bank.clips.end() || &base->second!=&clip;
}
inline float duration(float length,float speed) {
    if (length>0 && speed>0 && std::isfinite(length/speed)) return length/speed;
    return 0.f;
}
} // namespace punchy::inspect_timing
