#include "ThirdPerson.h"
#include <cassert>
#include <iostream>
#include <limits>
#include <string>
using namespace punchy::third::mob;

// Adult arm and item pivots in the stock geometry, relative to body and arm.
struct Example {
    char const* id;
    unsigned bones;
    glm::vec3 arm{-5,-2,0}, item{-1,-7,1};
    bool skeleton{}, single{};
};
constexpr Example examples[]{
    {"zombie",10}, {"husk",10}, {"drowned",15}, {"zombie_villager",10},
    {"zombie_villager_v2",11}, {"zombie_pigman",9,{-5,-2,0},{-1,-7,1},false,true},
    {"piglin",11}, {"piglin_brute",11}, {"armor_stand",11}, {"pillager",10,{-5,22,0}},
    {"skeleton",10,{-5,-2,0},{-1,-7,1},true}, {"stray",10,{-5,-2,0},{-1,-7,1},true},
    {"bogged",11,{-5,-2,0},{-1,-7,1},true}, {"wither_skeleton",10,{-5,-2,0},{0,-7,1},true},
    {"parched",9,{-5.5f,-2,0},{-1,-7,1},true},
    {"vindicator",10,{-5,-2,0},{-.5f,-6,.5f}},
    {"evocation_illager",9,{-5,-2,0},{-.5f,-6,.5f},false,true},
    {"vex",8,{-1.75f,3.75f,0},{-.25f,-2.75f,0}}
};
int main() {
    int passes=0;
    using glm::vec3;
    using glm::mat4;
    for(auto const& ex:examples) {
        auto rig=layout(std::string("minecraft:")+ex.id);
        assert(rig.matches(ex.bones) && !rig.matches(0) && !rig.matches(27));
        assert(rig.single==ex.single);
        assert(supports(rig.rig,"minecraft:iron_sword"));
        for(bool left:{false,true}) for(float pitch:{0.f,.61f,-1.36f,2.15f})
        for(int mode:{0,1,2}) {
            if (left && (ex.single || mode==2)) continue;
            bool block=mode==1;
            auto side=left?1.f:-1.f;
            auto rest=ex.arm;
            if (left) rest.x=-rest.x;
            auto flip=vec3{1,-1,1};
            auto root=glm::scale(glm::translate(mat4{1},{.47f,2.1f,-2.4f}),{.9f,-.9f,-.9f});
            auto body=glm::rotate(mat4{1},.375f,{0,1,0});
            auto arm=glm::rotate(glm::translate(body,rest*flip),pitch,{1,0,0});
            arm=glm::rotate(arm,pitch*.23f,{0,0,1});
            auto bind=left ? (rig.rig==Rig::Vex?vec3{.25f,-2.75f,0}:vec3{1,-7,1}) : ex.item;
            auto item=glm::translate(arm,bind*flip);
            auto normalized=item;
            for (int i=0;i<3;++i) normalized[3][i]/=16;
            auto native=block?vec3{0,3,-5}:mode==2?vec3{-1.6f,4.24f,0}:
                        left?vec3{3.5f,2,-4}:vec3{5,3,-3};
            auto top=glm::translate(root*normalized,native/16.f);
            auto calculate=[&](mat4 cur,mat4 tool){
                return socket(rig.rig,left,block,root,cur,tool,arm,body,rest);
            };
            auto result=calculate(top,item);
            assert(result && result->left==left);
            // Java translation in the rotated hand axes, before ItemTransform.
            auto ref=arm;
            if (ex.skeleton) ref[3]-=body[0]*side;
            if (std::string_view(ex.id)=="vex") {
                ref=glm::scale(ref,vec3{.55f});
                ref=glm::translate(ref,{-side*.75f,-2.5f,1.25f});
            }
            ref=glm::rotate(ref,glm::radians(-90.f),{1,0,0});
            ref=glm::rotate(ref,glm::radians(180.f),{0,1,0});
            ref=glm::translate(ref,{-side,2,-10});
            ref=glm::scale(root,vec3{1.f/16})*ref;
            for(int i=0;i<4;++i) assert(glm::length(ref[i]-result->pose[i])<.00001f);
            assert(!calculate(glm::translate(top,{.02f,0,0}),item));
            assert(!calculate(top,glm::translate(item,{0,.02f,0})));
            assert(!calculate(top,glm::rotate(item,.02f,{0,1,0})));
            assert(!calculate(glm::scale(top,vec3{0}),item));
            if (mode==0) {
                mat4 display{{.176192f,.305174f,-.128258f,0},
                             {-.0641287f,-.111074f,-.352385f,0},
                             {-.32476f,.1875f,0,0},{left ? .1875f : .3125f,.1875f,-.1875f,1}};
                auto sprite=root*normalized*display;
                auto lantern=socket(rig.rig,left,true,root,sprite,item,arm,body,rest);
                assert(lantern && lantern->left==left);
                for(int i=0;i<4;++i) assert(glm::length(ref[i]-lantern->pose[i])<.00001f);
                assert(!socket(rig.rig,left,true,root,glm::scale(sprite,vec3{2}),item,arm,body,rest));
                if (left) {
                    auto horn=socket(rig.rig,true,false,root,sprite,item,arm,body,rest);
                    assert(horn && horn->left && horn->pose==lantern->pose);
                    assert(!socket(rig.rig,true,false,root,glm::scale(sprite,vec3{2}),item,arm,body,rest));
                    assert(!socket(rig.rig,true,false,root,glm::translate(sprite,vec3{.05f,0,0}),item,arm,body,rest));
                    assert(!socket(rig.rig,false,false,root,sprite,item,arm,body,rest));
                }
            }
            assert(!socket(rig.rig,!left,block,root,top,item,arm,body,rest));
            assert(!socket(rig.rig,left,!block,root,top,item,arm,body,rest));
            assert(!socket(rig.rig,left,block,root,top,item,arm,body,rest+vec3{2,0,0}));
            top[3].x=std::numeric_limits<float>::quiet_NaN();
            assert(!calculate(top,item));
            ++passes;
        }
    }
    for (auto ground:{"witch","fox","dolphin","villager","villager_v2","wandering_trader","panda"}) {
        auto rig=layout(std::string("minecraft:")+ground);
        assert(rig.rig==Rig::Ground && !supports(rig.rig,"minecraft:apple"));
    }
    for (auto id:{"minecraft:player","minecraft:enderman","minecraft:item","minecraft:allay",
                  "minecraft:copper_golem","minecraft:creeper","other:zombie"})
        assert(layout(id).rig==Rig::Native);
    for (auto id:{"minecraft:bow","minecraft:crossbow","minecraft:shield","minecraft:air",
                  "minecraft:compass","minecraft:recovery_compass","minecraft:lodestone_compass",
                  "minecraft:fishing_rod","minecraft:trident","minecraft:iron_spear","epicfight:bokken"})
        assert(!supports(Rig::Humanoid,id));
    std::cout<<"PASS "<<passes<<" mob socket poses on "<<std::size(examples)<<" stock adult types\n";
}
