#pragma once
#include "ClipBank.h"

namespace punchy::inspect_timing {
inline clips::Clip const* findClip(clips::Bank const* bank,std::string_view name,bool left=false) {
    if (!bank || name.empty()) return nullptr;
    auto selected=bank->pick(name,name.starts_with("sword_inspect")?"triggerable":"inspect",left);
    if (!selected || !selected->renderable || !(selected->length>0)) return nullptr;
    auto const& arm=selected->tracks[left ? clips::LeftArm : clips::RightArm];
    return arm.position.empty() && arm.rotation.empty() ? nullptr : selected;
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
