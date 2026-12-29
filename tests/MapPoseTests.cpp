#include "ArmFrame.h"
#include "LanternMotion.h"
#include "Traversal.h"
#include "MapPose.h"
#include <cassert>
#include <cstdio>
using namespace punchy;

static glm::vec2 project(glm::vec3 point,float w=1122,float h=630) {
    float f=h*.5f/std::tan(glm::radians(35.f));
    assert(point.z<-.05f);
    return {w*.5f-f*point.x/point.z,31.f+h*.5f+f*point.y/point.z};
}

int main() {
    static_assert(maps::leftCompanion("minecraft:goat_horn",true,false));
    static_assert(maps::leftCompanion("minecraft:lantern",true,false));
    static_assert(!maps::leftCompanion("minecraft:goat_horn",false,false));
    static_assert(!maps::leftCompanion("minecraft:goat_horn",true,true));
    static_assert(!maps::leftCompanion("minecraft:filled_map",true,false));
    static_assert(!maps::leftCompanion("minecraft:shield",true,false));
    for (bool model:{false,true}) {
        for (auto id:{"minecraft:lantern","minecraft:soul_lantern","minecraft:apple",
                      "minecraft:empty_map","minecraft:iron_sword","minecraft:stone"})
            assert(maps::companion(id,model));
        for (auto id:{"minecraft:filled_map","minecraft:map","minecraft:bow","minecraft:crossbow",
                      "minecraft:shield","minecraft:fishing_rod","minecraft:iron_spear",
                      "minecraft:trident","minecraft:air","mod:lantern",""})
            assert(!maps::companion(id,model));
        assert(maps::companion("minecraft:spyglass",model)==model);
    }
    auto const sheet=maps::sheet(1.f);
    glm::vec3 u=sheet[0],v=sheet[1],z=sheet[2],tl=sheet[3];
    assert(std::abs(glm::length(u)-.5f)<1.e-6f && std::abs(glm::length(v)-.5f)<1.e-6f);
    assert(std::abs(glm::dot(u,v))<1.e-6f && glm::dot(tl,z)>0.f);
    // Three visible corners and the offscreen lower-right prediction.
    assert(glm::distance(project(tl),{648,394})<.01f);
    assert(glm::distance(project(tl+u),{880,443})<.01f);
    assert(glm::distance(project(tl+v),{600,607})<.01f);
    assert(glm::distance(project(tl+u+v),{854,706})<1.f);
    assert(glm::distance(project(tl,1722,665),{953,414})<1.f);
    assert(glm::distance(project(tl+u,1722,665),{1198,466})<1.f);
    assert(glm::distance(project(tl+v,1722,665),{902,639})<1.f);
    // Matching rightarm bind on the stock first-person player frame.
    auto root=glm::scale(glm::translate(glm::mat4{1},{0,-.206436f,0}),{.05859375f,-.05859375f,-.05859375f});
    auto arm=glm::translate(root,{-5+17.040533f,2+7.148826f,6.203308f});
    arm=glm::rotate(arm,glm::radians(188.56324f),{0,0,1});
    arm=glm::rotate(arm,glm::radians(6.46188f),{0,1,0});
    arm=glm::rotate(arm,glm::radians(79.96017f),{1,0,0});
    arm=glm::scale(arm,glm::vec3{1.066667f});
    // A mapped right hand retains the authored shoulder, swap height
    // and player parent when frost, mud or fire is drawn over it.
    for (int step=0;step<=20;++step) {
        float h=step*.05f;
        auto expected=arm;
        expected[3].y-=.5859375f*(1.f-h);
        auto mapped=root*maps::mainArm(h);
        auto fx=mapped*glm::inverse(armFrame())*armFrame();
        for (int i=0;i<4;++i) {
            assert(glm::length(mapped[i]-expected[i])<1.e-6f);
            assert(glm::length(fx[i]-expected[i])<1.e-6f);
        }
    }
    auto reference=armToWorld(glm::mat4{1})*armFrame();
    // Bring the hand forward to account for the 70 degree world lens.
    reference[3].z+=.07402495f;
    for (int i=0;i<4;++i) assert(glm::length(arm[i]-reference[i])<1.e-6f);
    auto tip=project(arm*glm::vec4(1,10,-2,1));
    auto rightEdge=std::lerp(project(tl+u).x,project(tl+u+v).x,
        (tip.y-project(tl+u).y)/(project(tl+u+v).y-project(tl+u).y));
    assert(tip.x<=rightEdge && rightEdge-tip.x<16.f);
    assert(std::abs(tip.y-577.f)<5.f);
    for (int i=-1;i<=101;++i) {
        auto h=i*.01f;
        auto lowered=maps::sheet(h);
        for (int j=0;j<3;++j) assert(lowered[j]==sheet[j]);
        assert(std::abs(lowered[3].y-tl.y+.5859375f*(1.f-std::clamp(h,0.f,1.f)))<1.e-6f);
    }
    for (float yaw:{0.f,90.f,-70.f}) for (float pitch:{-90.f,0.f,45.f,63.f,90.f}) {
        auto camera=glm::rotate(glm::mat4{1},glm::radians(pitch),{1,0,0});
        camera=glm::rotate(camera,glm::radians(yaw),{0,1,0});
        for (float scale:{.0059375f,.00296875f}) {
            constexpr float first=-7,span=142;
            auto paper=glm::translate(glm::inverse(camera),{.1f,-.2f,-1.2f});
            paper=glm::rotate(paper,glm::radians(-75.f),{1,0,0});
            paper=glm::scale(paper,glm::vec3{scale});
            auto delta=maps::placement(glm::inverse(camera),paper,1);
            assert(delta);
            auto corrected=camera**delta*paper;
            assert(glm::length(corrected*glm::vec4(first,first,0,1)-sheet[3])<1.e-5f);
            assert(glm::length(corrected*glm::vec4(first+span,first,0,1)-sheet[3]-sheet[0])<1.e-5f);
            auto marker=glm::rotate(glm::translate(glm::mat4{1},{64,64,-.1f}),1.2f,{0,0,1});
            auto icon=camera**delta*(paper*marker);
            for (int i=0;i<4;++i) assert(glm::length(icon[i]-(corrected*marker)[i])<1.e-5f);
            assert(icon[3].z>(corrected*glm::vec4(64,64,0,1)).z);
        }
    }
    assert(!maps::placement(glm::mat4{1},glm::mat4{0},1));
    auto const left=maps::sheet(1.f,true);
    assert(glm::determinant(glm::mat3(left))>0);
    assert(glm::distance(project(left[3]),{230,420})<3.f);
    assert(glm::distance(project(left[3]+left[0]),{467,374})<3.f);
    assert(glm::distance(project(left[3]+left[0]+left[1]),{520,587})<3.f);
    for (float length:{9.5f,10.f}) {
        auto wrist=project(root*maps::offArm(1.f)*glm::vec4{-1,length,-2,1});
        auto a=project(left[3]),b=project(left[3]+left[1]);
        auto edge=std::lerp(a.x,b.x,(wrist.y-a.y)/(b.y-a.y));
        assert(wrist.x>edge && wrist.x-edge<16.f);
    }
    for (float x:{0.f,.1f,.5f,.9f,1.f}) for (float y:{0.f,.5f,1.f}) {
        auto p=sheet*glm::vec4{1-x,y,0,1};
        auto q=left*glm::vec4{x,y,0,1};
        auto shift=glm::vec4{maps::leftShift*glm::vec3{1,1,-1}*.05859375f,0};
        assert(glm::length(q-p*glm::vec4{-1,1,1,1}-shift)<1.e-6f);
        assert(project(q+left[0]*.01f).x>project(q).x);
        assert(project(q+left[1]*.01f).y>project(q).y);
        assert((q-left[2]*.01f).z>q.z);
    }
    maps::Hands both{maps::Hands::height(0,1,.2f),maps::Hands::height(1,0,.2f),false};
    assert(both.main==.2f && both.off==.8f);
    auto offPaper=maps::placement(glm::mat4{1},glm::mat4{1},*both.off,true);
    auto mainPaper=maps::placement(glm::mat4{1},glm::mat4{1},*both.main);
    assert(offPaper && mainPaper && (*offPaper)[3].x<0 && (*mainPaper)[3].x>0);
    assert((*offPaper)[3].y>(*mainPaper)[3].y);
    assert(!maps::Hands::height(NAN,NAN,.5f));
    assert(maps::Hands::height(-.01f,0,0.f)==0.f);
    assert(maps::Hands::height(1,1.01f,1.f)==1.f);
    for (int frame=0;frame<240;++frame) {
        auto t=float(frame)*.0625f;
        auto view=glm::rotate(glm::mat4{1},t,{0,1,0});
        auto sway=glm::rotate(glm::mat4{1},.1f*std::sin(t),{1,0,0});
        auto target=glm::inverse(view)*sway*root*maps::offArm(.5f+.5f*std::sin(t*.5f));
        auto motion=glm::rotate(glm::translate(glm::mat4{1},{.15f*std::cos(t),0,0}),t,{0,0,1});
        if (frame%2) {
            auto item=motion;
            LanternMotion::apply(motion,item,{30.f*std::sin(t),20.f*std::cos(t)},false);
            auto hook=glm::vec4(LanternMotion::hook(false),1);
            assert(glm::length(motion*hook-item*hook)<1.e-5f);
        }
        auto parent=armToWorld(view)*motion*armModelFrame();
        auto sleeve=sleeveFromLocal(glm::inverse(parent)*target);
        auto angle=glm::radians(sleeve.turn+glm::vec3{95,48,-115});
        auto shift=glm::vec3{5,2,0}+sleeve.shift*glm::vec3{1,-1,1};
        auto result=glm::translate(parent,shift);
        result=glm::rotate(result,angle.z,{0,0,1});
        result=glm::rotate(result,angle.y,{0,1,0});
        result=glm::rotate(result,angle.x,{1,0,0});
        result=glm::scale(result,glm::vec3{sleeve.scale});
        for (int j=0;j<4;++j) assert(glm::length(result[j]-target[j])<1.e-5f);
    }
    std::puts("PASS both map poses, independent locator transforms and paired model sleeve");
}
