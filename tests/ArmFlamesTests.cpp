#include "ArmFlames.h"
#include "Traversal.h"
#include <cstdio>
#include <cstdlib>

namespace {
using namespace punchy;
void check(bool ok,char const* label) {
    if (!ok) { std::fprintf(stderr,"FAIL %s\n",label); std::exit(1); }
}
bool close(float a,float b) {return std::abs(a-b)<.00003f;}
bool same(glm::mat4 a,glm::mat4 b) {
    for (int i=0;i<4;++i) if (!(glm::length(a[i]-b[i])<.0001f)) return false;
    return true;
}
void config() {
    settings::Config c;
    for(unsigned flags=0;flags<64;++flags) {
        c.enableMod=(flags&1)!=0;
        c.showArms=(flags&2)!=0;
        c.disableEnhancedFireArmEffects=(flags&4)!=0;
        c.items3D=(flags&8)!=0;
        c.enableBurn=(flags&16)!=0;
        c.disableArmPhysics=(flags&32)!=0;
        for (auto owner:{Owner::Standalone,Owner::Build,Owner::Idle,Owner::Combat,Owner::Legacy,Owner::Moves}) {
            bool owns=owner==Owner::Standalone || owner==Owner::Build || owner==Owner::Idle;
            check(flames::enabled(c,owner)==(owns && (flags&7)==3),"global, arm, fire and hand ownership gates");
        }
    }
    for (bool main:{false,true}) for (bool off:{false,true}) for(float brace:{0.f,.5f,1.f}) {
        flames::Draw d{nullptr,main,off};
        check(d.visible(false,brace)==main && d.visible(true,brace)==(off && brace==1),"independent visible sleeves");
    }
}
void mesh() {
    auto& m=flames::model();
    check(&m==&flames::model() && m.size()==2 && m[0].quads.size()==40 && m[1].quads.size()==20,"two static flame batches");
    check(m[0].texture=="textures/blocks/fire_0" && m[1].texture=="textures/blocks/fire_1","native textures");
    for (unsigned tile=0;tile<2;++tile) {
        check(m[tile].flags==models::Batch::Emissive && m[tile].frames.period()==32,"full-bright cutouts");
        for (int t=0;t<128;++t) {
            auto uv=m[tile].frames.at(t);
            check(close(uv.y,((t+(tile?0:16))%32)/32.f) && close(uv.height,1.f/32) && uv.width==1.f,"Java fire timing");
        }
    }
    // Independent quarter-turn matrix expansion of the 26.4 flame submits.
    for (int emitter=0;emitter<20;++emitter) {
        int side=emitter%5;
        bool centre=side==4;
        constexpr float cosines[]={1,0,-1,0,1},sines[]={0,1,0,-1,0};
        float c=cosines[side],s=sines[side];
        float unit=centre?.252f:.336f;
        float ox=.004f+(centre?0:.06f*c),oy=.54f-.2f*(emitter/5),oz=.2f+(centre?-.02f:.06f*s);
        for (int layer=0;layer<3;++layer) {
            auto& q=layer==1 ? m[1].quads[emitter] : m[0].quads[2*emitter+layer/2];
            for(int j=0;j<4;++j) {
                auto v=q[j];
                bool positive=j==1 || j==2;
                float x=(positive?.5f:-.5f)*unit*(layer==0?1.f:layer==1?.9f:.81f);
                float y=(layer*.45f+(j<2?0:1.4f))*unit;
                float z=((centre?.28f:.30f)-layer*.03f)*unit;
                check(close(v.x,16*(ox+c*x+s*z)) && close(v.y,16*(oy-s*x+c*z)) &&
                      close(v.z,16*(oz-y)),"Java position, orientation and winding");
                check(v.u==float(positive!=(layer==2)) && v.v==float(j<2),"fire UV alternation");
            }
        }
    }
}
void motion(clips::Bank const& bank) {
    for (auto id:{"swiming","swiming_above","climb","wake_up","put_out_fire","oar_row","oar_row_back",
                  "use_trident_throw_loyalty","newhorse_riding_loop","dry_out_right"}) {
        auto const& clip=bank.clips.at(id);
        for (int i=0;i<=40;++i) {
            float sec=clip.length*i/40;
            auto camera=glm::rotate(cameraOrigin(),i*.07f,glm::vec3{0,1,0});
            auto right=Traversal::at(clip,sec,false).arm;
            auto left=Traversal::at(clip,sec,true).arm;
            right=glm::scale(right,glm::vec3{.8f});
            left=glm::scale(left,glm::vec3{1.2f});
            auto pose=travelSleeve(right,left);
            auto player=camera*right*armModelFrame();
            auto arm=[&](bool side){return flames::shoulder(player,side,pose.turn,pose.shift,pose.scale);};
            check(same(arm(false),camera*right*armFrame()),"right arm follows final player transform");
            check(same(arm(true),camera*left*armFrame(true)),"moving support follows independently edited shoulder");
        }
    }
}
}
int main(int argc,char** argv) {
    if(argc!=2) return 2;
    config();
    mesh();
    motion(punchy::clips::Bank::read(argv[1]));
    std::puts("PASS arm flames, two stock strips, 240 vertices, 410 paired poses and 384 setting combinations");
}
