#pragma once
#include "AttachablePose.h"
#include "HeldModels.h"
#include <nlohmann/json.hpp>
#include <algorithm>
#include <span>

namespace punchy::attachable {
// Resolve only the known first-person attachment contract. An unrelated
// resource pack can replace the file or own a completely different rig.
inline std::string epicToolTexture(std::string_view id,std::string const& text) {
    auto weapon=epicWeapon(id);
    if ((!handheld(id) && !weapon) || text.empty() || text.size()>65536) return {};
    auto doc=nlohmann::json::parse(text,nullptr,false,true);
    if (doc.is_discarded()) return {};
    try {
        auto const& info=doc.at("minecraft:attachable").at("description");
        std::string family{weapon ? weapon->family : "sword"};
        if (info.at("identifier").get_ref<std::string const&>()!=id ||
            info.at("geometry").at("default")!="geometry.epicfight."+family ||
            info.at("animations").at("build_view")!="animation.epicfight.held."+family+".build_view") return {};
        auto const& condition=info.at("render_controllers").at(0).at("controller.render.item_default");
        if (!condition.is_string() || condition.get_ref<std::string const&>().find("v.ef_shield_wrist")==std::string::npos)
            return {};
        auto name=std::string{id.substr(10)};
        if (weapon) {
            auto path="textures/items/epicfight/"+name;
            auto const& rule=condition.get_ref<std::string const&>();
            if (rule.find("v.epicfight_rig")==std::string::npos || rule.find("v.ef_back")==std::string::npos ||
                info.at("textures").at("default")!=path) return {};
            return path;
        }
        if (name.starts_with("wooden_") || name.starts_with("golden_")) name.erase(4,2);
        auto path="textures/items/"+name;
        if (info.at("textures").at("default")==path) return path;
    } catch (nlohmann::json::exception const&) {}
    return {};
}

// Only the stock, one-bone, box-UV layout has a defined native-to-hand
// conversion. Let the game's attachable renderer keep all other layouts.
inline models::Model readNative(Kind k,std::string const& source) {
    using Json = nlohmann::json;
    auto require=[](bool ok) { if (!ok) throw std::runtime_error("Unsupported native attachable"); };
    auto vector=[&](Json const& data) {
        require(data.is_array() && data.size()==3);
        glm::vec3 v{data[0].get<float>(),data[1].get<float>(),data[2].get<float>()};
        require(glm::all(glm::lessThanEqual(glm::abs(v),glm::vec3{1024})));
        return v;
    };
    require(!source.empty() && source.size()<65536);
    auto document=Json::parse(source,nullptr,true,true);
    auto const& all=document.at("minecraft:geometry");
    require(all.is_array() && all.size()==1);
    auto const& definition=all[0];
    auto const& desc=definition.at("description");
    require(desc.at("identifier")==(k==Kind::Trident?"geometry.trident":"geometry.shield"));
    int width=desc.at("texture_width").get<int>(),height=desc.at("texture_height").get<int>();
    require(width>0 && height>0 && width<=4096 && height<=4096);
    auto const& bones=definition.at("bones");
    require(bones.is_array() && bones.size()==1);
    auto const& root=bones[0];
    require(root.at("name")==(k==Kind::Trident?"pole":"shield") && vector(root.at("pivot"))==pivot(k));
    require(!root.contains("rotation") && !root.contains("texture_meshes") && !root.value("mirror",false));
    auto const& cubes=root.at("cubes");
    require(cubes.is_array() && !cubes.empty() && cubes.size()<=32);
    if (k==Kind::Shield) require(width==64 && height==64 && cubes.size()==2 &&
        root.at("binding")=="q.item_slot_to_bone_name(c.item_slot)");
    models::Batch batch;
    batch.texture=k==Kind::Trident?"textures/entity/trident":"textures/entity/shield";
    batch.quads.reserve(cubes.size()*6);
    for(auto const& cube:cubes) {
        require(!cube.contains("rotation") && !cube.value("mirror",false));
        auto size=vector(cube.at("size"));
        auto start=vector(cube.at("origin"))-pivot(k);
        auto extra=cube.value("inflate",0.f);
        require(glm::all(glm::greaterThan(size,glm::vec3{0})) && std::abs(extra)<=1.f);
        auto const& uv=cube.at("uv");
        require(uv.is_array() && uv.size()==2);
        auto u=uv[0].get<float>(),v=uv[1].get<float>();
        auto x=size.x,y=size.y,z=size.z;
        require(u>=0 && v>=0 && u+2*(x+z)<=width && v+y+z<=height);
        auto face=[&](std::array<unsigned,4> indices,float a,float b,float w,float h) {
            auto& q=batch.quads.emplace_back();
            for(int i=0;i<4;++i) {
                auto n=indices[i];
                auto point=[&](int axis,int bit){
                    return start[axis] + (n&bit ? size[axis]+extra : -extra);
                };
                // Reversing Y changes winding. Keep outward-facing quads.
                q[3-i]={point(0,4),-point(1,2),point(2,1),
                        (a+(i>=2 ? w : 0))/width,(b+(i==1 || i==2 ? h : 0))/height};
            }
        };
        face({2,0,1,3},u,v+z,z,y);
        face({6,4,0,2},u+z,v+z,x,y);
        face({7,5,4,6},u+z+x,v+z,z,y);
        face({3,1,5,7},u+z+x+z,v+z,x,y);
        face({2,3,7,6},u+z,v,x,z);
        face({1,0,4,5},u+z+x,v+z,x,-z);
    }
    models::Model result;
    result.push_back(std::move(batch));
    return result;
}

inline bool stockShield(std::string const& entity) {
    using Json=nlohmann::json;
    if (entity.empty() || entity.size()>65536) return false;
    auto definition=Json::parse(entity,nullptr,false,true);
    if (definition.is_discarded()) return false;
    try {
        auto const& link=definition.at("minecraft:attachable").at("description");
        if (link.at("identifier")!="minecraft:shield" ||
            link.at("geometry").at("default")!="geometry.shield" ||
            link.at("textures").at("default")!="textures/entity/shield" ||
            link.at("materials").at("default")!="entity_alphatest") return false;
        auto const& controllers=link.at("render_controllers");
        if (!controllers.is_array() || controllers.size()!=1) return false;
        auto const& entry=controllers.front();
        if (entry=="controller.render.shield") return true;
        // Epic Fight keeps the stock mesh and texture. Its controller hides
        // the stock copy while the combat rig draws its own shield.
        return entry.is_object() && entry.size()==1 &&
            entry.at("controller.render.item_default")==
                "!(c.owning_entity->v.ef_shield_wrist) && (!c.is_first_person || !(c.owning_entity->v.epicfight_rig))" &&
            link.at("item").at("minecraft:shield")=="q.is_owner_identifier_any('minecraft:player')";
    } catch (Json::exception const&) { return false; }
}

struct SpearAsset { std::string_view id,texture; };
inline constexpr SpearAsset spears[]{
    {"minecraft:wooden_spear",   "textures/entity/spear/wood_spear"},
    {"minecraft:stone_spear",    "textures/entity/spear/stone_spear"},
    {"minecraft:copper_spear",   "textures/entity/spear/copper_spear"},
    {"minecraft:iron_spear",     "textures/entity/spear/iron_spear"},
    {"minecraft:golden_spear",   "textures/entity/spear/gold_spear"},
    {"minecraft:diamond_spear",  "textures/entity/spear/diamond_spear"},
    {"minecraft:netherite_spear","textures/entity/spear/netherite_spear"}
};

// A custom geometry or a different texture binding has its own renderer.
inline bool stockSpear(SpearAsset asset,std::string const& geo,std::string const& entity) {
    using Json=nlohmann::json;
    if (geo.size()>65536 || entity.size()>65536) return false;
    auto document=Json::parse(geo,nullptr,true,true);
    auto const& all=document.at("minecraft:geometry");
    if (all.size()!=1) return false;
    auto const& desc=all.at(0).at("description");
    auto const& bones=all.at(0).at("bones");
    if (desc.at("identifier")!="geometry.spear" || desc.at("texture_width")!=32 ||
        desc.at("texture_height")!=32 || bones.size()!=1) return false;
    auto const& bone=bones.at(0);
    auto const& sprites=bone.at("texture_meshes");
    if (bone.at("name")!="spear" || bone.contains("cubes") || bone.contains("rotation") ||
        bone.at("binding")!="q.item_slot_to_bone_name(c.item_slot)" || sprites.size()!=1) return false;
    auto const& sprite=sprites.at(0);
    if (sprite.at("texture")!="default" || sprite.at("use_pixel_depth")!=false ||
        sprite.at("rotation")!=Json::array({0,-45,90}) ||
        sprite.at("local_pivot")!=Json::array({0,.5,0})) return false;
    auto definition=Json::parse(entity,nullptr,true,true);
    auto const& link=definition.at("minecraft:attachable").at("description");
    return link.at("identifier")==std::string{asset.id} && link.at("geometry").at("default")=="geometry.spear" &&
           link.at("textures").at("default")==std::string{asset.texture} &&
           link.at("materials").at("default")=="entity_alphatest" &&
           link.at("render_controllers")==Json::array({"controller.render.item_default"});
}

using SpearAlpha=std::array<unsigned char,32*32>;

inline std::optional<SpearAlpha> spearAlpha(unsigned width,unsigned height,
                                             std::span<unsigned char const> rgba) {
    if (width!=32 || height!=32 || rgba.size()!=32*32*4) return {};
    SpearAlpha alpha{};
    for (size_t i=0;i<alpha.size();++i) alpha[i]=rgba[4*i+3];
    return alpha;
}

// The in-hand sprite spans 16 model pixels. Use the occupied runs on
// each face and extrude only exposed texel edges, including inner gaps.
inline models::Model spriteMesh(std::string_view texture,glm::mat4 const& display,
                                int pixels,std::span<unsigned char const> alpha) {
    if (pixels<1 || pixels>64 || alpha.size()!=size_t(pixels*pixels))
        throw std::runtime_error("Unsupported item texture size");
    models::Batch batch;
    batch.texture=texture;
    float pixel=16.f/pixels;
    auto filled=[&](int x,int y) {
        return x>=0 && y>=0 && x<pixels && y<pixels && alpha[pixels*y+x]>=128;
    };
    auto point=[&](int x,int y,float z,float u,float v) {
        auto p=display*glm::vec4{pixel*x-8,8-pixel*y,z,1};
        return models::Vertex{p.x,p.y,p.z,u/pixels,v/pixels};
    };
    auto face=[&](int x,int y,int end,float z,bool back) {
        auto p=[&](int i,int j){return point(i,j,z,float(i),float(j));};
        models::Quad q{p(x,y),p(x,y+1),p(end,y+1),p(end,y)};
        if (back) std::reverse(q.begin(),q.end());
        batch.quads.push_back(q);
    };
    batch.quads.reserve(220);
    for(int y=0;y<pixels;++y) for(int x=0;x<pixels;) {
        if (!filled(x,y)) { ++x; continue; }
        int start=x;
        do {
            auto edge=[&](int a,int b,int c,int d) {
                auto p=[&](int i,int j,float z){return point(i,j,z,x+.5f,y+.5f);};
                batch.quads.push_back({p(a,b,-.5f),p(c,d,-.5f),p(c,d,.5f),p(a,b,.5f)});
            };
            if (!filled(x-1,y)) edge(x,y,x,y+1);
            if (!filled(x+1,y)) edge(x+1,y+1,x+1,y);
            if (!filled(x,y-1)) edge(x+1,y,x,y);
            if (!filled(x,y+1)) edge(x,y+1,x+1,y+1);
            ++x;
        } while (filled(x,y));
        // Vanilla's generated front and back have a .01 model-pixel inset.
        face(start,y,x,.49f,false);
        face(start,y,x,-.49f,true);
    }
    if (batch.quads.empty()) throw std::runtime_error("Empty item texture");
    models::Model result;
    result.push_back(std::move(batch));
    return result;
}

inline models::Model spearMesh(SpearAsset asset,SpearAlpha const& alpha) {
    return spriteMesh(asset.texture,spearDisplay(),32,alpha);
}

struct RangedFrame { std::string_view texture,key; };
inline constexpr RangedFrame rangedFrames[]{
    {"textures/items/bow_standby","minecraft:bow"},
    {"textures/items/bow_pulling_0","minecraft:bow#pulling_0"},
    {"textures/items/bow_pulling_1","minecraft:bow#pulling_1"},
    {"textures/items/bow_pulling_2","minecraft:bow#pulling_2"},
    {"textures/items/crossbow_standby","minecraft:crossbow"},
    {"textures/items/crossbow_pulling_0","minecraft:crossbow#pulling_0"},
    {"textures/items/crossbow_pulling_1","minecraft:crossbow#pulling_1"},
    {"textures/items/crossbow_pulling_2","minecraft:crossbow#pulling_2"},
    {"textures/items/crossbow_arrow","minecraft:crossbow#arrow"},
    {"textures/items/crossbow_firework","minecraft:crossbow#firework"}
};
inline constexpr bool ranged(std::string_view id) {
    return id=="minecraft:bow" || id=="minecraft:crossbow";
}

// One decision per first-person pass. A successful replacement covers the
// following glint and base callbacks. A declined draw stays native.
template<class Submit> bool rangedItem(bool drawn,bool& native,bool canSubmit,Submit submit) {
    if (drawn) return true;
    if (!native && canSubmit && submit()) return true;
    native=true;
    return false;
}

// Java 26.4 uses integer use duration. A loaded projectile wins even
// while the client still reports an active use timer.
inline constexpr int rangedFrame(bool crossbow,int elapsed,int quick,std::string_view loaded,bool meshStarted) {
    // The bow's duration clock starts at the .5 second mesh cue. The
    // crossbow reads the original use duration once its own cue fires.
    if (!crossbow) return elapsed<0 || !meshStarted?0:elapsed<23?1:elapsed<28?2:3;
    if (!loaded.empty() && loaded!="minecraft:air")
        return loaded=="minecraft:fireworks" || loaded=="minecraft:firework_rocket" ? 9 : 8;
    int duration=25-5*std::clamp(quick,0,4);
    return elapsed<0 || !meshStarted?4:elapsed>=duration?7:float(elapsed)/duration>=.58f?6:5;
}
} // namespace punchy::attachable
