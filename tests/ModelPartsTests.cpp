#include "ModelParts.h"
#include "FishingLine.h"
#include <cmath>
#include <iostream>
#include <fstream>
#include <nlohmann/json.hpp>
using namespace punchy;
using namespace punchy::parts;
#define CHECK(expr) do{if(!(expr)){std::cerr<<"FAIL line "<<__LINE__<<" "<<#expr<<"\n";return 1;}}while(false)
int main(int argc,char**argv)try{
    CHECK(argc==2||argc==4);
    auto lib=std::make_shared<Library const>(read(argv[1]));
    CHECK(lib->items.size()==47&&lib->bones==110&&lib->dynamic==63);
    auto banks=models::read(std::filesystem::path(argv[1])/"held.bin");
    std::cout<<"PASS 47 profiles, 110 bones, 63 pendulums\n";
    Cache cache;
    Input f{};f.actor=1;f.tick=0;f.partial=.5f;f.dt=1.f/60;
    std::size_t quads{},changed{};
    float maxDelta{},bindDelta{};
    nlohmann::json oracle;
    if(argc==4) { std::ifstream in(argv[2]);in>>oracle; }
    for(auto const&[key,p]:lib->items){
        CHECK(banks.contains(key));
        for(bool left:{false,true}) {
            ++f.actor;f.active=false;
            auto m=cache.sample(lib,key,f,left,Mat{1});
            CHECK(m && m->size()==p.bones.size());
            auto before=*m;
            std::size_t index{};
            for(auto const& b:p.bones){
                auto const& q=m->at(index).quads;
                CHECK(b.model.size()==1&&q.size()==b.model.front().quads.size());
                if(!left)quads+=q.size();
                if(!oracle.empty()){
                    nlohmann::json const* node{};
                    for(auto const& item:oracle.at(key)){
                        auto const& mtx=item.at("matrix");
                        if(q.size()!=item.at("quads").size())continue;
                        Mat expected{1};
                        for(int i=0;i<16;++i)expected[i/4][i%4]=mtx.at(i).get<float>();
                        float d=0;
                        for(int i=0;i<4;i++)d+=glm::length(expected[i]-b.world[i]);
                        if(d<1.e-4f){node=&item;bindDelta=std::max(bindDelta,d);break;}
                    }
                    CHECK(node);
                    auto const& qs=node->at("quads");
                    for(size_t j=0;j<q.size();++j)for(int v=0;v<4;++v){
                        auto const& ref=qs.at(j);
                        auto raw=glm::vec4{ref.at(5*v).get<float>(),ref.at(5*v+1).get<float>(),ref.at(5*v+2).get<float>(),1};
                        auto target=p.display[left]*b.world*raw;
                        auto const& got=q[j][left?3-v:v];
                        float d=glm::length(glm::vec3(target)-glm::vec3(got.x,got.y,got.z));
                        maxDelta=std::max(maxDelta,d);
                        if(d>.0001f){std::cerr<<key<<" "<<index<<" "<<j<<" "<<v<<" delta="<<d<<"\n";return 1;}
                        CHECK(std::abs(got.u-ref.at(5*v+3).get<float>())<.00001f&&std::abs(got.v-ref.at(5*v+4).get<float>())<.00001f);
                    }
                }
                ++index;
            }
            if(key==fishing::castModel&&!left){
                auto tip=fishing::modelTip(*m),stock=fishing::modelTip(banks.at(key));
                CHECK(tip&&stock);
                std::cout<<"cast tip against prior J3DS rod: "<<glm::length(*tip-*stock)<<" model pixels\n";
            }
            f.active=true;f.deltaPitch=2;f.deltaYaw=3;f.pitch=35;
            m=cache.sample(lib,key,f,left,Mat{1});
            CHECK(m);
            bool moved=false;
            for(size_t i=0;i<m->size();i++) {
                auto const& a=m->at(i).quads;
                auto const& b=before.at(i).quads;
                bool local=false;
                for(size_t q=0;q<a.size();q++)for(int v=0;v<4;v++){
                    float delta=glm::length(glm::vec3(a[q][v].x-b[q][v].x,a[q][v].y-b[q][v].y,a[q][v].z-b[q][v].z));
                    CHECK(std::isfinite(delta));
                    local|=delta>.00001f;
                }
                if(i==0)CHECK(!local);
                moved|=local;
            }
            if(moved)++changed;
            CHECK(moved==(key!=fishing::castModel));
        }
    }
    CHECK(quads==4382&&changed==92);
    std::cout<<"PASS 4382 quads per hand, 92 dynamic hand/profile pairs with stationary roots, cast line static. Max position "<<maxDelta<<" bind "<<bindDelta<<"\n";
    if(argc==4){
        std::ifstream fixture(argv[3]);
        int n=0,index;
        Swing swing;
        float peak=0;
        while(fixture>>index){
            if(!index)swing={};
            Settings q{};float x,z;
            Input t{};
            fixture>>q.up>>q.down>>q.force>>q.speed>>q.camera>>q.gravity>>q.motion>>
                t.dt>>t.deltaYaw>>t.deltaPitch>>t.pitch>>t.walkSpeed>>t.walkPhase>>t.vertical>>t.grounded>>
                t.lateral>>t.forward>>t.jump>>t.impact>>t.shield>>t.action[0]>>t.kick[0]>>x>>z;
            CHECK(fixture);
            t.partial=1;t.active=true;t.serial=n+1;q.full=true;
            auto got=swing.sample(q,t,false);
            auto err=std::max(std::abs(got.x-x),std::abs(got.z-z));peak=std::max(peak,err);
            if(err>.0001f){std::cerr<<"frame "<<n<<" actual "<<got.x<<","<<got.z<<" expected "<<x<<","<<z<<"\n";return 1;}
            auto repeat=swing.sample(q,t,false);
            CHECK(got.x==repeat.x&&got.z==repeat.z);
            q.full=false;CHECK(swing.sample(q,t,false).z==0);
            ++n;
        }
        CHECK(n==5040);
        std::cout<<"PASS "<<n<<" supplied 3.2d pendulum samples, maximum degree error "<<peak<<"\n";
    }
    return 0;
} catch(std::exception const&e){std::cerr<<e.what()<<"\n";return 1;}
