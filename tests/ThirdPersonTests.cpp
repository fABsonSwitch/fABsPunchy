#include "ThirdPerson.h"

#include <cassert>
#include <iostream>
#include <limits>
#include <string>
using namespace punchy;
using namespace punchy::third;
int main() {
    for(auto tier:{"wooden","stone","copper","iron","golden","diamond","netherite"})
        for(auto kind:{"sword","axe","pickaxe","shovel","hoe"})
            assert(toolAttachment(std::string("minecraft:")+tier+"_"+kind));
    static_assert(!toolAttachment("other:diamond_sword"));
    static_assert(!toolAttachment("minecraft:iron_spear"));
    static_assert(!toolAttachment("minecraft:diamond_pickaxe_extra"));
    static_assert(holsterRocket("tacz:modern_kinetic_gun","minecraft:firework_rocket"));
    static_assert(holsterRocket("tacz:modern_kinetic_gun","minecraft:fireworks"));
    static_assert(!holsterRocket("minecraft:crossbow","minecraft:fireworks"));
    static_assert(!holsterRocket("other:modern_kinetic_gun","minecraft:fireworks"));
    static_assert(!holsterRocket("tacz:modern_kinetic_gun","minecraft:shield"));
    static_assert(directOffhand(true,false,true,"minecraft:firework_rocket"));
    static_assert(directOffhand(true,false,true,"minecraft:fireworks"));
    static_assert(!directOffhand(true,true,true,"minecraft:firework_rocket"));
    static_assert(!directOffhand(true,false,false,"minecraft:firework_rocket"));
    static_assert(!directOffhand(false,false,true,"minecraft:firework_rocket"));
    static_assert(!directOffhand(true,false,true,"minecraft:arrow"));
    for (bool left : {false,true}) for(int angle=-180;angle<=180;angle+=3) {
        auto root=glm::rotate(glm::mat4{1},.4f,{0,0,1});
        auto socket=glm::scale(glm::rotate(root,glm::radians(float(angle)),{1,0,0}),glm::vec3{1.f/16});
        auto lamp=hangingLantern(socket,root,left,true);
        assert(glm::length(lamp*glm::vec4(lanternLoop(left),1)-socket*glm::vec4(0,-2,2,1))<1.e-5f);
        auto axis=glm::mat3(lamp)*glm::vec3{left?.07854f:-.07854f,-2.00262f,-5.65538f};
        assert(glm::dot(glm::normalize(axis),glm::vec3(root[1]))>.98f);
        assert(std::abs(glm::length(axis)-.375f)<.0001f);
        auto still=hangingLantern(socket,root,left,false);
        auto straight=glm::mat3(still)*glm::vec3{left?.07854f:-.07854f,-2.00262f,-5.65538f};
        assert(glm::dot(glm::normalize(straight),glm::vec3(root[1]))>.99999f);
    }
    {
        for (bool left:{false,true}) for (unsigned count:{17u,22u,26u,75u}) {
            auto root=glm::rotate(glm::mat4{1.f},.6f,{0,1,0});
            glm::mat4 body{1.f};
            float side=left?1.f:-1.f;
            auto rest=count==75 ? glm::vec3{6*side,-1.70317f,-.01514f}:glm::vec3{5*side,-2.f,0.f};
            auto arm=glm::translate(glm::mat4{1.f},{rest.x,-rest.y,0.f});
            auto observed=remoteSocket(root,arm,body,left,rest,count);
            assert(observed);
            auto local=glm::inverse(root) * *observed;
            assert(glm::length(glm::vec3(local[3])*16.f-glm::vec3{6*side,12.f,-2.f})<.0001f);
            assert(!remoteSocket(root,arm,body,left,rest,74u));
            assert(!remoteSocket(root,arm,body,!left,rest,count));
            assert(!remoteSocket(root,glm::mat4{},body,left,rest,count));
            if (count!=75) {
                for (float a:{-.8f,.2f,1.6f}) {
                    auto swing=glm::rotate(arm,a,{1,0,0});
                    auto actual=remoteSocket(root,swing,body,left,rest,count);
                    assert(actual);
                    auto grip=glm::vec3{side,7.f,count==17?1.f:0.f};
                    auto bone=glm::translate(swing,grip);
                    auto scaled=bone;
                    for (int i=0;i<3;++i) scaled[3][i]/=16.f;
                    auto top=glm::translate(root*scaled,(left?glm::vec3{3.5f,2,-4}:glm::vec3{5,3,-3})/16.f);
                    auto stock=socketFrame(root,top,bone,left?Hand::Off:Hand::Main,false,swing,body,rest,count);
                    assert(stock);
                    for (int i=0;i<4;++i) assert(glm::length((*stock)[i]-(*actual)[i])<.0001f);
                }
            }
        }
    }


    {
        auto grip=glm::scale(glm::rotate(glm::mat4{1.f},.7f,{0,1,0}),glm::vec3{1.f/16.f});
        auto base=grip;
        auto query=[](std::uint32_t slot,std::uint64_t actor,int tick,int dimension,int itemToken,
                       std::uint32_t hand,float partial,float* m)->std::uint32_t {
            if (slot!=1 || actor!=42 || tick!=8 || dimension!=3 || itemToken!=82 || hand!=1)return 0;
            m[0]=m[5]=m[10]=m[15]=1.f;
            m[12]=-2.f;
            if (partial==0)m[12]=std::numeric_limits<float>::infinity();
            if (partial==.25f)m[15]=0.f;
            if (partial==.5f)m[5]=-1.f;
            return 1;
        };
        assert(!applyItem(grip,nullptr,1,42,8,3,82,true,1.f));
        assert(!applyItem(grip,query,1,42,8,3,82,false,1.f));
        for (auto alpha:{-1.f,0.f,.25f,.5f,2.f}) assert(!applyItem(grip,query,1,42,8,3,82,true,alpha));
        assert(grip==base && applyItem(grip,query,1,42,8,3,82,true,1.f));
        assert(grip==glm::translate(base,{-2.f,0,0}));
    }
    // The 3D fishing rod has an asymmetric grip in the two exported
    // display variants. Keep the handle in the fist throughout the cast.
    for (bool left:{false,true}) {
        auto side=left?1.f:-1.f;
        auto socket=glm::translate(glm::mat4{1.f},glm::vec3{side,10,-2});
        socket=glm::rotate(socket,glm::radians(-90.f),{1,0,0});
        socket=glm::rotate(socket,glm::radians(180.f),{0,1,0});
        auto query=[](std::uint32_t,std::uint64_t,int,int,int,std::uint32_t hand,
                      float partial,float* values)->std::uint32_t {
            if (partial==0.f) return 0;
            auto pose=glm::translate(glm::mat4{1.f},{hand?2.5f:-2.5f,-2.f,0.f});
            pose=glm::rotate(pose,partial*-.4f,{0,1,0});
            pose=glm::scale(pose,{1,.95f,.95f});
            for (int c=0;c<4;++c) for (int r=0;r<4;++r) values[c*4+r]=pose[c][r];
            return 1;
        };
        auto rod=socket;
        assert(!applyItem(rod,query,1,42,8,3,82,left,0.f,true) && rod==socket);
        auto handle=left ? glm::vec4{1.88013f,-.19220f,1.28986f,1.f}
                         : glm::vec4{-1.92820f,-.19209f,1.28776f,1.f};
        for (float alpha:{.1f,.5f,1.f}) {
            rod=socket;
            auto ordinary=socket;
            assert(applyItem(rod,query,1,42,8,3,82,left,alpha,true));
            assert(applyItem(ordinary,query,1,42,8,3,82,left,alpha));
            assert(glm::mat3(rod)==glm::mat3(ordinary));
            assert(glm::length(rod*handle-glm::vec4{side,8,0,1})<1.e-5f);
        }
    }
    struct Stack {
        int id{},aux{},block{},tag{};
        bool isNull() const {return id==0;}
        int getId() const {return id;}
        int getAuxValue() const {return aux;}
        bool sameItemAndAuxAndBlockData(Stack const& x) const {return block==x.block;}
        bool hasSameUserData(Stack const& x) const {return tag==x.tag;}
    } observedStack{91,1,2,3};
    assert(equipped(observedStack,observedStack));
    for(auto stale:{Stack{},Stack{92,1,2,3},Stack{91,2,2,3},Stack{91,1,9,3},Stack{91,1,2,4}})
        assert(!equipped(observedStack,stale) && !equipped(stale,observedStack));
    for(bool main:{false,true}) for(bool offUse:{false,true}) for(int remaining:{-1,0,40}) {
        auto duration=handUse(main,offUse,remaining);
        assert(duration==(main!=offUse && remaining>0?remaining:0));
        assert(supportsItem("minecraft:iron_spear",duration>0)==!duration);
    }
    struct Screen {
        bool isCapturingPanorama{},isDrawingUI{},isDrawingPersistentUIElement{};
        bool isDrawingFirstPersonObjects{},isDrawingEditorSelectionHighlight{};
    };
    for(unsigned mask=0;mask<32;++mask) {
        Screen s{bool(mask&1),bool(mask&2),bool(mask&4),bool(mask&8),bool(mask&16)};
        assert(worldScreen(s)==(mask==0));
    }
    for (auto id : {"lantern", "soul_lantern", "copper_lantern", "exposed_copper_lantern",
                    "weathered_copper_lantern", "oxidized_copper_lantern", "waxed_copper_lantern",
                    "waxed_exposed_copper_lantern", "waxed_weathered_copper_lantern", "waxed_oxidized_copper_lantern"}) {
        auto key=std::string("minecraft:")+id;
        assert(lantern(key) && supportsItem(key,false));
    }
    for (auto id : {"minecraft:jack_o_lantern","minecraft:sea_lantern","minecraft:waxed_lantern",
                    "example:lantern","minecraft:waxed_soul_lantern","minecraft:lantern_custom"})
        assert(!lantern(id));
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
        if (!block) {
            // Bedrock 26.60.5, F5 lantern and golden dandelion. The item
            // stack still carries a block while the hand uses a sprite.
            glm::mat4 sprite{{.176192f,.305174f,-.128258f,0},
                             {-.0641287f,-.111074f,-.352385f,0},
                             {-.32476f,.1875f,0,0},{0,0,0,1}};
            auto check=[&](glm::mat4 transform) {
                return socketFrame(root,transform,itemBone,h,true,arm,body,rest,n,"minecraft:lantern");
            };
            auto top=glm::translate(root*native,glm::vec3{left ? 3.f : 5.f,3,-3}/16.f)*sprite;
            if (left) {
                auto horn=[&](glm::mat4 const& t) {
                    return socketFrame(root,t,itemBone,Hand::Off,false,arm,body,rest,n,"minecraft:goat_horn");
                };
                auto grip=horn(top);
                assert(grip);
                for(int i=0;i<4;++i) assert(glm::length(java[i]-(*grip)[i])<.00001f);
                assert(!horn(glm::scale(top,{1.f,1.1f,1.f})));
                assert(!horn(glm::translate(top,{0,.05f,0})));
            }
            auto mesh=check(top);
            assert(mesh);
            for(int i=0;i<4;++i) assert(glm::length(java[i]-(*mesh)[i])<.00001f);
            assert(!check(glm::scale(top,{1.f,1.1f,1.f})));
            assert(!check(glm::translate(top,{0,.05f,0})));
            top[0]+=top[1]*.08f;
            assert(!check(top));
        }
        auto tool=glm::translate(root*native,glm::vec3{-1.60001f,4.24f,-.0000038147f}/16.f);
        auto toolPose=socketFrame(root,tool,itemBone,h,block,arm,body,rest,n);
        assert(bool(toolPose)==(!left&&!block));
        if(toolPose) for(int i=0;i<4;++i) assert(glm::length(java[i]-(*toolPose)[i])<.00001f);
        if (!left && !block) for(float d:{0.f,.75f,1.5f}) {
            auto pitched=glm::rotate(glm::translate(itemBone,{0,d,-d}),.92f,{1,0,0});
            auto test=[&](glm::mat4 pose,std::string_view id) {
                auto scaled=pose;
                for(int i=0;i<3;++i) scaled[3][i]/=16;
                auto top=glm::translate(root*scaled,glm::vec3{-1.6f,4.24f,0}/16.f);
                return socketFrame(root,top,pose,h,false,arm,body,rest,n,id);
            };
            auto grip=test(pitched,"minecraft:iron_spear");
            assert(grip);
            for(int i=0;i<4;++i) assert(glm::length(java[i]-(*grip)[i])<.00001f);
            assert(!test(pitched,"custom:iron_spear"));
            assert(!test(glm::rotate(pitched,.2f,{0,1,0}),"minecraft:iron_spear"));
            assert(!test(glm::translate(pitched,{.04f,0,0}),"minecraft:iron_spear"));
        }
        auto shifted=glm::translate(root*native,glm::vec3{-1.62f,4.24f,0}/16.f);
        assert(!socketFrame(root,shifted,itemBone,h,block,arm,body,rest,n));
        auto rod=glm::translate(root*native,glm::vec3{1.6f,-.745743f,1.23509f}/16.f);
        assert(bool(socketFrame(root,rod,itemBone,h,block,arm,body,rest,n,"minecraft:fishing_rod"))==(!left&&!block));
        assert(!socketFrame(root,rod,itemBone,h,block,arm,body,rest,n,"minecraft:diamond"));
        assert(!socketFrame(root,glm::scale(display,glm::vec3{0}),itemBone,h,block,arm,body,rest,n));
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
