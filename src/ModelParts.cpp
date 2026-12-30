#include "ModelParts.h"
#include <nlohmann/json.hpp>
#include <set>

namespace punchy::parts {
namespace {
using Json=nlohmann::json;
void require(bool ok) { if (!ok) throw std::runtime_error("Invalid held model parts"); }
glm::vec3 vector(Json const& j,float bound) {
    require(j.is_array()&&j.size()==3);
    glm::vec3 v{};
    for(int i=0;i<3;++i){
        v[i]=j.at(i).get<float>();
        require(std::abs(v[i])<=bound);
    }
    return v;
}
Mat transform(Json const& j,bool left) {
    require(j.is_array()&&j.size()==16);
    Mat m{1};
    for(int i=0;i<16;++i){
        m[i/4][i%4]=j.at(i).get<float>();
        require(std::abs(m[i/4][i%4])<=512.f);
    }
    float d=glm::determinant(glm::mat3(m));
    require(m[0].w==0 && m[1].w==0 && m[2].w==0 && m[3].w==1 && (left?-d:d)>1.e-6f);
    return m;
}
Settings settings(Json const& j){
    auto mode=j.at("mode").get<std::string>();
    require(mode=="forward"||mode=="full");
    auto number=[&](char const* field,float max){
        auto f=j.at(field).get<float>();require(f>=0&&f<=max);return f;
    };
    Settings s{number("up",180),number("down",180),number("force",1024),number("speed",128),
        number("camera",128),number("gravity",2048),number("motion",128),mode=="full",j.value("invert",false)};
    require(s.speed>0);
    return s;
}
}
Library read(std::filesystem::path const& root) {
    auto path=root/"held_parts.json";
    require(std::filesystem::file_size(path)<=1024*1024);
    std::ifstream f(path,std::ios::binary);
    auto data=Json::parse(f,nullptr,false);
    require(data.is_object()&&data.at("version")==1);
    auto const& models=data.at("models");
    auto const& display=data.at("display");
    require(models.is_object()&&!models.empty()&&models.size()<=512 &&
            display.is_object()&&display.size()==models.size());
    auto meshes=punchy::models::read(root/"held_parts.bin");
    Library lib;
    for(auto const&[key,body]:models.items()){
        require(!key.empty()&&key.size()<=248&&body.is_array()&&!body.empty()&&body.size()<=maxBones);
        auto& profile=lib.items[key];
        profile.display[0]=transform(display.at(key).at("right"),false);
        profile.display[1]=transform(display.at(key).at("left"),true);
        auto& bones=profile.bones;
        profile.offset=lib.bones;
        std::set<std::string> names;
        for(auto const& entry:body) {
            auto name=entry.at("name").get<std::string>();
            require(!name.empty()&&name.size()<=128&&names.insert(name).second);
            auto index=bones.size();
            auto& b=bones.emplace_back();
            require(entry.at("parent").is_number_integer());
            auto parent=entry.at("parent").get<std::int64_t>();
            require(parent>=-1&&parent<std::int64_t(index));
            b.parent=int(parent);
            b.pivot=vector(entry.at("pivot"),512);
            auto angles=vector(entry.at("rotation"),32);
            auto world=glm::translate(Mat{1},b.pivot);
            world=glm::rotate(world,angles.z,{0,0,1});
            world=glm::rotate(world,angles.y,{0,1,0});
            world=glm::rotate(world,angles.x,{1,0,0});
            b.world=b.parent<0?world:bones[b.parent].world*world;
            b.inverse=glm::inverse(b.world);
            if(!entry.at("physics").is_null()) {
                b.physics=settings(entry.at("physics"));
                b.dynamic=true;
                ++lib.dynamic;
            }
            auto mesh=meshes.extract(key+"/"+std::to_string(index));
            require(!mesh.empty());
            b.model=std::move(mesh.mapped());
            ++lib.bones;
        }
    }
    require(meshes.empty());
    return lib;
}
} // namespace punchy::parts
