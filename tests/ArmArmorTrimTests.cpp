#include "ArmArmorTrim.h"
#include <cstdio>
#include <cstdlib>
#include <set>

namespace {
using namespace punchy::armor;
using M=Material;
void check(bool ok,char const* label) {
    if (!ok) {
        std::fprintf(stderr,"FAIL %s\n",label);
        std::exit(1);
    }
}
void selection() {
    for (auto const& layer:layers) {
        std::set<std::string> paths;
        for (auto pattern:patterns) {
            if (pattern.empty()) continue;
            for (auto inlay : {"amethyst","copper","diamond","emerald","gold","iron","lapis",
                               "netherite","quartz","redstone","resin"}) {
                auto t=trim(layer.material,std::string("minecraft:")+std::string(pattern),
                            std::string("minecraft:")+inlay);
                check(t && trim(layer.material,pattern,inlay)==t,"namespaced identifiers");
                bool match=layer.item.starts_with(inlay);
                check(palettePath(t)=="textures/trims/color_palettes/"+std::string(inlay)+(match?"_darker":""),
                      "matching material palette override");
                paths.emplace(patternPath(t)+" "+palettePath(t));
            }
        }
        check(paths.size()==198,"all 18 patterns and 11 inlays");
    }
    check(!trim(M::Diamond,"minecraft:../tide","gold") && !trim(M::None,"tide","gold") &&
          !trim(M::Leather,"flow","iron_darker") && !trim(M::Iron,"","gold") &&
          !trim(M::Iron,"custom:flow","copper") && !trim(M::Copper,"bolt","mod:resin") &&
          !Trim{19,1} && !Trim{1,17},"ignore invalid pattern, material or slot");
    std::puts("PASS 1386 stock trim combinations including matching inlays");
}
void mesh() {
    std::array<unsigned char,64*32*4> image{};
    std::array<unsigned char,8*4> base{};
    for (unsigned i=0;i<8;++i) {
        base[i*4]=static_cast<unsigned char>(10+i);
        base[i*4+3]=255;
    }
    auto t=trim(M::Leather,"coast","iron");
    // Paint a synthetic top pixel, front pixel, and one torso-only pixel.
    auto paint=[&](int x,int y,int shade) {
        auto p=(y*64+x)*4;
        image[p]=static_cast<unsigned char>(10+shade);
        image[p+3]=255;
    };
    paint(45,16,3); paint(44,20,7); paint(21,21,1);
    for (bool slim : {false,true}) for (bool left : {false,true}) {
        auto result=trimModel(M::Leather,left,slim,t,64,32,image,base);
        check(result.size()==1 && result.front().quads.size()==2,"sleeve pixels only");
        auto const& b=result.front();
        check(b.flags==0 && b.texture==palettePath(t),"uncoloured trim over dyed armour");
        check(b.quads[0][0].u==3.5f/8 && b.quads[1][0].u==7.5f/8,"palette centre");
        for (auto const& q:b.quads) for (auto const& v:q)
            check(v.u==q[0].u && v.v==.5f,"single swatch for entire pixel");
    }
    check(trimModel(M::Iron,false,false,t,32,32,image,base).empty(),"foreign size");
    check(trimModel(M::Iron,false,false,t,64,32,{image.data(),22},base).empty(),"truncated image");
    check(trimModel(M::Iron,false,false,t,64,32,image,{base.data(),30}).empty(),"truncated key");
    paint(45,16,8);
    check(trimModel(M::Iron,false,false,t,64,32,image,base).empty(),"unmapped source colour");
    std::puts("PASS separate palette on all arm variants, bounded invalid data and untouched torso");
}
}
int main() { selection(); mesh(); }
