#include "OffhandSprite.h"
#include "AttachableMesh.h"
#include "HandAdjustment.h"
#include "Transform.h"
#include <cassert>
#include <iostream>
using namespace punchy;
using namespace punchy::attachable;
int main(int argc,char**argv){
    assert(argc==2);
    for(auto owner:{Owner::Standalone,Owner::Build,Owner::Idle,Owner::Combat,Owner::Legacy,Owner::Moves}){
        auto ok=owner==Owner::Standalone || owner==Owner::Build || owner==Owner::Idle;
        for(bool provider:{false,true})for(bool equipped:{false,true})
            assert(flatOwner(owner,provider,equipped)==(ok&&!provider&&equipped));
    }
    assert(flatLeft("minecraft:goat_horn",7) && flatLeft("minecraft:arrow",0));
    assert(!flatLeft("minecraft:arrow",2));
    for(auto id:{"other:goat_horn","minecraft:shield","minecraft:map","minecraft:spyglass","minecraft:filled_map","minecraft:compass","minecraft:iron_spear","minecraft:trident","minecraft:tipped_arrow","minecraft:potion","minecraft:../stone","epicfight:iron_dagger","minecraft:bow","minecraft:crossbow","minecraft:torch","minecraft:suspicious_stew","minecraft:lantern","minecraft:firework_star"})
        assert(!flatLeft(id,0)&&leftTexture(id).empty());
    for(bool before:{false,true})for(bool available:{false,true})for(bool earlyGlint:{false,true}){
        bool drawn{},native{};
        int attempts=0;
        auto submit=[&](){++attempts;return drawn=available;};
        if(before) assert(rangedItem(drawn,native,!earlyGlint,submit)==(!earlyGlint&&available));
        if(!drawn&&!native&&!submit())native=true;
        bool sent=available&&!(before&&earlyGlint);
        assert(rangedItem(drawn,native,false,submit)==sent);
        assert(rangedItem(drawn,native,true,submit)==sent);
        assert(attempts==(before&&earlyGlint?0:1) && native!=drawn);
    }
    assert(leftTexture("minecraft:wooden_hoe")=="textures/items/wood_hoe");
    assert(leftTexture("minecraft:golden_pickaxe")=="textures/items/gold_pickaxe");
    assert(leftTexture("minecraft:firework_rocket")=="textures/items/fireworks");
    assert(leftTexture("minecraft:goat_horn")=="textures/items/goat_horn");
    assert(leftTexture("minecraft:totem_of_undying")=="textures/items/totem");
    auto bank=clips::Bank::read(argv[1]);
    int frames=0;
    for(auto style:{InspectStyle::Horn,InspectStyle::Pickaxe,InspectStyle::General,InspectStyle::Rework}){
        auto id=style==InspectStyle::Horn?"minecraft:goat_horn":style==InspectStyle::Pickaxe?"minecraft:iron_pickaxe":"minecraft:iron_sword";
        Inspection inspect{1,0,style,true};
        auto clip=inspection::findClip(&bank,inspect.clipName(),true);
        assert(clip);
        auto local=inspection::socket(true)*leftDisplay(id);
        auto rest=glm::vec4(local[3]);
        float largest=0;
        for(int i=0;i<240;++i){
            auto pose=inspection::offhand(*clip,inspect,i/240.f,true);
            auto wrist=wristMatrix({.02f,-.01f,.01f,24,7,3},true);
            auto edit=profiles::identity;
            edit[0]=-.07f;
            edit[4]=13.f;
            edit[6]=.9f;
            auto motion=wrist*pose.held.item*editor::itemDelta(edit,true);
            auto end=motion*inspection::socket(true)*leftDisplay(id);
            assert(glm::distance(glm::vec4(end[3]),motion*rest)<1e-5f);
            largest=std::max(largest,glm::length(glm::vec3((pose.held.item*rest)-rest)));
            ++frames;
        }
        assert(largest>.05f);
        std::cerr<<id<<" max animation travel "<<largest<<" blocks\n";
    }
    std::cerr<<"PASS 24 owner/equipment cases, native vetoes, eight callback orders and "<<frames<<" animated wrist frames\n";
}
