#include "HandAdjustment.h"
#include "Transform.h"
#include <cassert>
#include <cmath>
#include <iostream>

using namespace punchy;

namespace {
bool near(float a,float b) {return std::abs(a-b)<1e-5f+1e-6f*std::abs(b);}
bool close(glm::vec3 a,glm::vec3 b) {return glm::length(a-b)<1e-5f;}
float hermite(float t) {
    t=std::clamp(t,0.f,1.f);
    return t*t*(3-2*t);
}
void mirrored() {
    assert(close(Change::palm(false),palmPosition(armModelFrame())));
    auto mirror=glm::scale(glm::mat4(1),{-1,1,1});
    for(float roll:{-150.f,0.f,72.f})for(float scale:{.1f,1.f,2.75f}) {
        profiles::Values right{0,0,0,35,-20,roll,scale,0,0,0};
        auto left=right;left[4]*=-1;left[5]*=-1;
        auto r=editor::itemDelta(right,false),l=editor::itemDelta(left,true);
        auto reflected=mirror*r*mirror;
        for(int i=0;i<4;++i)assert(close(l[i],reflected[i]));
        for(bool off:{false,true}) {
            auto p=Change::palm(off);
            assert(close((off?l:r)*glm::vec4{p,1},p));
        }
    }
    std::cout<<"PASS mirrored camera-space adjustments rotate and scale about each palm\n";
}
void nativeWeapons() {
    assert(editor::nativeWeapon("epicfight:uchigatana",false));
    assert(editor::nativeWeapon("epicfight:bokken",false));
    for (auto id:{"epicfight:glove","epicfight:invalid_spear","minecraft:iron_sword","other:iron_dagger"})
        assert(!editor::nativeWeapon(id,false) && !editor::nativeWeapon(id,true));
    for(auto tier:{"wooden","stone","iron","golden","diamond","netherite"})
        for(auto kind:{"dagger","spear","longsword","greatsword","tachi"}) {
            auto id=std::string("epicfight:")+tier+"_"+kind;
            assert(editor::nativeWeapon(id,false));
            assert(editor::nativeWeapon(id,true)==id.ends_with("_dagger"));
        }
    // Evaluate the player hierarchy in model pixels with animation Y up.
    glm::vec3 flip{1,-1,1};
    for(bool left:{false,true}) for(float roll:{-155.f,0.f,61.f,180.f})
        for(float size:{.1f,1.f,2.75f}) for(float armScale:{.25f,1.f,2.f}) {
            profiles::Values edit{.065f,-.11f,.025f,37,-25,roll,size,.015f,.12f,-.08f};
            auto arm=editor::delta({-.3f,0,0,17,-8,-44,armScale,0,0,0},Change::palm(left));
            auto held=arm*editor::itemDelta(edit,left);
            auto p=editor::nativeGrip(arm,held,left);
            auto bind=armFrame(left);
            auto pivot=left?glm::vec3{1,-7,1}:glm::vec3{-1,-7,1}+glm::vec3{.35f,.75f,-2.45f};
            assert(near(p.scale,size));
            for(glm::vec3 local:std::array<glm::vec3,4>{{{},{4,0,0},{0,12,0},{0,0,-7}}}) {
                auto bone=pivot+p.shift+clips::boneBasis(p.turn)*local*p.scale;
                auto actual=arm*bind*glm::vec4{flip*bone,1};
                auto expected=held*bind*glm::vec4{flip*(pivot+local),1};
                assert(close(actual,expected));
            }
            auto rest=editor::nativeGrip(arm,arm,left);
            assert(rest.turn==glm::vec3{} && rest.shift==glm::vec3{} && rest.scale==1.f);
        }
    auto invalid=editor::nativeGrip(glm::mat4{},glm::mat4{1},false);
    assert(invalid.scale==1.f && invalid.shift==glm::vec3{});
    std::cout<<"PASS native weapon grips, dagger support, local editor pivots and scaled arms\n";
}
void transfer(clips::Bank const& bank,bool toLeft,bool early) {
    profiles::Snapshot data;
    using S=profiles::Scope;
    for(bool left:{false,true}) {
        data.scopes[size_t(S::All)][""][left].arm[0]=.05f;
        auto& tool=data.scopes[size_t(S::Item)]["minecraft:torch"][left];
        tool.arm[0]=.25f; tool.arm[3]=60; tool.arm[4]=-20; tool.arm[6]=1.6f;
        tool.item[1]=left?.18f:-.21f;
        data.scopes[size_t(S::Item)]["minecraft:air"][left].arm[0]=-.1f;
    }
    using Hands=Change::Hands;
    Change c;
    auto make=[](bool left){return left?Hands{-1,12}:Hands{12,-1};};
    auto sample=[&](int tick,float partial,bool goal,bool sync) {
        Hands held=make(goal),shown=make(sync?goal:!goal);
        return c.update(&bank,{4,0,2,int(held.main)},&bank,Owner::Standalone,tick,partial,1,held,shown,true,c.wantsPass(held));
    };
    sample(0,0,!toLeft,true);
    for(int n=0;n<140;++n) {
        auto t=n*.005f;
        auto p=sample(1+n/10,(n%10)*.1f,toLeft,early||n>=70);
        assert(p.transfer && p.left==(n>=44?toLeft:!toLeft));
        auto meet=.85f*(1-hermite(t<.22f?(.22f-t)/.22f:(t-.22f)/.25f));
        assert(near(p.profile.meeting,meet));
        for(bool left:{false,true}) {
            auto share=left==toLeft?hermite(t/.22f):1-hermite((t-.22f)/.288f);
            assert(near(p.profile.share[left],share));
            auto pose=editor::duringPass(data,data.resolve("minecraft:torch",left),left,p.profile);
            float x=-.05f+.35f*share;
            assert(near(pose.arm[0],x+meet*(.05f-x)));
            assert(near(pose.arm[3],60*share*(1-meet)));
            assert(near(pose.arm[4],-20*share));
            assert(near(pose.arm[6],1+.6f*share));
            assert(near(pose.item[1],left?.18f:-.21f));
        }
    }
    c={};sample(0,0,!toLeft,true);
    auto prev=sample(1,0,toLeft,true);
    prev=sample(2,0,toLeft,true);
    auto start=sample(3,0,!toLeft,true);
    assert(start.name=="swap_item_toss_right");
    for(bool left:{false,true})assert(near(prev.profile.share[left],start.profile.share[left]));
    assert(near(prev.profile.meeting,start.profile.meeting));
    auto toss=sample(6,0,!toLeft,true);
    assert(near(toss.profile.share[0],1)&&near(toss.profile.share[1],1)&&near(toss.profile.meeting,0));
    auto end=sample(7,0,!toLeft,true);
    for(int t=8;t<70;++t)end=sample(t,0,!toLeft,true);
    assert(!end.transfer&&!end.offActive&&!end.mainActive);
}
}

int main(int argc,char**argv) {
    if(argc!=2)return 2;
    auto bank=clips::Bank::read(argv[1]);
    mirrored();
    nativeWeapons();
    for(bool target:{false,true})for(bool early:{false,true})transfer(bank,target,early);
    std::cout<<"PASS 560 transfer samples, both directions, early and late model changes, toss and recovery\n";
}
