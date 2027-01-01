#pragma once
#include "HeldModels.h"
#include <nlohmann/json.hpp>

namespace punchy::attachable {
inline constexpr auto grappleId="parcool:grappling_hook";
inline constexpr auto grappleTexture="textures/parcool/item/grappling_hook_model";

// Reuse the equipped hook from the active pack. Its eight parts include
// double-sided, zero-thickness flukes that a box-UV reader would discard.
inline models::Model grappleModel(std::string const& entity,std::string const& geometry) {
    using Json=nlohmann::json;
    if(entity.size()>16384 || geometry.size()>32768)return {};
    try {
        auto description=Json::parse(entity).at("minecraft:attachable").at("description");
        if(description.at("identifier")!=grappleId || description.at("textures").at("default")!=grappleTexture ||
           description.at("geometry").at("default")!="geometry.parcool.grappling_hook")return {};
        auto doc=Json::parse(geometry);
        auto const& shapes=doc.at("minecraft:geometry");
        auto const& shape=shapes.at(0);
        auto const& desc=shape.at("description");
        auto const& bones=shape.at("bones");
        auto const& bone=bones.at(0);
        auto const& cubes=bone.at("cubes");
        if(shapes.size()!=1 || desc.at("identifier")!="geometry.parcool.grappling_hook" ||
           desc.at("texture_width")!=32 || desc.at("texture_height")!=32 ||
           bones.size()!=1 || bone.at("name")!="grapple_grip" || bone.at("pivot")!=Json::array({0,24,0}) ||
           bone.contains("rotation") || !cubes.is_array() || cubes.size()!=8)return {};
        models::Model model(1);
        auto& batch=model.front();
        batch.texture=grappleTexture;
        batch.quads.reserve(24);
        for(auto const& cube:cubes){
            if(cube.contains("rotation") || cube.contains("inflate") || cube.contains("mirror"))return {};
            auto base=cube.at("origin").get<std::array<float,3>>();
            auto size=cube.at("size").get<std::array<float,3>>();
            for(unsigned j=0;j<3;++j)
                if(!(std::abs(base[j])<=32 && size[j]>=0 && size[j]<=16))return {};
            auto const& uv=cube.at("uv");
            auto face=[&](char const* name,std::array<int,4> indices,int axis){
                if(size[(axis+1)%3]==0 || size[(axis+2)%3]==0)return true;
                auto const& f=uv.at(name);
                auto a=f.at("uv").get<std::array<float,2>>();
                auto d=f.at("uv_size").get<std::array<float,2>>();
                if(axis==1)for(int j=0;j<2;++j){a[j]+=d[j];d[j]=-d[j];}
                auto& q=batch.quads.emplace_back();
                for(int i=0;i<4;++i){
                    auto n=indices[i];
                    float u=(a[0]+(i>=2?d[0]:0))/32, v=(a[1]+(i==1 || i==2?d[1]:0))/32;
                    if(!(u>=0 && u<=1 && v>=0 && v<=1))return false;
                    // Undo the resource export's X reflection and wrist origin.
                    // Apply the same neutral item offsets as held_models.transform.
                    q[i]={-base[0]-(n&4?0:size[0])-.64f,base[1]-24+(n&2?size[1]:0)-.48f,
                          base[2]+(n&1?size[2]:0)-.32f,u,v};
                }
                return true;
            };
            if(!face("north",{6,4,0,2},2) || !face("south",{3,1,5,7},2) ||
               !face("east",{2,0,1,3},0) || !face("west",{7,5,4,6},0) ||
               !face("up",{2,3,7,6},1) || !face("down",{1,0,4,5},1))return {};
        }
        if(batch.quads.size()!=24)return {};
        return model;
    } catch(Json::exception const&){return {};}
}
} // namespace punchy::attachable
