#include "PaddlePose.h"
#include "PaddleBinding.h"
#include "PaddleFrame.h"
#include <glm/gtc/matrix_transform.hpp>
#include <algorithm>
#include <cassert>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <set>
#include <sstream>

using namespace punchy;
using namespace punchy::paddles;
using glm::mat4;
using glm::vec3;
using glm::vec4;
static int refs{},points{};
static float worst{},error{};
static void close(vec4 a,vec4 b,float tolerance=1.e-5f) {
    float e=glm::length(a-b);
    if(!(e<tolerance))std::abort();
    error=std::max(error,e);
}
static void java(std::istream& in) {
    int tick{},partial{},side{};
    while(in>>tick>>partial>>side) {
        mat4 m{1.f};
        for(int i=0;i<4;++i)for(int j=0;j<4;++j){
            if(!(in>>m[i][j]))std::abort();
        }
        auto native=placement(side==0);
        for(int c=0;c<4;++c)close(m[c],native[c],1.e-6f);
        close(m*grip,{0,8,0,1});
        close(m*vec4{0,1,-2.25f,1},{side==0 ? 1.f:-1.f,8,0,1});
        ++refs;
    }
}
static glm::vec2 ndc(vec4 p) {return glm::vec2(p.x,p.y)/p.w;}
static void projections(bool left,vec3 palm,int tick) {
    for(auto aspect:{1.33f,1.78f,2.47f})for(auto angle:{45.f,66.f,80.f,100.f}){
        auto view=glm::rotate(mat4{1.f},tick*.082f,vec3{0,1,0});
        view=glm::translate(view,{.07f,-.05f,-.12f});
        auto lens=glm::perspective(glm::radians(angle),aspect,.05f,500.f);
        auto armLens=glm::perspective(glm::radians(66.f),aspect,.02f,18.f);
        armLens[2][0]=.07f;
        lens[2][1]=-.03f;
        // Exercise varied camera orientations. The palm was measured in QA293,
        // the basis below is deliberately synthetic until QA297 records one.
        auto frame=glm::translate(mat4{1.f},vec3{-palm.x,palm.y,-palm.z});
        frame=glm::rotate(frame,.3f*std::sin(tick*.19f),{0,0,1});
        frame=glm::scale(frame,{1.f/16,-1.f/16,-1.f/16});
        frame=glm::translate(frame,{left?-1.f:1.f,-8,0});
        Arms arms;
        arms.source={11,13,0,tick,.125f};
        arms.lens=armLens;
        arms.eye[left]=frame;
        arms.visible[left]=true;
        auto w=arms.world(left,arms.source,view,lens);
        assert(w && !arms.world(!left,arms.source,view,lens));
        auto m=arms.local(left);
        assert(m);
        for(auto p:{grip,vec4{0,1,-2.25f,1},vec4{0,1,-5,1},vec4{-.5f,0,11.5f,1}}){
            auto h=armLens*(*m)*p;
            if(h.w<=.1f)continue;
            auto v=lens*view*(*w)*p;
            float px=glm::length((ndc(h)-ndc(v))*glm::vec2{861.f,348.f});
            assert(px<.05f);
            ++points;
            worst=std::max(worst,px);
        }
        assert(!arms.world(left,{11,14,0,tick,.125f},view,lens));
        assert(!arms.world(left,{11,13,1,tick,.125f},view,lens));
        assert(!arms.world(left,{12,13,0,tick,.125f},view,lens));
        assert(!arms.world(left,{11,13,0,tick+1,.125f},view,lens));
        assert(!arms.world(left,{11,13,0,tick,.25f},view,lens));
        assert(!arms.world(left,arms.source,mat4{0},lens));
        assert(!arms.world(left,arms.source,view,mat4{1}));
        auto invalid=lens;
        invalid[2][3]=0;
        assert(!arms.world(left,arms.source,view,invalid));
        invalid=lens;
        invalid[1][2]=std::numeric_limits<float>::quiet_NaN();
        assert(!arms.world(left,arms.source,view,invalid));
        arms.eye[left][3].z=1;
        assert(!arms.world(left,arms.source,view,lens));
        arms.eye[left]=mat4{0};
        assert(!arms.world(left,arms.source,view,lens));
    }
}

