#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "CreatureMotion.h"
#include "HeldPoseIntegrity.h"
#include "ItemVariants.h"
#include <cstdio>
#include <set>
#define CHECK(t) do { if (!(t)) {std::fprintf(stderr,"FAIL at %d: %s\n",__LINE__,#t);return 1;} } while(false)
using namespace punchy::models;
using namespace punchy::models::creature;

int main(int argc,char** argv) {
    for (auto id:{"minecraft:bucket","minecraft:water_bucket","minecraft:sulfur_cube_bucket",
                  "minecraft:powder_snow_bucket","minecraft:milk_bucket","addon:cod_bucket",
                  "minecraft:pufferfish","minecraft:fishing_rod","minecraft:axolotl_bucket_extra"})
        CHECK(handFor(id,true,true)==Hand::None);
    CHECK(handFor("minecraft:cod_bucket",false,false)==Hand::Left);
    Frame first,second;
    CHECK(first.sample(3,1,.1f,6.,179,0,true).roll==0);
    auto tilt=first.sample(3,1,.2f,6.01,-177,-1,false);
    CHECK(tilt.roll<0.f && tilt.roll>-.02f && tilt.lift>0);
    auto duplicate=first.sample(3,1,.2f,6.012,20,0,true);
    CHECK(duplicate.roll==tilt.roll && duplicate.lift==tilt.lift);
    CHECK(second.sample(3,1,.2f,6.01,-177,0,true).lift==0);
    CHECK(first.sample(6,1,.2f,6.01,0,0,true).lift==0);
    CHECK(first.sample(6,2,.2f,6.02,120,-1,false).lift>0);
    CHECK(first.sample(6,1,.2f,6.03,120,0,true).lift==0);
    Display identity{1,0,0,0,1,0,0,0,1,0,0,0};
    Pose motion{.23f,.17f};
    auto texture=layers[0].texture;
    CHECK(!layerMotion(Hand::None,texture,identity,motion));
    CHECK(!layerMotion(Hand::FirstRight,texture,{},motion));
    CHECK(!layerMotion(Hand::Left,texture,identity,{}));
    CHECK(!layerMotion(Hand::Left,"textures/punchy/items/other",identity,motion));
    for (auto hand:{Hand::Left,Hand::FirstRight}) {
        auto mat=layerMotion(hand,texture,identity,motion);
        CHECK(mat);
        auto point=(*mat)*glm::vec4(1,0,0,1);
        CHECK(std::abs(point.x-std::cos(motion.roll))<1.e-6f);
        CHECK(std::abs(point.y-motion.lift-(hand==Hand::Left?-1.f:1.f)*std::sin(motion.roll))<1.e-6f);
    }
    if (argc>1) {
        auto dir=std::filesystem::path(argv[1]);
        for (auto hand:{Hand::FirstRight,Hand::Left,Hand::ThirdRight}) {
            auto path=hand==Hand::Left ? "held_third_left.bin" : hand==Hand::ThirdRight ? "held_third_right.bin" : "held.bin";
            auto bank=read(dir/path,matchesBank);
            std::set<std::string_view> moved;
            int count=0;
            for (auto id:{"minecraft:axolotl_bucket","minecraft:cod_bucket","minecraft:pufferfish_bucket",
                          "minecraft:salmon_bucket","minecraft:tadpole_bucket","minecraft:tropical_fish_bucket"}) {
                CHECK(handFor(id,hand!=Hand::Left,hand!=Hand::FirstRight)==hand);
                for (int v=0;v<(std::string_view(id)=="minecraft:axolotl_bucket"?5:1);++v) {
                    VariantState state;
                    state.axolotlVariant=v;
                    auto key=variantKey(id,state);
                    auto const& entry=bank.at(key.empty()?id:key);
                    int dynamic=0;
                    for (auto const& b:entry) {
                        auto mat=layerMotion(hand,b.texture,entry.front().display,motion);
                        if (!mat) continue;
                        ++dynamic;
                        moved.insert(b.texture);
                        auto q=move(b.quads.front(),*mat);
                        CHECK(q[0].u==b.quads.front()[0].u && q[0].v==b.quads.front()[0].v);
                        CHECK(q[0].x!=b.quads.front()[0].x || q[0].y!=b.quads.front()[0].y || q[0].z!=b.quads.front()[0].z);
                    }
                    CHECK(dynamic==1 && entry.size()>=3);
                    ++count;
                }
            }
            CHECK(moved.size()==10 && count==10);
            std::printf("PASS %s, ten moving creatures, fixed water and shells\n",path);
        }
    }
    if (argc>2) {
        std::ifstream trace(argv[2]);
        int index,ground,frames=0;
        float dt,yaw,vy,roll,lift,landing,worst=0;
        Motion state;
        while (trace>>index>>dt>>yaw>>vy>>ground>>roll>>lift>>landing) {
            if (!index) state={};
            Pose pose=state.step(yaw,vy,ground!=0,dt);
            worst=std::max({worst,std::abs(pose.roll-roll),std::abs(pose.lift-lift),std::abs(state.landing-landing)});
            CHECK(worst<1.e-5f);
            ++frames;
        }
        CHECK(frames && trace.eof());
        std::printf("PASS %d Java frames, max error %.9g\n",frames,worst);
    }
    std::puts("PASS creature motion");
}
