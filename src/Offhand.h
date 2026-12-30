#pragma once
#include "HeldModels.h"
#include "InspectionFrame.h"
#include "LanternMotion.h"
#include <array>
#include <filesystem>
#include <fstream>
#include <map>
#include <stdexcept>
#include <string>

namespace punchy::offhand {
using Profiles = std::map<std::string,glm::mat4,std::less<>>;

// A local profile modifies an existing Java left-display model. Keep the
// occupied arm and item in pixel space up to the shared player transform.
inline glm::mat4 attach(std::array<float,10> const& values) {
    for (auto v : values)
        if (!(std::abs(v) <= 4096.f)) throw std::runtime_error("Invalid offhand profile");
    float scale = values[0];
    if (!(scale > 0.f && scale <= 16.f)) throw std::runtime_error("Invalid offhand scale");
    glm::vec3 shift{values[1],values[2],values[3]};
    glm::vec3 rotation{values[4],values[5],values[6]};
    glm::vec3 pivot{values[7],values[8],values[9]};
    constexpr glm::vec3 centre{.04f,-.14f,.11f};
    auto pose = glm::scale(inspection::socket(true),glm::vec3{scale});
    pose = glm::translate(pose,(pivot+centre)*16.f);
    pose = inspection::xyz(pose,rotation);
    return glm::translate(pose,(shift+glm::vec3{.04f,-.03f,-.02f}-centre)*16.f);
}

using LanternArms=std::array<LanternMotion::Profile,2>;
inline Profiles read(std::filesystem::path const& source, models::Library const& bank,
                     LanternArms* arms=nullptr, Profiles* idle=nullptr) {
    std::ifstream file(source,std::ios::binary);
    file.exceptions(std::ios::badbit | std::ios::failbit);
    auto number = [&]<class T>(T value) {
        file.read(reinterpret_cast<char*>(&value),sizeof(value));
        return value;
    };
    if (number(uint32_t{}) != 0x314c4850u) throw std::runtime_error("Invalid offhand header");
    auto count = number(uint32_t{});
    if (!count || count>bank.size()) throw std::runtime_error("Invalid offhand count");
    Profiles profiles;
    for (unsigned i=0; i<count; ++i) {
        auto n = number(uint16_t{});
        if (!n || n>256) throw std::runtime_error("Invalid offhand name");
        std::string id(n,' ');
        file.read(id.data(),n);
        if (!bank.contains(id) || id.find('#')!=std::string::npos || profiles.contains(id))
            throw std::runtime_error("Unpaired offhand model");
        profiles.emplace(id,attach(number(std::array<float,10>{})));
    }
    // Optional LDC1 transforms are relative to the shared left world
    // mesh. Retain compatibility with PHL1-only and separate lantern banks.
    Profiles correction;
    if (!arms && file.peek()!=std::char_traits<char>::eof()) {
        if (number(uint32_t{})!=0x3143444cu) throw std::runtime_error("Invalid left display header");
        auto size=number(uint32_t{});
        if (!size || size>bank.size()) throw std::runtime_error("Invalid left display count");
        for (unsigned i=0;i<size;++i) {
            auto n=number(uint16_t{});
            if (!n || n>256) throw std::runtime_error("Invalid left display name");
            std::string key(n,' ');
            file.read(key.data(),n);
            if (!bank.contains(key) || !profiles.contains(std::string_view(key).substr(0,key.find('#'))))
                throw std::runtime_error("Unpaired left display");
            auto a=number(std::array<float,12>{});
            for (float x:a) if (!(std::abs(x)<4096.f)) throw std::runtime_error("Invalid left display");
            glm::mat4 m({a[0],a[1],a[2],0},{a[3],a[4],a[5],0},
                        {a[6],a[7],a[8],0},{a[9],a[10],a[11],1});
            if (!(glm::determinant(m)>1.e-8f) || !correction.emplace(key,m).second)
                throw std::runtime_error("Degenerate or duplicate left display");
        }
    }
    if (arms) {
        *arms={LanternMotion::stock(false),LanternMotion::stock(true)};
        if (file.peek()==std::char_traits<char>::eof())return profiles;
        if (number(uint32_t{})!=0x3150414cu)throw std::runtime_error("Invalid lantern arm header");
        for (auto& pose:*arms) {
            auto arm=number(std::array<float,14>{});
            for (float v:arm)if (!(std::abs(v)<=360))throw std::runtime_error("Invalid lantern pose");
            if (arm[0]!=1 || arm[7]!=0 || arm[8]!=0 || arm[9]!=0 || !(arm[10]>0 && arm[10]<=16))
                throw std::runtime_error("Invalid lantern scale or pivot");
            for (int i:{1,2,3,11,12,13})if (std::abs(arm[i])>2)
                throw std::runtime_error("Invalid lantern offset");
            pose={{arm[1],-arm[2],-arm[3]},{arm[4],arm[5],arm[6]},{arm[11],arm[12],arm[13]},arm[10]};
        }
    }
    if (!file.eof() && file.peek()!=std::char_traits<char>::eof()) throw std::runtime_error("Trailing offhand data");
    if (idle) *idle=std::move(correction);
    return profiles;
}
} // namespace punchy::offhand
