#pragma once
#include "PaddleClearance.h"
namespace punchy::paddles {
// Bedrock uses an east-zero hull yaw. The hand lens and the world lens
// can differ. Apply clearance about the hand-space grip before conversion.
struct HullFrame {
    Hull hull;
    glm::mat4 eyeToWorld{1},eyeToHull{1};
    static std::optional<HullFrame> from(glm::vec3 base,float boatYaw,float width,float height,
                                        glm::mat4 const& view,glm::mat4 const& handLens,
                                        glm::mat4 const& worldLens) {
        float d=std::abs(glm::determinant(view));
        if(!finite(view) || !(d>.5f && d<2.f) || !(glm::length(base)<5.f) ||
           !(width>.5f && width<3.f && height>.1f && height<2.f) || !std::isfinite(boatYaw))return {};
        auto bridge=cameraBridge(handLens,worldLens);
        if(!bridge)return {};
        auto rad=glm::radians(boatYaw);
        auto s=std::sin(rad),c=std::cos(rad);
        glm::mat4 hullToWorld{{-s,0,c,0},{0,1,0,0},{c,0,s,0},{base,1}};
        HullFrame f;
        f.eyeToWorld=glm::inverse(view)*(*bridge);
        f.eyeToHull=glm::inverse(hullToWorld)*f.eyeToWorld;
        if(!finite(f.eyeToHull) || !finite(f.eyeToWorld))return {};
        f.hull={glm::vec3(f.eyeToHull[3]),width*.5f,height};
        return f;
    }
    glm::mat4 adjust(glm::mat4 const& paddle)const{return hull.correct(paddle,eyeToHull);}
    std::optional<glm::mat4> world(Arms const& arms,Identity const& now,bool left)const{
        if(!arms.source.samePass(now))return {};
        auto pose=arms.local(left);
        if(!pose || (arms.lens*(*pose)*grip).w<.04f)return {};
        auto result=eyeToWorld*adjust(*pose);
        return finite(result)?std::optional<glm::mat4>{result}:std::nullopt;
    }
};
}
