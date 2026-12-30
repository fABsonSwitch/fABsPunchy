#include "HeldMaterialMotion.h"
#include <cassert>
#include <cmath>
#include <iostream>
#include <fstream>

using namespace punchy;
using namespace punchy::heldMaterial;
static bool near(glm::vec4 a,glm::vec4 b) {return glm::length(a-b)<.0001f;}
int main(int argc,char** argv) {
    Selection key{3,0,1,32};
    if (argc==2) {
        std::ifstream in(argv[1]);
        int i,count{};
        bool g,w,j,h;
        float dt,vy,d,y,dist,value,speed,pitch,worst{};
        Mace m;
        Slime s;
        while (in>>i>>dt>>g>>w>>vy>>d>>j>>y>>dist>>h>>value>>speed>>pitch) {
            if (!i) {m={};s={};}
            m.step(key,i,h,g,w,vy,y,[&]{return dist;});
            s.frame(dt,g,w,vy,d,j);
            float error=std::max({std::abs(s.value-value),std::abs(s.velocity-speed),std::abs(m.pitch-pitch)});
            assert(error<.00002f);
            worst=std::max(error,worst);
            ++count;
        }
        assert(count==2880);
        std::cout<<"Original Java MacePhysics.tick and SlimeInHandPhysics.State samples "<<count<<", max error "<<worst<<'\n';
    }
    assert(identify("minecraft:mace")==Kind::Mace && identify("minecraft:slime_ball")==Kind::Ball);
    assert(identify("minecraft:slime")==Kind::Block && identify("minecraft:slime_block")==Kind::Block);
    assert(identify("custom:mace")==Kind::None && identify("minecraft:honey_block")==Kind::None);
    int traces{};
    auto trace=[&] { ++traces; return 5.; };
    Mace m;
    m.step(key,1,false,false,false,-.3f,99.,trace);
    m.step(key,2,true,false,false,-.4f,98.,trace);
    assert(traces==1 && m.falling && m.sample(key,.5f)==-6.25f);
    m.step(key,2,true,false,false,-.4f,98.,trace);
    assert(traces==1 && m.sample(key,1.f)==-12.5f);
    m.step(key,3,true,true,false,-.4f,97.,trace);
    assert(traces==1 && !m.falling && m.pitch==-9.375f);
    key.dimension++;
    m.step(key,4,true,false,false,-.15f,90.,trace);
    assert(traces==1 && !m.falling && m.pitch==0);
    m.step(key,5,true,false,false,-.16f,90.,trace);
    assert(traces==2 && m.falling && m.pitch==0);
    m.step(key,6,true,false,true,-.4f,89.,trace);
    assert(traces==2 && !m.falling && m.pitch==0);
    Hand a,b;
    auto f=a.pose(key,Kind::Ball,m,1.f,.02f,false,false,.3f,0,true);
    assert(f.amount<0.f && b.spring.value==0.f);
    auto held=a.pose(key,Kind::Block,m,1.f,0.f,false,false,.3f,0,true);
    assert(f.amount==held.amount);
    a.pose(key,Kind::None,m,1.f,.02f,false,false,.3f,0,true);
    assert(a.spring.value==0.f && a.spring.velocity==0.f);
    for (bool left:{false,true}) {
        auto origin=armFrame(left)[3];
        auto grip=armFrame(left)*glm::vec4{left?1.f:-1.f,8.f,0,1};
        auto arm=glm::rotate(glm::mat4{1},.37f,{0,0,1});
        auto item=arm;
        auto before=arm;
        heldMaterial::Pose{Kind::Mace,-50.f}.apply(arm,item,left);
        assert(near(arm*origin,before*origin) && near(item*grip,arm*grip) && !near(arm*grip,before*grip));
        before=item;
        heldMaterial::Pose{Kind::Block,.6f}.apply(arm,item,left);
        assert(arm==before && near(item*grip,before*grip));
        auto delta=item*glm::inverse(before);
        assert(near(delta[0],{.7f,0,0,0}) && near(delta[1],{0,1.6f,0,0}) && near(delta[2],{0,0,.7f,0}));
    }
    std::cout<<"PASS lazy terrain probe, late equip, gravity and owner gates, grip pivots, independent hands\n";
}