static void routing(clips::Bank const& bank) {
    for(int mask=0;mask<16;++mask) {
        RidePlayback::Input q{RidePlayback::Kind::Boat,17};
        q.mainItem=(mask&1);q.offItem=(mask&2);q.mainBusy=(mask&4);q.offBusy=(mask&8);
        Selection key{2,3,4,q.mainItem ? 1:-1};
        int off=q.offItem?2:-1;
        paddles::Frame cache;
        RidePlayback live;
        auto owner=Owner::Build;
        for(int t=0;t<68;++t) {
            q.forward=(t>=2 && t<15) ? 1.f:0.f;
            Identity id{2,17,3,t,.25f};
            auto expect=live.update(&bank,key,t,id.alpha,q);
            auto p=cache.predict(bank,key,off,owner,id,q);
            auto p2=cache.predict(bank,key,off,owner,id,q);
            assert(p.visible[0]==p2.visible[0] && p.visible[1]==p2.visible[1]);
            assert(!p.visible[0] || (expect.animateMain && !q.mainItem && !q.mainBusy));
            assert(!p.visible[1] || (expect.animateOff && !q.offBusy && (!q.offItem || expect.stowOff)));
            Arms recorded;
            recorded.source=id;
            recorded.visible[0]=expect.animateMain;
            recorded.visible[1]=expect.animateOff && expect.offDrop==0;
            for(bool left:{false,true})recorded.eye[left]=(left?expect.off.arm:expect.main.arm)*armFrame(left);
            bool any=recorded.visible[0] || recorded.visible[1];
            assert(cache.remember(bank,key,off,owner,recorded,live,q)==any);
            auto deny=[](Arms const& denied) {assert(!denied.visible[0] && !denied.visible[1]);};
            auto changed=key;changed.item++;
            deny(cache.predict(bank,changed,off,owner,id,q));
            deny(cache.predict(bank,key,off+1,owner,id,q));
            auto wrong=q;wrong.disableRowing();
            deny(cache.predict(bank,key,off,owner,id,wrong));
            for(auto o:{Owner::Moves,Owner::Legacy,Owner::Combat,Owner::Idle})
                deny(cache.predict(bank,key,off,o,id,q));
            for(auto i:{Identity{3,17,3,t,.25f},Identity{2,13,3,t,.25f},Identity{2,17,4,t,.25f},
                        Identity{2,17,3,t+3,.25f},Identity{2,17,3,t,.24f}})
                deny(cache.predict(bank,key,off,owner,i,q));
            auto dual=q;dual.claim(true,true);
            deny(cache.predict(bank,key,off,owner,id,dual));
        }
    }
    std::cout<<"PASS 1088 paired frames including offhand stow, provider changes and stale poses\n";
}

