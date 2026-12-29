#include "AttachableMesh.h"
#include "HandAdjustment.h"
#include "Transform.h"
#include <cassert>
#include <iostream>
using namespace punchy;
using namespace punchy::attachable;

static void testAnchor(std::string const& id,Weapon const& w,bool left) {
    assert(editor::nativeWeapon(id,left));
    auto grip=w.grip*16.f/w.pixels-8.f;
    glm::vec4 point{grip,grip,0,1};
    auto held=inspection::socket(left)*epicDisplay(w);
    auto palm=glm::vec4(Change::palm(left),1);
    assert(glm::distance(palm,held*point)<1e-6f);
    for (int i=-8;i<=8;++i) {
        float k=i/8.f;
        auto wrist=wristMatrix({.13f*k,-.14f*k,.07f*k,-70*k,27*k,35*k},left);
        auto edit=profiles::identity;
        edit[3]=k*23;
        edit[4]=-41*k;
        edit[5]=13*k;
        edit[6]=1+k*.44f;
        auto arm=editor::delta(edit,glm::vec3(armFrame(left)[3]));
        auto wave=wrist*arm;
        auto adjusted=wave*editor::itemDelta(edit,left)*held;
        assert(glm::distance(adjusted*point,wave*palm)<2e-6f);
        edit[0]=-.260f;
        edit[1]=-.1f;
        edit[2]=.02f;
        auto offset=wave*editor::itemDelta(edit,left)*held;
        auto target=wave*(palm+glm::vec4(.260f,-.1f,-.02f,0));
        assert(glm::distance(offset*point,target)<2e-6f);
    }
}
int main() {
    unsigned hands=0;
    for(auto name:{"glove","mob_trident","iron_axe","copper_spear","diamond_dagger_extra","dagger","golden_sword","greatsword","wooden_katana",""})
        assert(!epicWeapon("epicfight:"+std::string{name}));
    for(auto prefix:{"minecraft:","other:","fake:","epicfight::"})
        assert(!epicWeapon(std::string{prefix}+"iron_greatsword"));
    for(auto name:{"dagger","greatsword","longsword","tachi","spear","bokken","uchigatana"})
        for(auto tier:{"wooden","stone","iron","golden","diamond","netherite"}) {
            bool plain=std::string_view{name}=="bokken"||std::string_view{name}=="uchigatana";
            if (plain && std::string_view{tier}!="wooden")continue;
            auto key=(plain ? std::string{} : std::string{tier}+"_")+name;
            std::string id="epicfight:"+key;
            auto w=epicWeapon(id);
            assert(w && w->family==name);
            std::string path="textures/items/epicfight/"+key;
            auto src=std::string{R"({"minecraft:attachable":{"description":{)"}+
                R"("identifier":")"+id+R"(","geometry":{"default":"geometry.epicfight.)"+name+
                R"("},"animations":{"build_view":"animation.epicfight.held.)"+name+
                R"(.build_view"},"textures":{"default":")"+path+
                R"("},"render_controllers":[{"controller.render.item_default":"v.ef_shield_wrist v.epicfight_rig v.ef_back"}]}}})";
            assert(epicToolTexture(id,src)==path);
            for (auto atom:{"geometry.epicfight.","animation.epicfight.","textures/items/","v.ef_shield_wrist","v.ef_back","v.epicfight_rig"}) {
                auto copy=src;
                copy.replace(copy.find(atom),1,"_");
                assert(epicToolTexture(id,copy).empty());
            }
            std::vector<unsigned char> alpha(w->pixels*w->pixels,0);
            alpha[alpha.size()/2]=255;
            auto probe=spriteMesh(path,epicDisplay(*w),w->pixels,alpha);
            assert(probe.size()==1 && probe[0].quads.size()==6);
            for(bool left:{false,true}) {
                if(left && w->family!="dagger"){assert(!editor::nativeWeapon(id,true));continue;}
                ++hands;
                testAnchor(id,*w,left);
            }
        }
    assert(hands==38);
    for (bool early:{false,true}) for (bool ok:{false,true}) for(bool earlyGlint:{false,true}) {
        bool native{},drawn{};
        int attempts=0;
        auto submit=[&]{ ++attempts; return drawn=ok; };
        if(early)assert(rangedItem(drawn,native,!earlyGlint,submit)==(!earlyGlint && ok));
        if(!drawn&&!native&&!submit())native=true;
        bool replacement=ok && !(early&&earlyGlint);
        assert(rangedItem(drawn,native,true,submit)==replacement);
        assert(rangedItem(drawn,native,false,submit)==replacement);
        assert(attempts==(early&&earlyGlint?0:1) && native!=drawn);
    }
    std::cerr<<"PASS 32 main weapons, six left daggers, "<<hands*17<<" movement/editor poses with and without manual offsets, eight callback order and fallback cases\n";
}
