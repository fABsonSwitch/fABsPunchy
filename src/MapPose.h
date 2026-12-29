#pragma once

#include <algorithm>
#include <cmath>
#include <optional>
#include <string_view>
#include "Motion.h"
#include <glm/gtc/matrix_transform.hpp>

namespace punchy::maps {

// Active spyglass zoom has already yielded to the native camera. Its
// idle model must be present before moving the wrist. Empty maps can
// use a stock sprite. Other reserved tools keep their native pass.
constexpr bool companion(std::string_view id,bool hasIdleModel) {
    if (!id.starts_with("minecraft:") || id=="minecraft:air") return false;
    if (id=="minecraft:spyglass") return hasIdleModel;
    return id=="minecraft:empty_map" || gripFor(id)!=Grip::Reserved;
}

// The native map still owns the right arm and paper. Only independent,
// equipped items can use the ordinary left wrist in the same render.
constexpr bool leftCompanion(std::string_view id,bool equipped,bool registered) {
    return equipped && !registered && companion(id,false) && id!="minecraft:empty_map";
}

struct Hands {
    std::optional<float> main,off;
    bool emptyOff{};

    static std::optional<float> height(float previous,float current,float alpha) {
        float h=std::lerp(previous,current,alpha);
        if (!std::isfinite(h)) return {};
        return std::clamp(h,0.f,1.f);
    }
};

// Left-hand adjustment in player animation pixels, shared by the sheet
// and the paired model sleeve. Matches map_hold_off_hand in the pack.
inline constexpr glm::vec3 leftShift{-.14f,.92f,-.38f};

// The native paper uses the world lens (70 degrees at the reference FOV).
// This square fits the 3.2d main-hand map in that lens, top left to bottom right.
// The normal points into the paper so a negative layer offset faces us.
inline glm::mat4 sheet(float handHeight,bool left=false) {
    static auto const basis=[] {
        glm::vec3 right{.46138988f,-.08609862f,.17235547f};
        glm::vec3 down{-.13082315f,-.46837401f,.11623721f};
        return glm::mat4{
            glm::vec4(right,0),glm::vec4(down,0),glm::vec4(glm::cross(right,down)*2.f,0),
            glm::vec4{.21885262f,-.12074627f,-1.13166078f,1.f}
        };
    }();
    auto result=basis;
    // animation.player.first_person.swap_item lowers the arm by ten pixels.
    result[3].y-=.5859375f*(1.f-std::clamp(handHeight,0.f,1.f));
    if (left) {
        // Reflect the pose about the camera, then reverse its U axis.
        // The sheet changes hands while names and compass directions stay readable.
        result[3]+=result[0];
        result[0]=-result[0];
        for (int i=0;i<4;++i) result[i].x=-result[i].x;
        result[3]+=glm::vec4{leftShift*glm::vec3{1,1,-1}*.05859375f,0};
    }
    return result;
}

// Local leftarm bind in animation.player.first_person.map_hold_off_hand.
// When the primary uses a custom arm transform this bind still belongs
// to the unmodified player frame, just like the live sheet.
inline glm::mat4 offArm(float height) {
    static auto const raised=[] {
        auto bind=glm::vec3{5-17.040533f,2+7.148826f,6.203308f};
        auto arm=glm::translate(glm::mat4{1},bind+leftShift*glm::vec3{1,-1,1});
        arm=glm::rotate(arm,glm::radians(-188.56324f),{0,0,1});
        arm=glm::rotate(arm,glm::radians(-6.46188f),{0,1,0});
        arm=glm::rotate(arm,glm::radians(79.96017f),{1,0,0});
        return glm::scale(arm,glm::vec3{1.066667f});
    }();
    auto arm=raised;
    arm[3].y+=10.f*(1.f-height);
    return arm;
}

// Both map_hold and map_hold_main_hand use this right shoulder.
// Mirror the authored left bind after removing its hand-specific adjustment.
inline glm::mat4 mainArm(float height) {
    auto arm=offArm(height);
    arm[3]-=glm::vec4(leftShift*glm::vec3{1,-1,1},0);
    arm[0]=-arm[0];
    for (int i=0;i<4;++i) arm[i].x=-arm[i].x;
    return arm;
}

// Compute the world-space change once at the paper layer. Reuse it for
// each subsequent native layer so its local depth and icon pose survive.
inline std::optional<glm::mat4> placement(glm::mat4 const& root,glm::mat4 const& paper,float height,bool left=false) {
    float determinant=glm::determinant(glm::mat3(paper));
    if (!std::isfinite(determinant) || std::abs(determinant)<1.e-14f) return {};
    // Bedrock 26.60 emits a 128-pixel raster with a seven-pixel margin.
    // Its cached mesh no longer exposes CPU bounds. Keep the native parent
    // so camera sway affects the wrist and every map layer together.
    auto target=glm::translate(glm::scale(sheet(height,left),glm::vec3(1.f/142.f)),{7,7,0});
    auto transform=root*target*glm::inverse(paper);
    for (int i=0;i<4;++i)
        if (!std::isfinite(glm::dot(transform[i],transform[i]))) return {};
    return transform;
}

} // namespace punchy::maps