static void binding(){
    auto view=glm::rotate(mat4{1},.42f,{1,0,0});
    auto world=glm::perspective(glm::radians(66.f),2.47f,.025f,512.f);
    auto hand=glm::perspective(glm::radians(70.f),2.47f,.025f,512.f);
    int cases=0;
    for(int count:{2,7,10})for(bool left:{true,false}){
        int slot=count==2 ? (left?0:1) : (left?5:6);
        auto p=vec3{3,-5,left?9.f:-9.f};
        assert(stockShape(count,left,p,slot,2));
        assert(!stockShape(count,!left,p,slot,2));
        assert(!stockShape(count,left,p,slot,1));
        assert(!stockShape(count,left,p,slot+1,2));
        assert(!stockShape(count,left,p+vec3(1,0,0),slot,2));
    }
    assert(stockBatch(true,2,96) && !stockBatch(false,2,96));
    assert(!stockBatch(true,8,192) && !stockBatch(true,2,192));
    assert(stockBatch(false,7,216) && stockBatch(true,10,288));
    assert(!stockBatch(false,10,288) && !stockBatch(true,7,216) && !stockBatch(false,7,240));
    for(int yaw=-180;yaw<=180;yaw+=5){
        auto base=vec3{0,-1.02f,0};
        auto hull=HullFrame::from(base,float(yaw),1.4f,.455f,view,hand,world);
        assert(hull && !HullFrame::from(base,float(yaw),1.4f,.455f,view,mat4{1},world));
        auto parent=glm::rotate(glm::translate(mat4{1},base),glm::radians(float(-yaw)),{0,1,0});
        parent=glm::scale(parent,{1,-1,-1});
        mat4 pose[2];
        for(bool left:{false,true}){
            auto p=glm::translate(mat4{1},{left?-.35f:.35f,-.45f,-.55f});
            auto raw=glm::scale(p,vec3{1.f/16})*placement(left);
            auto clipped=hull->adjust(raw);
            close(raw*grip,clipped*grip);
            pose[left]=hull->eyeToWorld*clipped;
        }
        for(int count:{2,7,10})for(int mask=0;mask<4;++mask){
            const int first=count==2?0:5;
            std::vector<mat4> bones(count,mat4{1});
            for(bool left:{false,true})bones[first+!left]=glm::scale(glm::translate(mat4{1},vec3{3,-5,left?9.f:-9.f}/16.f),vec3{1.f/16});
            bool take[]{bool(mask&1),bool(mask&2)};
            auto old=bones;
            try{
                BoneScope scope(bones);
                assert(scope.bind(parent,pose,take)==(mask!=0));
                for(int i=0;i<count;++i)if((i==first && take[1]) || (i==first+1 && take[0])){
                    auto q=parent*bones[i];
                    for(int j=0;j<4;++j)close(q[j],pose[i==first][j]);
                }else assert(bones[i]==old[i]);
                ++cases;
                throw 1;
            }catch(int){}
            assert(bones==old);
            BoneScope denied(bones);
            assert(!denied.bind(mat4{0},pose,take));
            bones[first]=mat4{1};
            assert(!denied.bind(parent,pose,take));
            assert(bones[first+1]==old[first+1]);
        }
    }
    std::cout<<"PASS "<<cases<<" hull and handedness cases, matrix restoration and rejection\n";
}

int main(int argc,char** argv){
    if(argc<2 || argc>3)return 2;
    {
        const vec3 target{8.562352f,24.053263f,19.438656f};
        auto native=glm::translate(mat4{1},target+vec3{0,.296829f,0});
        std::vector<mat4> arm{native,native};
        {
            SupportHeight height{arm};
            assert(height.align(target));
            for(auto const& m:arm)close(m[3],vec4(target,1));
            assert(!height.align(target));
        }
        assert(arm[0]==native && arm[1]==native);
        SupportHeight other{arm};
        assert(!other.align(target+vec3{1,0,0}));
        assert(!other.align(target-vec3{0,2,0}));
        arm[1][3].y+=.1f;
        assert(!other.align(target) && arm[0]==native);
        arm.pop_back();
        assert(!other.align(target));
    }
    routing(clips::Bank::read(argv[1]));
    binding();
    // An optional local dump of the Java placement matrices exercises both
    // sides without requiring that archive for normal native test runs.
    if(argc==3){ std::ifstream input(argv[2]);java(input);assert(refs==1200); }
    for(bool left:{false,true}) {
        auto m=placement(left);
        close(m*grip,{0,8,0,1});
        close(m*vec4{0,1,-2.25f,1},{left ? 1.f:-1.f,8,0,1});
        for(int t=0;t<60;++t)projections(left,{left?.56f:-.56f,-.42f,.71f},t);
    }
    std::cout<<"PASS "<<points<<" projected grips and blade positions. Worst error "<<worst<<"px\n";
}
