#pragma once
#include "HeldModels.h"
#include "InspectionFrame.h"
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

inline Profiles read(std::filesystem::path const& source, models::Library const& bank) {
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
    if (file.peek()!=std::char_traits<char>::eof()) throw std::runtime_error("Trailing offhand data");
    return profiles;
}
} // namespace punchy::offhand
