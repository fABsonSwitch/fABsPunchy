#include "LanternMotion.h"
#include "Offhand.h"
#include <cassert>
#include <cmath>
#include <cstdio>
#include <set>

using namespace punchy;

// Better Lanterns 1.4.1 has six faces on the horizontal chain bar
// (element 20) and four on the window (element 9).
static glm::vec4 centre(models::Batch const& layer, size_t first, size_t count) {
    glm::vec3 p{};
    for (size_t i=first; i<first+count; ++i)
        for (auto const& v:layer.quads.at(i)) p += glm::vec3{v.x,v.y,v.z};
    return {p/float(count*4),1.f};
}

int main(int argc,char** argv) {
    if (argc!=2) return 2;
    std::filesystem::path root(argv[1]);
    auto dir = root/"config";
    auto main = models::read(dir/"lanterns.bin");
    auto right = models::read(dir/"lanterns_third_right.bin");
    auto left = models::read(dir/"lanterns_third_left.bin");
    offhand::LanternArms arms;
    auto profiles = offhand::read(dir/"lanterns_offhand.bin",left,&arms);
    bool punched=std::abs(arms[0].scale-.755f)<1.e-6f;
    assert(main.size()==10 && right.size()==10 && left.size()==10 && profiles.size()==10);
    std::set<std::string> textures;
    unsigned cases{};
    float worst{};
    float top=1,bottom=0;
    for (auto const& [id,model] : main) {
        assert(third::lantern(id));
        for (auto const& bank : {&main,&right,&left}) {
            auto const& entry = bank->at(id);
            assert(entry.size()==1);
            auto const& layer = entry.front();
            assert(layer.quads.size()==107 && layer.frames.period()==24 && layer.flags==0);
            assert(std::filesystem::is_regular_file(root/"resource_packs/Punchy"/(layer.texture+".png")));
            textures.emplace(layer.texture);
            for (int i=0; i<48; ++i) {
                auto uv = layer.frames.at(i);
                assert(std::abs(uv.height-1.f/3)<1.e-6f && std::abs(uv.y-(i%24/8)/3.f)<1.e-6f);
            }
        }
        for (bool off : {false,true}) {
            auto const* pose=&arms[off];
            float side=off?-1.f:1.f;
            auto const& stock=LanternMotion::stock(off);
            auto offset=punched?glm::vec3{0,.27f,.100000024f}:stock.shift;
            auto rotation=punched?glm::vec3{-6.5f,-99.80545f*side,-side}:stock.rotation;
            auto pivot=punched?glm::vec3{-.039f*side,.023f,-.06f}:stock.pivot;
            assert(pose->shift==offset && pose->rotation==rotation && pose->pivot==pivot);
            assert(pose->scale==(punched?.755f:1.01f));
            auto const& layer = off ? left.at(id).front() : model.front();
            auto display = off ? profiles.at(id) : inspection::socket(false);
            auto bar = display*centre(layer,93,6);
            auto window = display*centre(layer,42,4);
            auto hook = glm::vec4{LanternMotion::hook(off,pose),1};
            // Third-person banks retain the original 70.5 degree hand display.
            auto const& third = (off ? left : right).at(id).front();
            auto original = centre(third,93,6);
            glm::vec4 expected{off ? -.024543f : .024543f,-1.124182f,.517307f,1};
            assert(glm::length(original-expected)<2.e-5f);
            for (float tuning : {0.f,.5f,1.f})
            for (float pitch : {-55.f,0.f,55.f})
            for (float roll : {-55.f,0.f,55.f}) {
                glm::mat4 arm{1},item{1};
                LanternMotion::apply(arm,item,{pitch,roll},off,tuning,pose);
                auto gap = glm::length(item*bar-arm*hook);
                assert(gap<2.e-6f);
                worst = std::max(worst,gap);
                auto down = glm::vec3(item*(window-bar));
                assert(std::abs(glm::length(down) - 7.f*.75f*pose->scale/16.f)<2.e-6f);
                if (tuning==1 && pitch==0 && roll==0) {
                    assert(std::abs(glm::normalize(down).y+(punched?.9819623f:.9893407f))<2.e-5f);
                    // Camera-space prediction only, at a 70-degree vertical FOV.
                    for(auto const& quad:layer.quads)for(auto const& v:quad) {
                        auto vertex=cameraOrigin()*item*display*glm::vec4(v.x,v.y,v.z,1);
                        assert(vertex.z>.01f);
                        float y=.5f-.5f*vertex.y/vertex.z/std::tan(glm::radians(35.f));
                        top=std::min(top,y);
                        bottom=std::max(bottom,y);
                    }
                }
                ++cases;
            }
        }
    }
    assert(textures.size()==6);
    std::printf("PASS %u lantern poses, maximum bar-to-hook gap %.9g blocks\n",cases,worst);
    std::printf("Predicted 70-degree vertical bounds %.6f to %.6f\n",top,bottom);
    if(punched)assert(top>0 && bottom<1);
}
