#pragma once
#include <glm/glm.hpp>
#include <cmath>
#include <cstdint>
#include <optional>

namespace punchy::paddles {
// Java 3.2d oar_rest.oar. The 60 stock stroke keys share this bind.
// The part transform accepts model pixels, already mirrored at the arm.
inline glm::mat4 placement(bool left) {
    float side=left?1.f:-1.f;
    // ArmPoses.FLIP * T(3.25,-8,1) * Rz(-90) * Rx(-90), conjugated
    // by X reflection for the left arm. Both source and result are pixels.
    return {{0,-side,0,0},{0,0,-1,0},{side,0,0,0},{3.25f*side,8,1,1}};
}

inline constexpr glm::vec4 grip{0,1,-3.25f,1}; // OarClearance projects the fist onto the shaft.
inline bool finite(glm::mat4 const& m) {
    for(int i=0;i<4;++i)for(int j=0;j<4;++j)
        if(!std::isfinite(m[i][j])) return false;
    return true;
}

// In a native actor pass the hull and the rendered arms can have different
// projections. Convert X and Y at the same eye Z, without copying either
// camera's clipping interval to the other. Exclude UI and orthographic views.
inline std::optional<glm::mat4> cameraBridge(glm::mat4 const& hand,glm::mat4 const& world) {
    auto usable=[](glm::mat4 const& p) {
        return finite(p) && std::abs(p[2][3])>.95f && std::abs(p[2][3])<1.05f &&
            std::abs(p[3][3])<1.e-6f && std::abs(p[1][0])+std::abs(p[0][1])<1.e-6f &&
            std::abs(p[0][3])+std::abs(p[1][3])<1.e-6f &&
            std::abs(p[0][0])>.05f && std::abs(p[1][1])>.05f;
    };
    if(!usable(hand) || !usable(world) || hand[2][3]*world[2][3]<=0) return {};
    glm::mat4 result{1.f};
    auto ratio=world[2][3]/hand[2][3];
    for(int i=0;i<2;++i) {
        auto q=world[i][i];
        result[i][i]=ratio*hand[i][i]/q;
        result[2][i]=(ratio*hand[2][i]-world[2][i])/q;
        result[3][i]=(ratio*hand[3][i]-world[3][i])/q;
        if(result[i][i]<.25f || result[i][i]>4.f || std::abs(result[2][i])>1 ||
           std::abs(result[3][i])>.1f) return {};
    }
    if(!finite(result))return {};
    return result;
}

struct Identity {
    std::uint64_t rider{},vehicle{};
    int dimension{},tick{-1};
    float alpha{};
    bool samePass(Identity const& b)const {
        return rider && vehicle && rider==b.rider && vehicle==b.vehicle && dimension==b.dimension &&
            tick>=0 && tick==b.tick && alpha>=0 && alpha<=1 && b.alpha>=0 && b.alpha<=1 &&
            std::abs(alpha-b.alpha)<.0001f;
    }
};
struct Arms {
    Identity source{};
    glm::mat4 lens{1};
    // Eye-space transforms of final arm model pixels, with any hand edits applied.
    glm::mat4 eye[2]{glm::mat4{1},glm::mat4{1}};
    bool visible[2]{};
    std::optional<glm::mat4> local(bool left) const {
        if(!visible[left])return {};
        auto const& a=eye[left];
        float unit=std::abs(glm::determinant(glm::mat3{a}));
        if(!finite(a) || !(unit>1.e-6f && unit<.02f))return {};
        auto m=a*placement(left);
        auto p=m*grip;
        if(!(std::abs(p.w-1)<.0001f) || glm::length(glm::vec3{p})>3.f)return {};
        return m;
    }
    std::optional<glm::mat4> world(bool left,Identity const& id,
                                  glm::mat4 const& worldView,glm::mat4 const& worldLens) const {
        if(!source.samePass(id) || !finite(worldView))return {};
        float det=std::abs(glm::determinant(worldView));
        if(!(det>.5f && det<2.f))return {};
        auto m=local(left);
        auto bridge=cameraBridge(lens,worldLens);
        if(!m || !bridge || (lens*(*m)*grip).w<.04f)return {};
        auto pose=glm::inverse(worldView)*(*bridge)*(*m);
        return finite(pose) ? std::optional<glm::mat4>{pose} : std::nullopt;
    }
};
} // namespace punchy::paddles
