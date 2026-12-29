#include "HandAdjustment.h"
#include "Offhand.h"
#include <cassert>
#include <iostream>
#include <cmath>
using namespace punchy;
using namespace glm;
int main(int argc,char** argv) {
    if (argc!=2) return 2;
    auto dir=std::filesystem::path(argv[1])/"config";
    auto left=models::read(dir/"lanterns_third_left.bin");
    offhand::LanternArms arms;
    auto profiles=offhand::read(dir/"lanterns_offhand.bin",left,&arms);
    float worst{},before{},worstScale{},worstPoint{};
    unsigned cases{},broken{};
    for (auto& [id,model]:left) {
        vec4 bar{};
        for (size_t i=93;i<99;++i) for (auto& p:model[0].quads[i]) bar+=vec4(p.x,p.y,p.z,1.f)/24.f;
        bar.w=1;
        for (float right:{.1f,.5f,.75f,1.f,1.5f,3.f})
        for (float off:{.1f,.5f,.75f,1.f,1.5f,3.f})
        for (int i=-2;i<=2;++i)
        for (float angle:{-55.f,0.f,55.f})
        for (bool lights:{false,true}) {
            profiles::Values a{.025f*i,.01f*i,.05f,-7.f*i,12.f*i,9.f*i,right};
            profiles::Values b{.02f*i,.01f,-.05f,-20.f*i,-19.f*i,16.f*i,off};
            auto mainPose=editor::delta(a,vec3(armFrame()[3]));
            auto otherPose=editor::delta(b,vec3(armFrame(true)[3]));
            mat4 arm{1},item{1};
            if (lights) LanternMotion::apply(arm,item,{angle,angle/2},true,1,&arms[1]);
            otherPose=otherPose*arm;
            auto actual=travelSleeve(mainPose,otherPose);
            auto root=mainPose*armModelFrame();
            auto pos=vec3{5,2,0}+actual.shift*vec3{1,-1,1};
            auto rot=(actual.turn+vec3{95,48,-115})*vec3{-1,1,-1};
            auto original=root*translate(mat4{1},pos)*mat4(clips::boneBasis(rot));
            auto reconstructed=scale(original,vec3(actual.scale));
            auto target=otherPose*armFrame(true);
            auto grip=inverse(armFrame(true))*vec4(LanternMotion::hook(true,&arms[1]),1);
            float error=length(reconstructed*grip-target*grip);
            float prior=length(original*grip-target*grip);
            float scaleError=std::abs(actual.scale-off/right);
            before=std::max(before,prior);
            worst=std::max(worst,error);
            worstScale=std::max(worstScale,scaleError);
            if (prior>.001f) ++broken;
            if (lights) {
                auto pt=editor::delta(b,vec3(armFrame(true)[3]))*item*profiles.at(id)*bar;
                worstPoint=std::max(worstPoint,length(reconstructed*grip-pt));
            }
            ++cases;
        }
    }
    std::cout<<"sleeve scale cases "<<cases<<", previous drift > .001 in "<<broken<<", worst "<<before
             <<", corrected "<<worst<<", max scale error "<<worstScale<<", corrected hook drift "<<worstPoint<<std::endl;
    return !(cases==10800 && broken>0 && worst<.00002f && worstPoint<.00002f && worstScale<.00003f);
}
