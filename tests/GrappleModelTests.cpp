#include "../src/GrappleModel.h"
#include "../src/Motion.h"
#include <iostream>
#include <iterator>
int main(int argc,char** argv) {
    using namespace punchy;
    using namespace punchy::attachable;
    static_assert(handItem("parcool:hook") && !handItem("other:hook"));
    static_assert(gripFor(grappleId)==Grip::Reserved);
    if(argc!=4)return 1;
    auto read=[](char const* path){
        std::ifstream f(path);
        return std::string(std::istreambuf_iterator<char>(f),{});
    };
    auto entity=read(argv[1]),geo=read(argv[2]);
    auto mesh=grappleModel(entity,geo);
    if(mesh.size()!=1 || mesh[0].quads.size()!=24 || mesh[0].texture!=grappleTexture)return 2;
    std::ifstream src(argv[3]);
    for(auto const& quad:mesh[0].quads)for(auto v:quad){
        for(float a:{v.x,v.y,v.z,v.u,v.v}){
            float b;
            if(!(src>>b) || !(std::abs(a-b)<.00001f))return 3;
        }
    }
    float extra;
    if(src>>extra)return 4;
    auto bad=nlohmann::json::parse(geo);
    bad["minecraft:geometry"][0]["bones"][0]["cubes"][0]["uv"]["north"]["uv"]={-1,100};
    if(!grappleModel(entity,bad.dump()).empty() || !grappleModel("",geo).empty() ||
       !grappleModel(entity,"{}").empty() || !grappleModel(entity,geo.substr(0,100)).empty())return 5;
    std::cout<<"PASS hook, 96 Java vertices including UVs and double-sided faces, native fallback\n";
}
