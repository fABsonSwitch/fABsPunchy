#ifdef NDEBUG
#undef NDEBUG
#endif
#include "FishingLine.h"
#include "Traversal.h"
#include <cassert>
#include <iostream>
#include <limits>

using namespace punchy;
using namespace punchy::fishing;
using V=glm::vec3;
using M=glm::mat4;
using Strip=std::array<V,17>;
bool near(V a,V b) {return glm::length(a-b)<.0001f;}

int main(int argc,char** argv) {
    assert(argc==2);
    auto bank=models::read(argv[1]);
    auto p=modelTip(bank.at(castModel));assert(p);
    std::cout<<"Cast tip "<<p->x<<" "<<p->y<<" "<<p->z<<std::endl;
    assert(near(*p,{-.275797f,17.412497f,-4.862315f}));
    auto idle=modelTip(bank.at(rod));
    assert(idle && glm::distance(*p,*idle)>.2f);
    models::Model empty(1);assert(!modelTip(empty));
    empty[0].quads.resize(1);assert(!modelTip(empty));
    empty[0].quads[0][0].x=std::numeric_limits<float>::infinity();
    assert(!modelTip(empty));
    assert(adjust(*p,profiles::identity)==*p);
    for(int i=0;i<7;++i) {
        auto v=profiles::identity;
        v[i]+=(i<3?.05f:i<6?1.f:.01f);
        auto moved=adjust(*p,v);
        assert(finite(moved) && !near(moved,*p));
        if (i<3) assert(near(moved-*p,V(M{1}[i])*.05f));
        if (i==6) assert(near(moved,*p*1.01f));
    }
    assert(near(adjust({0,1,0},{1,0,0,0,0,90,2}),{-2,2,0}));
    for(int mask=0;mask<16;++mask)
        assert(editable(mask&1?rod:"minecraft:stick",mask&2,mask&4,mask&8)==(mask==13));
    std::cout<<"PASS baked cast, rejected degenerate inputs, seven line controls and tab availability\n";
    auto bind=glm::translate(Traversal::gripFrame(false),V{.04f,.14f,-.11f}*16.f);
    int samples{};
    float worst{};
    float farthest{};
    for(float fov:{49.f,70.f,90.f,106.f}) for(float aspect:{1.f,1.33333f,1.77778f,2.3f})
    for(int yaw=0;yaw<360;yaw+=15) for(int pitch=-45;pitch<=45;pitch+=15) {
        auto view=glm::rotate(M{1},glm::radians(float(yaw)),V{0,1,0});
        view=glm::rotate(view,glm::radians(float(pitch)),V{1,0,0});
        auto model=armToWorld(view)*bind;
        auto hand=glm::perspective(glm::radians(70.f),aspect,.05f,200.f);
        auto world=glm::perspective(glm::radians(fov),aspect,.05f,500.f);
        auto q=project(*p,model,view,hand,world);
        assert(q);
        farthest=std::max(farthest,glm::length(*q));
        auto a=hand*view*model*glm::vec4(*p,1.f);
        auto b=world*view*glm::vec4(*q,1.f);
        worst=std::max(worst,glm::distance(V(a)/a.w,V(b)/b.w));
        assert(worst<.0001f);
        ++samples;
    }
    {
        // A cast with the 66-degree hand argument and a 70-degree active
        // camera used to shift the attachment on an ultrawide window.
        auto lens=glm::perspective(glm::radians(70.f),1720.f/664.f,.05f,500.f);
        auto supplied=glm::perspective(glm::radians(66.f),1720.f/664.f,.05f,500.f);
        auto actual=armToWorld(M{1})*bind;
        auto contact=actual*glm::vec4(*p,1.f);
        auto restored=project(*p,actual,M{1},lens,lens);
        auto shifted=project(*p,actual,M{1},lens,supplied);
        assert(restored && shifted && *restored==V(contact));
        auto pixels=[&](V a){auto c=lens*glm::vec4(a,1); return glm::vec2(c)/c.w*glm::vec2{860,332};};
        auto drift=glm::length(pixels(*shifted)-pixels(V(contact)));
        assert(drift>15.f && glm::length(pixels(*restored)-pixels(V(contact)))<.01f);
        std::cout<<"PASS matching camera on cast, previous drift "<<drift<<" pixels"<<std::endl;
    }
    assert(!project(*p,M{1},M{1},M{1},M{0}));
    assert(!project(*p,M{1},M{1},M{0},M{1}));
    std::cout<<"PASS "<<samples<<" camera projections, maximum screen error "<<worst
             <<", farthest idle tip "<<farthest<<std::endl;
    int curves{};
    for(bool reverse:{false,true})for(float sag:{-3.f,-.04f,0.f,2.f})for(float span:{1.1f,3.f,12.f,60.f})
    for(auto root:{V{},V{.4f,-.7f,1.5f},V{1.1f,-1.5f,span}}) {
        V hook{1.1f,-1.5f,span},from{.4f,-.7f,1.5f},to{-.25f,.25f,1.25f};
        Strip points{};
        auto at=[&](int i)->V&{return points[reverse?16-i:i];};
        for(int i=0;i<=16;++i) {
            float u=i/16.f;
            at(i)=glm::mix(from,hook,u)-root+V{0,sag*u*(1-u),0};
        }
        auto original=points;
        assert(align(points,hook,to));
        assert(near(at(0),to-root) && at(16)==original[reverse?0:16]);
        for(int i=1;i<16;++i) {
            float u=i/16.f;
            assert(near(at(i),glm::mix(to,hook,u)-root+V{0,sag*u*(1-u),0}));
        }
        // Physics Pro sees the untouched native strip first. Its matching
        // test would reject the edited tip at distances over 1.8 blocks.
        points=original;
        auto delta=points.front()-points.back();
        bool flip=squared(hook+delta)<squared(hook-delta);
        auto measured=flip?-delta:delta;
        assert(squared(hook-measured)<3.24f && squared(hook)>1.f);
        auto hand=flip?points.front():points.back();
        for (int i=1;i<16;++i) {
            auto d=points[i]-points.back()-delta*(1.f-i/16.f);
            assert(d.x*d.x+d.z*d.z<.0001f && std::abs(d.y)<32.f);
        }
        for (int i=1;i<16;++i) {
            float u=i/16.f;
            points[flip?i:16-i]=hand+measured*u+V{.15f,-.34f,.08f}*u*(1-u);
        }
        V farTip=to+V{0,0,2};
        assert(squared(farTip)>3.24f);
        assert(align(points,hook,farTip,true));
        assert(near(at(0),farTip-root) && at(16)==original[reverse?0:16]);
        for(int i=1;i<16;++i) {
            float u=i/16.f;
            assert(near(at(i),glm::mix(farTip,hook,u)-root+V{.15f,-.34f,.08f}*u*(1-u)));
        }
        ++curves;
    }
    std::cout<<"PASS "<<curves<<" orientation, origin, span, sag and rope chaining checks, bobber unchanged\n";
    Strip points{};
    for(int i=0;i<=16;++i) points[i]={0,0,float(i)};
    auto before=points;
    assert(!align(std::span<V>(points).first(16),{0,0,16},{1,2,3}) && points==before);
    for(V bad:{V{0},V{12,3,16},V{0,0,132},V{NAN,0,16}})
        assert(!align(points,bad,{.5f,1,0}) && points==before);
    assert(!align(points,{0,0,16},{0,NAN,0}) && points==before);
    points[8].x=.25f;before=points;
    assert(!align(points,{0,0,16},{.5f,1,0}) && points==before);
    points[8].x=35;before=points;
    assert(!align(points,{0,0,16},{.5f,1,0},true) && points==before);
    std::cout<<"PASS unmatched strips, invalid endpoints, foreign geometry and distances\n";
    V hand{-.7f,.6f,2.25f},bobber{4,-1,10};
    assert(!missing(true,false,hand,bobber,false));
    assert(!missing(false,true,hand,bobber,false));
    assert(!missing(false,false,{},bobber,false));
    assert(!missing(false,false,hand,hand,false));
    assert(!missing(false,false,hand,V{NAN,1,1},false));
    assert(!missing(false,false,V{INFINITY,0,0},bobber,true));
    assert(!missing(false,false,hand,V{0,0,129},true));
    int restored{};
    for(bool simulated:{false,true}) for(float distance:{.2f,1.2f,2.3f,8.f}) {
        V target=glm::normalize(hand)*distance;
        for(V end:{V{0,-.3f,.13f},V{0,0,3},V{40,-25,1},V{-3,8,9},bobber}) {
            auto generated=missing(false,false,target,end,simulated);
            assert(generated && generated->back()==end);
            auto& strip=*generated;
            auto start=strip.front();
            if(simulated) assert(glm::length(start)<1.0001f);
            else assert(near(start,target));
            for(int i=1;i<16;++i) {
                float u=i/16.f;
                auto residual=strip[i]-glm::mix(start,end,u);
                assert(near(residual,{0,-.5f*std::abs(end.y-start.y)*u*(1.f-u),0}));
                if(simulated) strip[i]+=V{.24f,-.45f,.37f}*u*(1.f-u);
            }
            auto incoming=strip;
            assert(pin(strip,target));
            assert(near(strip.front(),target) && strip.back()==end);
            for(int i=1;i<16;++i) {
                float u=i/16.f;
                assert(near(strip[i]-glm::mix(target,end,u),incoming[i]-glm::mix(start,end,u)));
            }
            ++restored;
        }
    }
    std::cout<<"PASS "<<restored<<" missing-line restorations, native draw veto, exact bobber and rope offsets\n";
}
