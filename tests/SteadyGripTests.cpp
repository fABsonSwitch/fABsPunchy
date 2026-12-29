#include "SpecialRoute.h"
#include "AttachablePose.h"
#include <cassert>
#include <cstdio>
using namespace punchy;
using glm::mat4;

static float distance(mat4 const& a,mat4 const& b) {
    float d=0.f;
    for(int i=0;i<4;++i) d=std::max(d,glm::length(a[i]-b[i]));
    return d;
}

int main(int argc,char** argv) {
    if (argc!=2) return 2;
    auto bank=clips::Bank::read(argv[1]);
    using Route=SpecialRoute;
    using Name=std::string_view;
    constexpr Name bow="minecraft:bow",crossbow="minecraft:crossbow",shield="minecraft:shield";
    for (auto id:{"minecraft:spyglass","minecraft:trident","minecraft:map","other:bow","other:shield"})
        for (bool left:{false,true}) assert(!Route::steadyGrip(id,left));
    for (auto id:{bow,crossbow}) assert(!Route::steadyGrip(id,true));
    int frames=0,ends=0;
    float worst=0;
    for (auto id:{bow,crossbow,shield}) for (bool left:{false,true}) {
        if (left && id!=shield) continue;
        assert(Route::steadyGrip(id,left));
        for (bool companion:{false,true}) for (int release:{2,12,28,70}) {
            Route route;
            Route::Input in;
            in.key={1,0,0,left?-1:10};
            in.id=left ? Name{} : id;
            if (left) {in.off=id; in.offId=10;}
            auto idle=id==shield ? attachable::first(attachable::Kind::Shield,left,false,companion) :
                inspection::socket(left);
            bool playing=false;
            mat4 last=idle;
            for (int tick=0;tick<release+55;++tick) {
                in.blocking=id==shield && tick<release;
                in.usingItem=id!=shield && tick<release;
                in.elapsed=tick;
                in.charged=id==crossbow && release>=25 && tick>=25;
                for (int i=0;i<32;++i) {
                    auto p=route.update(&bank,in,tick,float(i)/32,1.f);
                    auto weight=Route::guardWeight(p,left);
                    assert(weight>=0 && weight<=1 && !Route::guardWeight(p,!left));
                    auto local=id==shield ? attachable::shield(left,companion,weight) : idle;
                    auto item=Route::itemFrame(p,id,companion)*local;
                    assert(std::abs(glm::determinant(glm::mat3(item))*4096-1)<.001f);
                    if (playing && !p.active) {
                        assert(distance(item,idle)<.00001f);
                        worst=std::max(worst,distance(last,idle));
                        ++ends;
                    }
                    playing=p.active;
                    last=item;
                    ++frames;
                }
            }
            assert(!playing && distance(last,idle)<.00001f);
        }
    }
    assert(ends==32 && worst<.001f);
    std::printf("Passed %d frames, %d returns to idle, worst final step %.9g\n",frames,ends,worst);
}
