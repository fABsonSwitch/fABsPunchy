#pragma once
#include "HandProfiles.h"
#include "Change.h"

namespace punchy::editor {
inline glm::mat4 delta(profiles::Values const& v,glm::vec3 anchor){
    if(v==profiles::identity)return glm::mat4{1.f};
    auto pivot=anchor+glm::vec3{-v[7],v[8],-v[9]};
    auto m=glm::translate(glm::mat4{1},pivot+glm::vec3{-v[0],v[1],-v[2]});
    m=glm::rotate(m,glm::radians(-v[3]),{1,0,0});
    m=glm::rotate(m,glm::radians(v[4]),{0,1,0});
    m=glm::rotate(m,glm::radians(-v[5]),{0,0,1});
    return glm::translate(glm::scale(m,glm::vec3{v[6]}),-pivot);
}

inline glm::mat4 itemDelta(profiles::Values const& values,bool left) {
    return delta(values,Change::palm(left));
}

constexpr bool nativeWeapon(std::string_view id, bool left) {
    return id.starts_with("epicfight:") && handItem(id) && (!left || id.ends_with("_dagger"));
}

// A native attachment can be batched into the player, with no independent
// item draw. Express only the movement relative to its parent arm. The
// empty-hand animation shifts rightItem by (.35, .75, -2.45) model pixels.
inline clips::ItemBonePose nativeGrip(glm::mat4 const& arm,glm::mat4 const& item,bool left) {
    if (arm==item) return {};
    auto const& bind=armFrame(left);
    auto parent=arm*bind;
    if (!(std::abs(glm::determinant(glm::mat3(parent)))>1.e-9f)) return {};
    auto local=glm::inverse(parent)*item*bind;
    auto scale=glm::length(glm::vec3(local[0]));
    if (!(scale>1.e-6f) || !std::isfinite(scale)) return {};
    auto pivot=left?glm::vec3{1,7,1}:glm::vec3{-.65f,6.25f,-1.45f};
    auto shift=glm::vec3(local*glm::vec4(pivot,1))-pivot;
    auto turn=clips::boneAngles(glm::mat3(local)/scale);
    return {turn*glm::vec3{-1,1,-1},shift*glm::vec3{1,-1,1},scale};
}

inline profiles::Pose duringPass(profiles::Snapshot const& data,profiles::Pose held,
                                 bool left,Change::PassProfile const& profile) {
    auto empty=data.resolve("minecraft:air",left,"Empty hand");
    auto const& all=data.scopes[size_t(profiles::Scope::All)];
    auto global=all.find(std::string_view{});
    for(int i=0;i<10;++i) {
        auto& value=held.arm[i];
        value=empty.arm[i]+profile.share[left]*(value-empty.arm[i]);
        // At the meeting point only offset and X rotation approach
        // the global pose. Keep scale, yaw, roll and the edited pivot.
        if(i<4) {
            auto base=global==all.end()?profiles::identity[i]:global->second[left].arm[i];
            value+=profile.meeting*(base-value);
        }
    }
    return held;
}
} // namespace punchy::editor
