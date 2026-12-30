#pragma once

#include "ArmArmor.h"
#include <span>

namespace punchy::armor {

// Store only indices into the known equipment tables. The item tag never
// supplies part of a file path and the view can't outlive a mutable tag.
struct Trim {
    unsigned pattern{}, palette{};
    friend bool operator==(Trim const&,Trim const&)=default;
    explicit constexpr operator bool() const;
};
inline constexpr std::string_view patterns[]{
    "","bolt","coast","dune","eye","flow","host","raiser","rib","sentry",
    "shaper","silence","snout","spire","tide","vex","ward","wayfinder","wild"
};
inline constexpr std::string_view palettes[]{
    "","amethyst","copper","diamond","emerald","gold","iron","lapis","netherite",
    "quartz","redstone","resin","copper_darker","diamond_darker","gold_darker",
    "iron_darker","netherite_darker"
};
constexpr Trim::operator bool() const {
    return pattern && pattern<std::size(patterns) && palette && palette<std::size(palettes);
}

constexpr Trim trim(Material m,std::string_view pattern,std::string_view inlay) {
    if (m==Material::None || static_cast<unsigned>(m)>layers.size()) return {};
    if (pattern.starts_with("minecraft:")) pattern.remove_prefix(10);
    if (inlay.starts_with("minecraft:")) inlay.remove_prefix(10);
    Trim t;
    for (unsigned i=1;i<std::size(patterns);++i) if (pattern==patterns[i]) t.pattern=i;
    for (unsigned i=1;i<=11;++i) if (inlay==palettes[i]) t.palette=i;
    if (!t) return {};
    // EquipmentClientInfo.trim_overrides darkens a matching metal only.
    if (m==Material::Copper && inlay=="copper") t.palette=12;
    if (m==Material::Diamond && inlay=="diamond") t.palette=13;
    if (m==Material::Golden && inlay=="gold") t.palette=14;
    if (m==Material::Iron && inlay=="iron") t.palette=15;
    if (m==Material::Netherite && inlay=="netherite") t.palette=16;
    return t;
}

inline std::string patternPath(Trim t) {
    return t ? "textures/trims/"+std::string(patterns[t.pattern]) : std::string{};
}
inline std::string palettePath(Trim t) {
    return t ? "textures/trims/color_palettes/"+std::string(palettes[t.palette]) : std::string{};
}

// Use the active pack's own pattern and palette. Resolve the small sleeve
// region once per equipped trim. Each coloured cell samples the centre of its
// palette entry in a single mesh, independent of the leather dye and glint.
inline models::Model trimModel(Material m,bool left,bool slim,Trim t,unsigned width,unsigned height,
                               std::span<unsigned char const> rgba,std::span<unsigned char const> base) {
    if (!t || width!=64 || height!=32 || rgba.size()!=64*32*4 || base.size()!=8*4) return {};
    auto const& source=model(m,left,slim);
    if (source.empty()) return {};
    models::Model out(1);
    auto& batch=out.front();
    batch.texture=palettePath(t);
    batch.quads.reserve(64);
    for (auto const& face : source.front().quads) {
        auto const& a=face[0];
        auto const& b=face[1];
        auto const& c=face[3];
        int cols=int(std::abs(b.u-a.u)*width);
        int rows=int(std::abs(c.v-a.v)*height);
        for (int j=0;j<rows;++j) for (int i=0;i<cols;++i) {
            auto x=unsigned((a.u+(b.u-a.u)*((i+.5f)/cols))*width);
            auto y=unsigned((a.v+(c.v-a.v)*((j+.5f)/rows))*height);
            auto pos=(y*width+x)*4;
            if (!rgba[pos+3]) continue;
            unsigned k=0;
            while (k<8 && (base[k*4]!=rgba[pos] || base[k*4+1]!=rgba[pos+1] ||
                           base[k*4+2]!=rgba[pos+2])) ++k;
            if (k==8 || rgba[pos+3]!=255) return {};
            auto point=[&](int col,int row) {
                // Separate coplanar submissions by less than 1/1000 of a
                // model pixel along the face normal to avoid depth flicker.
                auto at=[&](float start,float across,float down,float centre) {
                    float p=start+(across-start)*(float(col)/cols)+(down-start)*(float(row)/rows);
                    return (across==start && down==start) ? p+(start>centre ? 1.f : -1.f)/1024.f : p;
                };
                return models::Vertex{at(a.x,b.x,c.x,0),at(a.y,b.y,c.y,4),at(a.z,b.z,c.z,0),
                                      (k+.5f)/8.f,.5f};
            };
            batch.quads.push_back({point(i,j),point(i+1,j),point(i+1,j+1),point(i,j+1)});
        }
    }
    if (batch.quads.empty()) return {};
    return out;
}
} // namespace punchy::armor
