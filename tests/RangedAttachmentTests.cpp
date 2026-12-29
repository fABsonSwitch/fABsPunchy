#include "AttachableMesh.h"
#include "NativeToolPose.h"
#include "SpecialRoute.h"
#include "SwitchDisplay.h"
#include <cassert>
#include <iostream>

using namespace punchy;
using namespace punchy::attachable;

static void pairedTools() {
    using nlohmann::json;
    for (std::string material:{"wooden","stone","copper","iron","golden","diamond","netherite"})
        for (std::string type:{"sword","shovel","pickaxe","hoe","axe"}) {
            auto id="minecraft:"+material+"_"+type;
            auto name=material=="wooden"?"wood":material=="golden"?"gold":material;
            auto tex="textures/items/"+name+"_"+type;
            json doc;
            auto& info=doc["minecraft:attachable"]["description"];
            info["identifier"]=id;
            info["geometry"]["default"]="geometry.epicfight.sword";
            info["animations"]["build_view"]="animation.epicfight.held.sword.build_view";
            info["textures"]["default"]=tex;
            info["render_controllers"][0]["controller.render.item_default"]="!c.owning_entity->v.ef_shield_wrist";
            assert(epicToolTexture(id,doc.dump())==tex);
            assert(epicToolTexture("minecraft:other",doc.dump()).empty());
            auto frame=handheldDisplay(id);
            assert(std::abs(glm::determinant(glm::mat3(frame))-.85f*.85f*.85f)<.00001f);
            assert(glm::length(glm::vec3(frame[3]))<8);
            info["textures"]["default"]="../custom";
            assert(epicToolTexture(id,doc.dump()).empty());
            info["textures"]["default"]=tex;
            info["geometry"]["default"]="geometry.foreign";
            assert(epicToolTexture(id,doc.dump()).empty());
        }
    assert(!handheld("mod:iron_sword") && !handheld("minecraft:iron_spear") &&
           !handheld("minecraft:heavy_iron_sword") && !handheld("minecraft:iron_sword_extra"));
    assert(epicToolTexture("minecraft:iron_axe","{").empty());
    std::cout<<"Passed 35 paired tool attachments and custom model fallback checks\n";
}

static void pairedShields() {
    using nlohmann::json;
    json doc;
    auto& info=doc["minecraft:attachable"]["description"];
    info["identifier"]="minecraft:shield";
    info["geometry"]["default"]="geometry.shield";
    info["textures"]["default"]="textures/entity/shield";
    info["materials"]["default"]="entity_alphatest";
    auto& controllers=info["render_controllers"];
    controllers=json::array({"controller.render.shield"});
    assert(stockShield(doc.dump()));
    controllers[0]=json{{"controller.render.item_default",
        "!(c.owning_entity->v.ef_shield_wrist) && (!c.is_first_person || !(c.owning_entity->v.epicfight_rig))"}};
    assert(!stockShield(doc.dump()));
    info["item"]["minecraft:shield"]="q.is_owner_identifier_any('minecraft:player')";
    assert(stockShield(doc.dump()));
    for (auto field : {"geometry","textures","materials"}) {
        auto custom=doc;
        custom["minecraft:attachable"]["description"][field]["default"]="custom";
        assert(!stockShield(custom.dump()));
    }
    controllers.push_back("controller.render.custom");
    assert(!stockShield(doc.dump()));
    controllers.erase(1);
    controllers[0]["controller.render.item_default"]="!c.owning_entity->v.ef_shield_wrist";
    assert(!stockShield(doc.dump()));
    assert(!stockShield("{") && !stockShield("{}"));
    std::cout<<"Passed native and Epic Fight shield selection and custom fallbacks\n";
}

static void nativeTools() {
    auto rod = rodDisplay();
    auto tip = glm::vec3(rod*glm::vec4{7,7,0,1});
    assert(glm::length(tip-glm::vec3{-.48f,10.04186f,-9.11233f})<.0001f);
    std::array<unsigned char,256> alpha{};
    alpha[1*16+14]=255;
    auto point=rodSpriteTip(spriteMesh("rod",rod,16,alpha));
    assert(point && glm::length(*point-tip)<.0001f && !rodSpriteTip({}));
    assert(!stockSpyglass("{}", "{}") && !stockSpyglass("", "null"));
    auto spyglass=spyglassMesh();
    assert(spyglass.size()==1 && spyglass[0].texture=="textures/entity/spyglass");
    assert(spyglass[0].quads.size()==11);
    for (auto const& quad:spyglass[0].quads) {
        for (auto const& v:quad) {
            assert(v.u>=0 && v.u<=1 && v.v>=0 && v.v<=1);
            assert(std::abs(v.x)<2 && std::abs(v.y)<9 && std::abs(v.z)<2);
        }
    }
    std::cout<<"Passed native fishing rod and spyglass placement\n";
}

