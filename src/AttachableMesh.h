#pragma once
#include "AttachablePose.h"
#include "HeldModels.h"
#include <nlohmann/json.hpp>

namespace punchy::attachable {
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
} // namespace punchy::attachable
