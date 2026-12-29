#pragma once
#include "HandProfiles.h"
#include "HeldModels.h"
#include <glm/gtc/matrix_transform.hpp>
#include <atomic>
#include <array>
#include <optional>

namespace punchy::fishing {
inline constexpr auto rod="minecraft:fishing_rod";
inline constexpr auto castModel="minecraft:fishing_rod#fishing_rod_cast_3d";
inline std::atomic<std::shared_ptr<glm::vec3 const>> tip;
inline std::atomic_bool lineHookReady{};
inline bool finite(glm::vec3 p) {
    return std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z);
}
inline float squared(glm::vec3 p) {return glm::dot(p,p);}
inline bool editable(std::string_view id,bool off,bool configured,bool available) {
    return id==rod && !off && configured && available;
}

// Punchy's modelTip uses all quad corners, sixteen power iterations and
// the mean of the last 2.5 percent at each end. The exported hand mesh
// already has its grip at the origin and uses model pixels.
inline std::optional<glm::vec3> modelTip(models::Model const& model) {
    auto each=[&](auto visit) {
        for(auto const& layer:model) for(auto const& quad:layer.quads) for(auto const& v:quad)
            visit(glm::vec3{v.x,v.y,v.z});
    };
    glm::vec3 mean{};
    unsigned count{};
    each([&](glm::vec3 p){mean+=p;++count;});
    if (count<4 || !finite(mean)) return {};
    mean/=float(count);
    glm::mat3 covariance(0.f);
    each([&](glm::vec3 p){covariance+=glm::outerProduct(p-mean,p-mean);});
    glm::vec3 axis=glm::normalize(glm::vec3{1.f});
    for(int i=0;i<16;++i) {
        auto next=covariance*axis;
        if (!(squared(next)>=1.e-8f) || !finite(next)) return {};
        axis=glm::normalize(next);
    }
    float low=INFINITY,high=-INFINITY;
    each([&](glm::vec3 p){auto d=glm::dot(p,axis);low=std::min(low,d);high=std::max(high,d);});
    if (!(high-low>1.e-5f)) return {};
    float band=std::max(1.e-5f,(high-low)*.025f);
    glm::vec3 a{},b{};
    unsigned na{},nb{};
    each([&](glm::vec3 p){
        auto d=glm::dot(p,axis);
        if (d<=low+band) {a+=p;++na;}
        if (d>=high-band) {b+=p;++nb;}
    });
    if (!na || !nb) return {};
    a/=float(na);b/=float(nb);
    return squared(a)>squared(b)?a:b;
}

// Line edits are relative to the automatic tip. The proxy uses model
// pixels and applies scale, X/Y/Z rotations, then local translation.
inline glm::vec3 adjust(glm::vec3 point,profiles::Values const& v) {
    if (v==profiles::identity) return point;
    auto m=glm::scale(glm::mat4{1},glm::vec3{v[6]});
    m=glm::rotate(m,glm::radians(v[3]),{1,0,0});
    m=glm::rotate(m,glm::radians(v[4]),{0,1,0});
    m=glm::rotate(m,glm::radians(v[5]),{0,0,1});
    return glm::vec3(m*glm::vec4(point+glm::vec3{v[0],v[1],v[2]},1.f));
}

// Held geometry is camera-relative. Preserve screen space when the hand
// and world use different FOVs, including while sprinting.
inline std::optional<glm::vec3> project(glm::vec3 point,glm::mat4 const& model,glm::mat4 const& view,
                                        glm::mat4 const& hand,glm::mat4 const& world) {
    auto basis=glm::mat4(glm::mat3(view));
    auto clip=hand*basis*model*glm::vec4(point,1.f);
    auto transform=world*basis;
    if (!(clip.w>1.e-6f) || !(std::abs(glm::determinant(transform))>=1.e-8f)) return {};
    // When the material and item already share the same projection,
    // preserve the captured point exactly, even for a very short near plane.
    if (hand==world) {
        glm::vec4 item=model*glm::vec4(point,1.f);
        if (!(item.w>1.e-6f)) return {};
        glm::vec3 p=glm::vec3(item)/item.w;
        if (!finite(p)) return {};
        return p;
    }
    auto result=glm::inverse(transform)*clip;
    if (!(result.w>1.e-6f)) return {};
    glm::vec3 p=glm::vec3(result)/result.w;
    if (!finite(p)) return {};
    return p;
}

// Bedrock's item renderer normally submits this strip with the sprite.
// Only replace a missing line after a successful custom rod draw.
using Line=std::array<glm::vec3,17>;
inline std::optional<Line> missing(bool submitted,bool native,std::optional<glm::vec3> tipPoint,
                                   glm::vec3 hook,bool simulated) {
    if (submitted || native || !tipPoint || !finite(*tipPoint) || !finite(hook) ||
        squared(hook)>128.f*128.f || squared(hook-*tipPoint)<1.e-8f) return {};
    glm::vec3 hand=*tipPoint;
    // The physics renderer recognises the local player by the distance
    // from the eye to the hand. A long rod can extend past its 1.8 m gate.
    // Offer it a near hand, then repin its displaced strip to the true tip.
    if (simulated && squared(hand)>1.f) hand=glm::normalize(hand);
    float bend=.5f*std::abs(hook.y-hand.y);
    Line points{};
    for(int i=0;i<=16;++i) {
        float u=float(i)/16.f;
        points[i]=glm::mix(hand,hook,u)-glm::vec3{0,bend*u*(1.f-u),0};
    }
    return points;
}
inline bool pin(std::span<glm::vec3> points,glm::vec3 hand) {
    if (points.size()!=17 || !finite(hand)) return false;
    auto shift=hand-points.front();
    if (!finite(shift)) return false;
    for (int i=0;i<16;++i) points[i]+=shift*(1.f-float(i)/16.f);
    return true;
}

// The native cast is a 16-segment world-axis strip. Its origin may be
// relative to either endpoint, so match the span in both directions.
// Keep the bobber and any simulated displacements from the chord intact.
inline bool align(std::span<glm::vec3> points,glm::vec3 hook,glm::vec3 hand,bool simulated=false) {
    if (points.size()!=17 || !finite(hook) || !finite(hand) ||
        squared(hook)<=1.f || squared(hook)>128.f*128.f) return false;
    auto delta=points.front()-points.back();
    bool first=squared(hook-delta)<squared(hook+delta);
    auto span=first?delta:-delta;
    if (!(squared(hook-span)<3.24f)) return false;
    for (int i=1;i<16;++i) {
        auto residual=points[i]-points.back()-delta*(1.f-float(i)/16.f);
        // Physics Pro's rope can already have lateral wind and collision
        // displacement. Its setting limits line length to 30 blocks.
        if (!(residual.x*residual.x+residual.z*residual.z<(simulated?32.f*32.f:.0001f) &&
              std::abs(residual.y)<32.f)) return false;
    }
    auto shift=hand-(hook-span);
    if (!finite(shift)) return false;
    for (int i=0;i<16;++i) points[first?16-i:i]+=shift*(1.f-float(i)/16.f);
    return true;
}
} // namespace punchy::fishing
