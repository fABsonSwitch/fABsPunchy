#pragma once
#include "HandProfiles.h"
#include "HeldModels.h"
#include <glm/gtc/matrix_transform.hpp>
#include <atomic>
#include <optional>

namespace punchy::fishing {
inline constexpr auto rod="minecraft:fishing_rod";
inline constexpr auto castModel="minecraft:fishing_rod#fishing_rod_cast_3d";
inline std::atomic<std::shared_ptr<glm::vec3 const>> tip;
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
    auto result=glm::inverse(transform)*clip;
    if (!(result.w>1.e-6f)) return {};
    glm::vec3 p=glm::vec3(result)/result.w;
    if (!finite(p)) return {};
    return p;
}

// The native cast is a 16-segment world-axis strip. Its origin may be
// relative to either endpoint, so match the span in both directions.
// Keep the bobber still. Linear correction retains the original sag and
// lets Physics Pro apply its own wind and collision offsets afterwards.
inline bool align(std::span<glm::vec3> points,glm::vec3 hook,glm::vec3 hand) {
    if (points.size()!=17 || !finite(hook) || !finite(hand) ||
        squared(hook)<=1.f || squared(hook)>128.f*128.f) return false;
    auto delta=points.front()-points.back();
    bool first=squared(hook-delta)<squared(hook+delta);
    auto span=first?delta:-delta;
    if (!(squared(hook-span)<3.24f)) return false;
    for (int i=1;i<16;++i) {
        auto residual=points[i]-points.back()-delta*(1.f-float(i)/16.f);
        if (!(residual.x*residual.x+residual.z*residual.z<.0001f && std::abs(residual.y)<32.f)) return false;
    }
    auto shift=hand-(hook-span);
    if (!finite(shift)) return false;
    for (int i=0;i<16;++i) points[first?16-i:i]+=shift*(1.f-float(i)/16.f);
    return true;
}
} // namespace punchy::fishing
