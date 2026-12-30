#pragma once
#include "PaddlePose.h"
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <algorithm>

namespace punchy::paddles {
struct Hull {
    glm::vec3 eye{};
    float halfWidth{},gunwale{};
    // Smoothly maintain clearance around the hull. The scale and the
    // ten evenly spaced shaft samples match OarClearance.clear in 3.2d.
    glm::vec3 clear(glm::vec3 palm,glm::vec3 blade)const {
        auto above=[](float value,float floor) {
            auto d=(value-floor)/.08f;
            return d>30.f?value:floor+.08f*std::log1p(std::exp(d));
        };
        auto sat=[](float a){return std::clamp(a,0.f,1.f);};
        float sx=blade.x<0?-1.f:1.f,sz=blade.z<0?-1.f:1.f;
        auto x=std::abs(blade.x),z=std::abs(blade.z);
        x+=(above(x,.95f)-x)*(1.f-sat((z-1.25f)/.25f));
        auto y=above(blade.y,.1f),height=y;
        auto rail=gunwale+.04f;
        float ex=sx*eye.x,ez=sz*eye.z;
        auto rim=[&](float a,float e,float bound,float b,float other,float limit) {
            if(a<=bound || a-e<=.001f)return;
            float t=(bound-e)/(a-e);
            if(t>.001f && std::abs(other+(b-other)*t)<limit)
                height=std::max(height,eye.y+(rail-eye.y)/t);
        };
        rim(x,ex,halfWidth,blade.z,eye.z,1.f);
        rim(z,ez,1.f,x,ex,halfWidth);
        y=above(y,height);
        float needed=y;
        for(int i=1;i<=10;++i){
            float t=float(i)/10.f;
            float u=std::abs(palm.x+(sx*x-palm.x)*t);
            float v=std::abs(palm.z+(blade.z-palm.z)*t);
            float weight=sat((halfWidth+.06f-u)/.06f)*sat((1.06f-v)/.06f);
            if(weight>0 && palm.y+(y-palm.y)*t<rail){
                float goal=palm.y+(rail-palm.y)/t;
                needed=std::max(needed,y+(goal-y)*weight);
            }
        }
        return {sx*x,std::max(y,std::min(needed,std::max(y,palm.y))),blade.z};
    }
    // The hand clip owns the grip. Adjust only the blade direction.
    glm::mat4 correct(glm::mat4 const& paddle,glm::mat4 const& toBoat)const {
        if(!finite(paddle) || !finite(toBoat) || !(halfWidth>0 && halfWidth<2 && gunwale>0 && gunwale<2) ||
           !(std::abs(glm::determinant(toBoat))>1.e-5f))return paddle;
        auto fromBoat=glm::inverse(toBoat);
        auto point=[](glm::mat4 const& m,glm::vec3 p){return glm::vec3(m*glm::vec4(p,1));};
        glm::vec3 hold{paddle*grip},blade{paddle*glm::vec4(-.5f,0,11.5f,1)};
        glm::vec3 palm=point(toBoat,hold),now=blade;
        auto axis=blade-hold;
        float length=glm::length(axis);
        if(!(length>1.e-4f))return paddle;
        for(int i=0;i<4;++i){
            auto p=point(toBoat,now);
            auto target=clear(palm,p);
            if(glm::dot(target-p,target-p)<1.e-8f)break;
            auto dir=point(fromBoat,target)-hold;
            if(!(glm::dot(dir,dir)>1.e-8f))break;
            now=hold+glm::normalize(dir)*length;
        }
        auto turned=now-hold;
        if(!(glm::dot(turned,turned)>1.e-8f))return paddle;
        glm::quat q{glm::normalize(axis),glm::normalize(turned)};
        auto correction=glm::translate(glm::translate(glm::mat4{1},hold)*glm::mat4_cast(q),-hold);
        auto result=correction*paddle;
        return finite(result)?result:paddle;
    }
};
} // namespace punchy::paddles
