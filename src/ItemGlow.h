#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <limits>
#include <map>
#include <stdexcept>
#include <string>
#include <glm/glm.hpp>
#include <nlohmann/json.hpp>

class BaseActorRenderContext;

namespace punchy::glow {
// Better Lanterns has an independent mesh bank even with 3D Items off.
constexpr std::array<bool,2> hands(bool items3D,bool lanternMain,bool lanternOff) {
    return {items3D || lanternMain,items3D || lanternOff};
}
struct Profile {
    glm::vec3 point[2]{};
    std::string texture;
    float radius{},alpha{};
    bool bright{}, dark{}, menu{}, additive{};
    bool enabled(bool darkEffects) const {return darkEffects || (!dark && !menu);}
};
using Library=std::map<std::string,Profile,std::less<>>;
inline Library read(std::filesystem::path const& file) {
    if (std::filesystem::file_size(file)>1024*1024) throw std::runtime_error("Oversized item lights");
    std::ifstream stream(file,std::ios::binary);
    auto data=nlohmann::json::parse(stream,nullptr,false);
    if (!data.is_object() || data.empty() || data.size()>2048) throw std::runtime_error("Invalid item lights");
    Library result;
    for (auto const& [key,value]:data.items()) {
        Profile p{};
        p.texture=value.at("texture").get<std::string>();
        p.radius=value.at("radius").get<float>();
        p.alpha=value.at("alpha").get<float>();
        p.bright=value.at("bright").get<bool>();
        p.dark=value.at("dark").get<bool>();
        p.menu=value.at("menu").get<bool>();
        p.additive=value.at("additive").get<bool>();
        if (key.empty() || key.size()>512 || p.texture.size()!=24 ||
            p.texture.find_first_not_of("0123456789abcdef")!=std::string::npos ||
            !(p.radius>0 && p.radius<=4 && p.alpha>=0 && p.alpha<=1))
            throw std::runtime_error("Invalid item light");
        p.texture="textures/punchy/items/"+p.texture;
        for (bool side:{false,true}) {
            auto const& v=value.at(side?"left":"right");
            if (!v.is_array() || v.size()!=3) throw std::runtime_error("Invalid light placement");
            for (int j=0;j<3;++j) {
                auto c=v.at(j).get<float>();
                if (!(std::abs(c)<=256)) throw std::runtime_error("Invalid light offset");
                p.point[side][j]=c;
            }
        }
        result.emplace(key,std::move(p));
    }
    return result;
}

// Java changes its local glow and alpha independently as light falls.
// The first frame takes the target, later frames ease at different rates.
struct Fade {
    float alpha{std::numeric_limits<float>::quiet_NaN()}, glow{alpha};
    static float smooth(float from,float target) {
        return std::isfinite(from)?std::lerp(from,target,target>from?.18f:.05f):target;
    }
    float sample(Profile const& profile,float light) {
        if (!profile.dark) return profile.alpha;
        float darkness=1-std::clamp(light,0.f,1.f);
        alpha=smooth(alpha,std::lerp(.1f,std::clamp(profile.alpha,.1f,1.f),darkness));
        glow=smooth(glow,std::lerp(.2f,1.f,darkness));
        return std::min(1.f,alpha*glow);
    }
};
void render(BaseActorRenderContext&,Profile const&,glm::vec3 center,float alpha,float brightness);
} // namespace punchy::glow