int main(int argc,char** argv) {
    nativeTools();
    if (argc<2 || argc>3) return 2;
    pairedTools();
    pairedShields();
    auto bank=clips::Bank::read(argv[1]);
    int frames=0;
    for (bool cross:{false,true}) for (int quick=0;quick<=3;++quick) {
        SpecialRoute route;
        SpecialRoute::Input q;
        q.id=cross?"minecraft:crossbow":"minecraft:bow";
        q.key={1,0,0,10};
        q.usingItem=true;
        q.quickCharge=quick;
        int charge=25-5*quick;
        for (int t=0;t<35;++t) {
            q.elapsed=t;
            if (cross && t>=charge) {
                q.charged=true;
                q.usingItem=false;
            }
            for (int frame=0;frame<8;++frame) {
                float partial=frame/8.f;
                auto action=route.update(&bank,q,t,partial,1.f);
                auto actual=rangedFrame(cross,t,quick,q.charged?"minecraft:arrow":"",action.meshStarted);
                int expected;
                if (!cross) expected=t<10?0:t<23?1:t<28?2:3;
                else if(q.charged)expected=8;
                else if((t+partial)*1.25f/charge<.7917f)expected=4;
                else expected=t*100<58*charge?5:6;
                assert(actual==expected);
                ++frames;
            }
        }
    }
    assert(rangedFrame(false,-1,0,"",true)==0);
    assert(rangedFrame(true,-1,0,"",false)==4);
    assert(rangedFrame(true,25,0,"",true)==7);
    assert(rangedFrame(true,1,0,"minecraft:fireworks",false)==9);
    assert(rangedFrame(true,-1,0,"minecraft:firework_rocket",false)==9);
    assert(rangedFrame(true,1,0,"minecraft:arrow",false)==8);
    assert(rangedFrame(true,24,0,"minecraft:tipped_arrow",true)==8);
    assert(rangedFrame(true,-1,0,"minecraft:air",true)==4);
    assert(SpecialRoute::sameRangedUse(1,1,73,73,true));
    assert(SpecialRoute::sameRangedUse(1,1,0,73,true));
    assert(!SpecialRoute::sameRangedUse(1,1,0,0,false));
    assert(!SpecialRoute::sameRangedUse(1,0,0,0,true));
    assert(!SpecialRoute::sameRangedUse(1,1,73,74,true));
    SwitchDisplay visual;
    assert(!visual.select({1,0,0,7},7,7,1,&bank,Owner::Standalone,false,true));
    assert(visual.select({1,0,1,8},8,7,2,&bank,Owner::Standalone,true,true) && visual.forced);
    assert(!visual.select({1,0,1,8},8,8,3,&bank,Owner::Standalone,true,true));
    int submissions{};
    for(int stage=0;stage<10;++stage) for(bool early:{false,true}) for(bool available:{false,true}) {
        bool native=false,drawn=false;
        int attempts{},rendered{};
        auto draw=[&] {
            ++attempts;
            if(!available) return false;
            ++rendered;
            return drawn=true;
        };
        if(early) assert(rangedItem(drawn,native,true,draw)==available);
        if(!drawn && !native) draw(); // Batched player pass
        assert(rangedItem(drawn,native,false,draw)==available); // Glint
        assert(rangedItem(drawn,native,true,draw)==available);  // Late base
        assert(rendered==int(available) && attempts==1 && native!=available);
        assert(rangedFrames[stage].key.starts_with(stage<4?"minecraft:bow":"minecraft:crossbow"));
        ++submissions;
    }
    std::cout<<"Passed "<<submissions<<" attachment orders, glint, native fallback and active slot guards\n";
    int vertices=0;
    for (auto const& frame:rangedFrames) {
        auto display=rangedDisplay(frame.key.starts_with("minecraft:crossbow"));
        std::array<unsigned char,256> alpha{};
        if (argc==3) {
            auto file=std::filesystem::path(frame.texture).filename().string()+".alpha";
            std::ifstream input(std::filesystem::path(argv[2])/file,std::ios::binary);
            if (!input.read(reinterpret_cast<char*>(alpha.data()),alpha.size()) || input.peek()!=EOF) return 2;
        } else {
            for (int i=0;i<16;++i)alpha[i*17]=255;
            for(int i=3;i<14;++i)alpha[16*5+i]=255;
        }
        auto model=spriteMesh(frame.texture,display,16,alpha);
        assert(model.size()==1 && model.front().texture==frame.texture);
        auto inv=glm::inverse(display);
        int faces[16][16]{};
        for (auto const& quad:model.front().quads) {
            glm::vec3 p[4]{};
            for(int i=0;i<4;++i) {
                auto const& v=quad[i];
                assert(v.u>=0 && v.u<=1 && v.v>=0 && v.v<=1);
                p[i]=glm::vec3(inv*glm::vec4(v.x,v.y,v.z,1));
                ++vertices;
            }
            if (std::abs(p[0].z-p[2].z)>.9f) continue;
            assert(std::abs(std::abs(p[0].z)-.49f)<1.e-5f);
            float lo=16,hi=0,y=16;
            for(int j=0;j<4;++j) {
                assert(std::abs(p[j].x+8-quad[j].u*16)<.00001f);
                assert(std::abs(8-p[j].y-quad[j].v*16)<.00001f);
                lo=std::min(lo,quad[j].u*16);
                hi=std::max(hi,quad[j].u*16);
                y=std::min(y,quad[j].v*16);
            }
            for(int x=int(lo);x<int(hi);++x) ++faces[int(y)][x];
        }
        for(int y=0;y<16;++y)for(int x=0;x<16;++x) assert(faces[y][x]==2*(alpha[y*16+x]>=128));
    }
    std::cout<<"Passed "<<frames<<" bow and crossbow subframes, ten texture states, "<<vertices<<" vertices\n";
}
