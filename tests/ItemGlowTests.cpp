#include "ItemGlow.h"
#include <cassert>
#include <iostream>
using namespace punchy::glow;

int main(int argc,char** argv) {
    for (bool items3D : {false,true}) for (bool main : {false,true}) for (bool off : {false,true}) {
        auto allowed=hands(items3D,main,off);
        assert(allowed[0]==(main || items3D));
        assert(allowed[1]==(off || items3D));
    }
    Profile p;
    p.alpha=.6f;
    p.bright=true;
    assert(p.enabled(false) && p.enabled(true));
    Fade f;
    assert(f.sample(p,1.f)==.6f && f.sample(p,0.f)==.6f);
    p.dark=true;
    assert(!p.enabled(false) && p.enabled(true));
    assert(std::abs(f.sample(p,1)-.02f)<.00001f);
    assert(std::abs(f.sample(p,0)-(.19f*.344f))<.00001f);
    assert(std::abs(f.sample(p,1)-(.1855f*.3368f))<.00001f);
    p.dark=false;
    p.menu=true;
    assert(!p.enabled(false) && p.enabled(true));
    std::cout<<"PASS local dark emitter visibility, smoothing, menu and ordinary lights\n";
    if (argc==2) {
        auto lib=read(argv[1]);
        assert(lib.size()==49);
        int lights{};
        for (auto const& [id,profile]:lib) {
            assert(id.starts_with("minecraft:"));
            assert(profile.texture.starts_with("textures/punchy/items/"));
            assert(!profile.dark && !profile.menu && profile.enabled(false));
            assert(profile.bright);
            lights+=profile.additive;
        }
        assert(lights==3);
        auto const& diamond=lib.at("minecraft:diamond");
        assert(glm::length(diamond.point[0]-glm::vec3{-1.4963733f,3.617991f,1.531723f})<.0001f);
        assert(glm::length(diamond.point[1]-glm::vec3{-.02f,3.61f,1.75f})<.0001f);
        assert(diamond.radius==.5f && diamond.alpha==.6f && !diamond.additive);
        assert(lib.at("minecraft:experience_bottle").additive);
        assert(lib.at("minecraft:lava_bucket").radius==.4f);
        std::cout<<"PASS 49 item profiles, independent hand offsets and three additive bottle textures\n";
    }
}
