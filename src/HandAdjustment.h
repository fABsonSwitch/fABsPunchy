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
