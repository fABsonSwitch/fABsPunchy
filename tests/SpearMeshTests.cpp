#include "AttachableMesh.h"
#include "ThirdPerson.h"
#include <cassert>
#include <fstream>
#include <iostream>
using namespace punchy;
using namespace punchy::attachable;
using glm::vec3;
using glm::vec4;
using glm::mat4;

// No game data is required. An optional directory may supply 32x32 raw
// alpha planes named after the in-hand textures, e.g. wood_spear.alpha.
int main(int argc,char** argv) {
    if (argc>2) return 2;
    size_t total=0,walls=0;
    for(auto asset:spears) {
        assert(third::spear(asset.id));
        SpearAlpha bytes{};
        if (argc==2) {
            auto stem=std::filesystem::path(asset.texture).filename();
            std::ifstream file(std::filesystem::path(argv[1])/(stem.string()+".alpha"),std::ios::binary);
            if (!file.read(reinterpret_cast<char*>(bytes.data()),bytes.size()) || file.peek()!=EOF) return 2;
        } else {
            // Boundaries, connected runs, a hole, and the alpha threshold.
            for (int i=0;i<32;++i) bytes[i*33]=255;
            for (int y=5;y<=9;++y)
                for (int x=19;x<=23;++x)
                    if (x!=21 || y!=7) bytes[y*32+x]=128;
            bytes[31]=127;
            bytes[31*32]=128;
        }
        std::array<unsigned char,4096> rgba{};
        for(int i=0;i<1024;++i) rgba[4*i+3]=static_cast<unsigned char>(bytes[i]);
        assert(!spearAlpha(64,32,rgba));
        assert(!spearAlpha(32,32,std::span{rgba}.first(1024)));
        auto mask=spearAlpha(32,32,rgba);
        assert(mask && *mask==bytes);
        auto model=spearMesh(asset,*mask);
        assert(model.size()==1 && model[0].texture==asset.texture);
        auto& mesh=model[0].quads;
        // Expected center and tip after the right-hand display and grip.
        auto display=spearDisplay();
        auto origin=vec3{display*vec4{0,0,0,1}};
        auto tip=vec3{display*vec4{-8,8,0,1}};
        assert(glm::length(origin-vec3{-.64f,1.52f,1.68f})<1.e-5f);
        assert(glm::length(tip-vec3{-.64f,20.753305f,1.68f})<1.e-5f);
        auto inv=glm::inverse(display);
        int occupied[32][32][6]{};
        for(auto const& quad:mesh){
            vec3 raw[4]{};
            for(int n=0;n<4;++n){
                auto const& p=quad[n];
                assert(p.u>=0 && p.u<=1 && p.v>=0 && p.v<=1);
                raw[n]=vec3{inv*vec4{p.x,p.y,p.z,1}};
                ++total;
            }
            auto normal=glm::normalize(glm::cross(raw[1]-raw[0],raw[2]-raw[0]));
            if(std::abs(normal.z)>.99f) {
                int side=normal.z>0?0:1;
                float lo=32,hi=0,row=32;
                for(int i=0;i<4;++i) {
                    auto p=raw[i];
                    assert(std::abs(p.z-(side?-.49f:.49f))<.00001f);
                    assert(std::abs(quad[i].u-(p.x+8)/16)<.00001f);
                    assert(std::abs(quad[i].v-(8-p.y)/16)<.00001f);
                    lo=std::min(lo,(p.x+8)*2);hi=std::max(hi,(p.x+8)*2);
                    row=std::min(row,(8-p.y)*2);
                }
                for(int i=int(std::round(lo));i<std::round(hi);++i) ++occupied[int(std::round(row))][i][side];
            } else {
                ++walls;
                int x=int(quad[0].u*32),y=int(quad[0].v*32);
                auto center=(raw[0]+raw[1]+raw[2]+raw[3])*.25f;
                for (auto& uv:quad)
                    assert(uv.u==quad[0].u && uv.v==quad[0].v);
                int face=normal.x<-.99f?2:normal.x>.99f?3:normal.y>.99f?4:5;
                auto expected=vec3{.5f*x-7.75f,7.75f-.5f*y,0}+normal*.25f;
                assert(glm::length(expected-center)<.00001f);
                ++occupied[y][x][face];
            }
        }
        auto visible=[&](int x,int y){return x>=0&&x<32&&y>=0&&y<32&&(*mask)[y*32+x]>=128;};
        for(int y=0;y<32;++y)for(int x=0;x<32;++x){
            int cover=visible(x,y);
            auto& found=occupied[y][x];
            assert(found[0]==cover && found[1]==cover);
            assert(found[2]==int(cover&&!visible(x-1,y)));
            assert(found[3]==int(cover&&!visible(x+1,y)));
            assert(found[4]==int(cover&&!visible(x,y-1)));
            assert(found[5]==int(cover&&!visible(x,y+1)));
        }
    }
    bool empty=false;
    try { (void)spearMesh(spears[0],{}); } catch(std::runtime_error const&) {empty=true;}
    assert(empty);
    std::cout<<"Passed seven spear cutouts, 7168 texels, "<<walls<<" exposed walls, "<<total<<" vertices\n";
}
