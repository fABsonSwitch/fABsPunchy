#include "ItemParticles.h"
#include <cassert>
#include <iostream>
#include <string>
using namespace punchy::particles;

int main() {
    for (auto name:{"oak","spruce","birch","jungle","acacia","dark_oak","mangrove","azalea","flowering_azalea"})
        assert(resolve(std::string{"minecraft:"}+name+"_leaves")==Kind::Green);
    assert(resolve("minecraft:cherry_leaves")==Kind::Cherry);
    assert(resolve("minecraft:pale_oak_leaves")==Kind::Pale);
    for (auto name:{"minecraft:air","addon:oak_leaves","minecraft:cod_bucket","minecraft:bucket",
                    "minecraft:oak_sapling","minecraft:other_leaves",""}) assert(resolve(name)==Kind::None);
    glm::dvec3 origin{124.5,4.5,-22.5};
    glm::mat3 frame{1};
    for (auto type:{Kind::Green,Kind::Cherry,Kind::Pale}) {
        Stream s;
        Input i;
        s.emit(1,type,origin,frame,i);
        assert(s.active.empty());
        i.sprint=true;
        for (int pass=0;pass<24;++pass) s.emit(1,type,origin,frame,i);
        assert(s.active.size()==2);
        i.falling=true;
        i.attack=2;
        for (int pass=0;pass<24;++pass) s.emit(2,type,origin,frame,i);
        assert(s.active.size()==8);
        i.mine=3;
        i.mining=true;
        s.emit(3,type,origin,frame,i);
        assert(s.active.size()==14);
        for (auto& dot:s.active) {
            assert(glm::all(glm::lessThanEqual(glm::abs(dot.position-origin),glm::dvec3{.3,.2,.3})));
            assert(glm::all(glm::lessThanEqual(glm::abs(dot.velocity),glm::dvec3{.075,.05,.075})));
        }
        for (int t=0;t<20;++t) s.advance(1);
        assert(s.active.size()==(type==Kind::Green?14u:4u));
        if (type==Kind::Cherry) assert(s.active[0].data.atlas==Atlas::CherryFall);
        for (int t=0;t<40;++t) s.advance(1);
        assert(s.active.empty());
    }
    for (auto name:{"milk","water","powder_snow","lava"}) {
        auto type=resolve(std::string{"minecraft:"}+name+"_bucket");
        assert(type!=Kind::None);
        Stream s;
        Input i{true,true,false,-1,1};
        s.emit(1,type,origin,frame,i);
        assert(s.active.empty());
        i.mine=1;
        for (int t=0;t<6;++t) s.emit(1,type,origin,frame,i);
        assert(s.active.size()==4);
        i.mining=true;
        s.emit(2,type,origin,frame,i);
        assert(s.active.size()==6);
        auto initial=s.active.front();
        s.advance(1);
        auto const& dot=s.active.front();
        auto expected=initial.velocity*.985;
        expected.y-=.65f*.05f;
        assert(glm::length(expected-dot.velocity)<1.e-8);
        assert(glm::length(initial.position+expected-dot.position)<1.e-8);
        assert(dot.alpha()==1 && std::abs(dot.size()-.057f)<1.e-6f);
        for(int t=1;t<20;++t) s.advance(1);
        assert(s.active.empty());
    }
    for (auto name:{"minecraft:pink_petals","minecraft:leaf_litter","minecraft:wildflowers"}) {
        auto type=resolve(name);
        assert(placement(type));
        for (unsigned face=0;face<6;++face) {
            Stream s;
            Use event{type,{1,2,3},face,0};
            s.place(event);
            assert(s.active.empty());
            event.order=1;
            for(int pass=0;pass<5;++pass) s.place(event);
            assert(s.active.size()==10);
            int axis=(face/2+1)%3;
            for (auto const& p:s.active) {
                auto v=p.position[axis]-event.block[axis];
                assert(std::abs(v-((face&1)?1.0015:-.0015))<=.3);
            }
            event.order=2;
            s.place(event);
            event.order=3;
            event.face=6;
            s.place(event);
            assert(s.active.size()==20);
            event.face=face;
            for(;event.order<150;++event.order) s.place(event);
            assert(s.active.size()==Stream::maximum);
        }
    }
    for(unsigned i=0;i<12;++i) {
        auto cherry=uv(Kind::Cherry,Atlas::Cherry,i);
        auto pale=uv(Kind::Pale,Atlas::Leaf,i);
        assert(std::abs(cherry.z-cherry.x-.25f)<1.e-6f);
        assert(std::abs(pale.z-pale.x-5.f/28.f)<1.e-6f);
        assert(int(std::round(cherry.x*4))==int(i/3) && int(std::round(cherry.y*3))==int(i%3));
        assert(int(std::round(pale.x*28))==int(1+7*(i%4)) && int(std::round(pale.y*21))==int(1+7*(i/4)));
    }
    std::cout << "PASS 18 held item emitters, negative controls, 6 placement faces, per-frame deduplication, pulse timing, UVs, motion, lifetime and capacity\n";
}
