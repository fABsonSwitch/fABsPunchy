#include "ThirdPerson.h"

#include <cassert>
#include <iostream>
#include <limits>
using namespace punchy;
using namespace punchy::third;
int main() {
    unsigned passes=0;
    for (unsigned flags=0;flags<256;++flags) {
        auto ok=worldPass(flags,false,false,false);
        if (flags & (1|4|64)) assert(!ok);
        else if (flags & (2|32)) assert(ok);
        else assert(!ok);
        assert(!worldPass(flags,true,false,false));
        assert(!worldPass(flags,false,true,false));
        assert(!worldPass(flags,false,false,true));
        passes+=ok;
    }
    assert(passes==24);
    assert(select(true,true,true)==Hand::Main);
    assert(select(false,true,true)==Hand::Off);
    assert(select(true,false,true)==Hand::None);
    assert(select(false,true,false)==Hand::None);
    { Scope outer(item);
      { Scope inner(item); assert(outer.outer && !inner.outer && item==2); }
      assert(item==1); }
    assert(item==0);
    auto id="minecraft:diamond";
    for (auto o:{Owner::Standalone,Owner::Build,Owner::Idle,Owner::Moves,Owner::Combat,Owner::Legacy}) {
        auto ok=o==Owner::Standalone||o==Owner::Build||o==Owner::Idle;
        assert(allowed(true,true,o,false,false,id)==ok);
        assert(!allowed(true,false,o,false,false,id));
        assert(!allowed(false,true,o,false,false,id));
        assert(!allowed(true,true,o,false,true,id));
        assert(!allowed(true,true,o,true,false,id));
        for (auto bad:{"minecraft:shield","minecraft:bow","minecraft:trident","minecraft:filled_map",
                       "minecraft:air","epicfight:bokken","othermod:diamond"})
            assert(!allowed(true,true,o,false,false,bad));
    }
    glm::mat4 captured{{.9982865,.05851568,0,0},{-.05565172,.9494269,-.309017,0},
                       {-.01808234,.3084875,.95105654,0},{-5,2,0,1}};
    auto measured=glm::vec4{-6.4059305f,8.895961f,-1.2120626f,1.f};
    auto error=glm::length(captured*glm::vec4{-1,7,1,1}-measured);
    assert(error<.00001f);
    int count=0;
    for(bool left:{false,true}) for(bool slim:{false,true}) for(int n:{17,22,26}) for(bool block:{false,true}) {
        auto h=left?Hand::Off:Hand::Main;
        float side=left?1.f:-1.f;
        glm::vec3 rest{5.f*side,slim?-2.5f:-2.f,0};
        auto body=glm::rotate(glm::mat4{1},.49f,{0,1,0});
        auto root=glm::scale(glm::translate(glm::mat4(1),{.7f,-1.1f,3.7f}),{.9375f,-.9375f,-.9375f});
        auto arm=body*captured;
        arm[3]=body*glm::vec4{rest.x,-rest.y,0,1};
        if (left) arm=glm::rotate(arm,.12f,{0,0,1});
        auto itemBone=glm::translate(arm,{side,7,n==17?1.f:0.f});
        if (!left && !slim && n==17) itemBone[3]=body*measured;
        auto native=itemBone;
        for(int i=0;i<3;++i) native[3][i]/=16;
        auto display=glm::translate(root*native,(block?glm::vec3{0,3,-5}:left?glm::vec3{3.5f,2,-4}:glm::vec3{5,3,-3})/16.f);
        auto actual=socketFrame(root,display,itemBone,h,block,arm,body,rest,n);
        assert(actual);
        // Independent Java ItemInHandLayer order, from the arm instead of the locator.
        auto shoulder=arm;
        if(slim) shoulder[3]+=body[0]*(-side*.5f);
        auto java=glm::rotate(shoulder,glm::radians(-90.f),{1,0,0});
        java=glm::rotate(java,glm::radians(180.f),{0,1,0});
        java=glm::translate(java,{-side,2,-10});
        java=root*glm::scale(glm::mat4{1},glm::vec3{1.f/16})*java;
        for(int i=0;i<4;++i) assert(glm::length(java[i]-(*actual)[i])<.00001f);
        auto tool=glm::translate(root*native,glm::vec3{-1.60001f,4.24f,-.0000038147f}/16.f);
        auto toolPose=socketFrame(root,tool,itemBone,h,block,arm,body,rest,n);
        assert(bool(toolPose)==(!left&&!block));
        if(toolPose) for(int i=0;i<4;++i) assert(glm::length(java[i]-(*toolPose)[i])<.00001f);
        auto shifted=glm::translate(root*native,glm::vec3{-1.62f,4.24f,0}/16.f);
        assert(!socketFrame(root,shifted,itemBone,h,block,arm,body,rest,n));
        auto rod=glm::translate(root*native,glm::vec3{1.6f,-.745743f,1.23509f}/16.f);
        assert(bool(socketFrame(root,rod,itemBone,h,block,arm,body,rest,n,"minecraft:fishing_rod"))==(!left&&!block));
        assert(!socketFrame(root,rod,itemBone,h,block,arm,body,rest,n,"minecraft:diamond"));
        auto bad=itemBone; bad[3].y+=.02f;
        assert(!socketFrame(root,display,bad,h,block,arm,body,rest,n));
        assert(!socketFrame(root,display,itemBone,h,block,arm,body,rest,107));
        assert(!socketFrame(root,display,itemBone,h,block,arm,body,{6,-1.70317f,0},n));
        assert(!socketFrame(root,display,itemBone,h,!block,arm,body,rest,n));
        ++count;
    }
    assert(count==24);
    assert(supportsItem("minecraft:wooden_spear",false));
    assert(!supportsItem("minecraft:wooden_spear",true));
    std::cout << "PASS third-person routing, ownership and sockets\n";
}
