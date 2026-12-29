#include "ArmEffects.h"
#include "HeldModels.h"
#include "Traversal.h"
#include <cstdio>
#include <cstdlib>
#include <limits>

namespace {
using namespace punchy;
using E=ArmEffects;
using Phase=E::Equip;
constexpr Selection key{1234,0,0,1};
void check(bool ok,char const* label) {
    std::printf("%s %s\n",ok?"PASS":"FAIL",label);
    if (!ok) std::exit(1);
}
bool close(float a,float b) {return std::abs(a-b)<1.e-5f;}
bool same(glm::mat4 const& a,glm::mat4 const& b) {
    for (int i=0;i<4;++i) if (!(glm::length(a[i]-b[i])<1.e-5f)) return false;
    return true;
}
void javaFrost() {
    E e;
    E::Input q;
    q.skin=E::Skin::Wide;
    int frames{};
    for (int tick=0;tick<=140;++tick) {
        q.freeze=float(tick)/140;
        e.tick(key,tick,q);
        for (int part=0;part<=100;++part) {
            float partial=float(part)/100;
            auto pose=e.sample(key,tick,partial,false,false,Phase::None,Phase::None);
            float expected=tick>0 ? std::min(1.f,(float(tick)+partial)/140.f) : 0.f;
            float tip=(float(tick)+partial-24.f)/140.f;
            int stage=tip<=0 ? 0 : tip<.33f ? 1 : tip<.66f ? 2 : 3;
            if (!close(pose.freeze,expected) || pose.hands[0].frost!=stage || pose.hands[1].frost!=stage)
                std::exit(1);
            ++frames;
        }
    }
    check(frames==14241,"Java shivering and frost stages at all 140 ticks plus partial frames");
    q.freeze=0;
    e.tick(key,141,q);
    auto thaw=e.sample(key,141,.8f,false,false,Phase::None,Phase::None);
    check(!thaw.freeze && !thaw.hands[0].visible() && !thaw.hands[1].visible(),"thaw clears both arms");
}
void effects() {
    bool independent=true;
    for (unsigned bits=0;bits<16;++bits) {
        ArmEffectOptions options{bool(bits&1),bool(bits&2),bool(bits&4),bool(bits&8)};
        E test;
        E::Input input;
        input.skin=E::Skin::Wide;
        input.freeze=1;
        input.mud=true;
        for (int n=0;n<50;++n) {
            test.tick(key,n,input,options.mud);
            auto p=test.sample(key,n,0,true,true,Phase::None,Phase::None,options);
            if (n!=49) continue;
            independent&=(p.freeze>0)==options.shake && (p.hands[0].mud>0)==options.mud &&
                !p.hands[1].mud && (test.mud>0)==options.mud;
            for(auto const& hand:p.hands)
                independent&=(hand.frost>0)==options.frost && (hand.burn>0)==options.burn;
        }
    }
    check(independent,"16 independent shiver, frost, mud and burn settings");
    E e;
    E::Input q;
    auto at=[&](int t,float p=0.f) {
        e.tick(key,t,q);
        return e.sample(key,t,p,false,false,Phase::None,Phase::None);
    };
    check(!at(0).hands[0].visible(),"unknown skin gives no layer");
    q.skin=E::Skin::Wide;
    q.mud=true;
    check(at(1).hands[0].mud==1 && !at(1).hands[1].mud && close(e.mud,.02f),
          "mud accumulates once per tick on main arm");
    for (int t=2;t<=18;++t) at(t);
    check(at(18).hands[0].mud==2,"mud middle stage");
    for (int t=19;t<=34;++t) at(t);
    check(at(34).hands[0].mud==3,"mud upper stage");
    q.wet=true;
    check(at(35).hands[0].mud==3,"active mining takes precedence over washing");
    q.mud=false;
    check(!at(36).hands[0].mud,"water removes mud after mining");
    q.cold[1]=true;
    auto first=at(37,.5f);
    check(!first.hands[0].frost && first.hands[1].frost==1 && close(first.hands[1].alpha,.0125f),
          "cold appears on the held side at interpolated strength");
    for (int t=38;t<=96;++t) at(t);
    check(at(96).hands[1].frost==2 && close(at(96).hands[1].alpha,1),"60 cold ticks reach frost stage two");
    for (int t=97;t<=140;++t) at(t);
    check(e.cold[1]==80,"cold caps at 80");
    q.cold[1]=false;
    for (int t=141;t<=219;++t) at(t);
    auto last=at(220,.5f);
    check(last.hands[1].frost==1 && close(last.hands[1].alpha,.0125f) && !at(221).hands[1].visible(),
          "last cold tick fades through the previous value");
    q.freeze=24.f/140;
    auto chill=at(222);
    check(!chill.hands[0].frost && !same(chill.shake(),glm::mat4{1}),"shaking precedes frost tips");
    check(at(222,.5f).hands[0].frost==1,"frost appears strictly after 24 ticks");
    q.freeze=71.f/140;
    check(at(223).hands[1].frost==2,"freeze after a third of the tip interval");
    q.freeze=1;
    auto frozen=at(224);
    check(frozen.hands[0].frost==3 && frozen.hands[1].frost==3 &&
          close(glm::determinant(frozen.shake()),1),"both arms frost at full freeze with a rigid transform");
    q.freeze=std::numeric_limits<float>::quiet_NaN();
    check(!at(225).freeze,"invalid strength is ignored");
    q.mud=true;
    at(226);
    check(!e.sample({1234,2,0,1},226,0,false,false,Phase::None,Phase::None).hands[0].visible(),
          "effects cannot cross dimensions");
    q={};
    q.skin=E::Skin::Slim;
    check(!at(232).hands[0].visible(),"stale effects cleared after time gap");
    check(E::muddy("minecraft:mud") && E::muddy("minecraft:muddy_mangrove_roots") &&
          E::muddy("minecraft:packed_mud") && E::muddy("minecraft:mud_bricks") &&
          !E::muddy("minecraft:mud_brick_wall"),"four mining targets only");
    check(E::icy("minecraft:ice_crystal") && E::icy("minecraft:packed_ice_brick_slab") &&
          !E::icy("minecraft:ice") && !E::icy("minecraft:snowball") && !E::icy("mod:icicle"),
          "held frost uses the specific cold-block list");
    check(E::hot("minecraft:magma") && E::hot("minecraft:magma_block") && E::hot("minecraft:lava_bucket") &&
          E::hot("minecraft:blaze_rod") && !E::hot("minecraft:torch") && !E::hot("mod:lava_bucket"),
          "hot items and Bedrock magma alias");
    E::Heat heat;
    check(!heat.sample(0,true,Phase::None) && close(heat.sample(1,true,Phase::None),1.f/30),
          "burn fade starts at zero and uses 30 ticks");
    check(close(heat.sample(1,true,Phase::None),1.f/30),"repeat frames do not double apply heat");
    check(close(heat.sample(2,false,Phase::Out),1.f/30),"hand out holds the outgoing burn");
    check(close(heat.sample(3,false,Phase::None),(1.f/30)*(59.f/60)),"cooldown uses 60 ticks");
    check(!heat.sample(4,true,Phase::In),"hand in restarts the incoming burn");
}
void pose() {
    bool matched=true;
    for (int i=0;i<256;++i) {
        auto main=glm::rotate(glm::mat4{1},float(i)*.065f,glm::normalize(glm::vec3{1,2,3}));
        auto off=glm::translate(glm::mat4{1},glm::vec3{.1f,.2f,-.05f});
        off=glm::rotate(off,float(i)*.04f,glm::normalize(glm::vec3{-1,3,2}));
        auto sleeve=travelSleeve(main,off);
        auto actual=main*E::frame(true,sleeve.turn,sleeve.shift);
        matched &= same(actual,off*armFrame(true)) && same(main*E::frame(false,{},{}),main*armFrame());
    }
    check(matched,"256 final sleeve and main-arm transforms match authored wrist frames");
    for (auto rightScale:{.6f,1.f,1.6f}) for (auto leftScale:{.6f,1.f,1.6f}) {
        auto main=glm::scale(glm::rotate(glm::mat4{1},.42f,{1,0,0}),glm::vec3{rightScale});
        auto off=glm::scale(glm::rotate(glm::mat4{1},-.65f,{0,1,0}),glm::vec3{leftScale});
        auto sleeve=travelSleeve(main,off);
        auto actual=main*E::frame(true,sleeve.turn,sleeve.shift,sleeve.scale);
        matched &= same(actual,off*armFrame(true));
        matched &= same(main*E::frame(false,{},{},sleeve.scale),main*armFrame());
    }
    check(matched,"independent editor scales keep both overlays on their sleeves");
    bool native=true;
    clips::ItemBonePose solved;
    for(int i=0;i<128;++i) {
        auto view=glm::rotate(glm::mat4{1},i*.042f,{0,1,0});
        auto camera=armToWorld(view);
        auto off=emptyArmTravel(glm::mat4{1},float(i%21)/20.f,true);
        auto target=camera*off*armFrame(true);
        for(float unit:{.04f,.05859375f,.0625f,.125f}) {
            auto world=glm::translate(camera,glm::vec3{-.13f,.38f,.24f});
            world=glm::rotate(world,i*.037f,glm::normalize(glm::vec3{1,-3,7}));
            world=glm::scale(world,glm::vec3{unit});
            auto saved=world;
            if (!nativeSleeve(world,camera,off,solved)) { native=false; continue; }
            auto pivot=glm::vec3{5,2,0}+solved.shift*glm::vec3{1,-1,1};
            auto rot=(solved.turn+glm::vec3{95,48,-115})*glm::vec3{-1,1,-1};
            auto model=glm::translate(world,pivot)*glm::mat4(clips::boneBasis(rot));
            native &= saved==world && same(glm::scale(model,glm::vec3{solved.scale}),target);
        }
    }
    check(native,"512 independent offhand poses leave the native empty main arm unchanged");
    auto identity=glm::mat4{1};
    auto invalid=identity;
    invalid[3].x=std::numeric_limits<float>::quiet_NaN();
    check(!nativeSleeve(invalid,identity,identity,solved) &&
          !nativeSleeve(glm::mat4{0},identity,identity,solved) &&
          !nativeSleeve(glm::scale(identity,glm::vec3{1,2,1}),identity,identity,solved),
          "unsupported native arm matrices decline the replacement");
}
void exported(char const* source) {
    auto art=models::read(source);
    check(art.size()==48,"all 48 meshes load in the production reader");
    bool valid=true;
    for(auto const& [id,model]:art) {
        valid &= model.size()==1;
        if (!valid) break;
        auto const& batch=model.front();
        valid &= batch.quads.size()%6==0 && batch.quads.size()<=1536 && batch.flags<=models::Batch::Blend;
        for(auto const& quad:batch.quads) {
            auto v=[&](int i){return glm::vec3{quad[i].x,quad[i].y,quad[i].z};};
            valid &= glm::length(glm::cross(v(1)-v(0),v(2)-v(0)))>1.e-6f;
            for(auto const& p:quad) valid &= p.u>=0 && p.v>=0 && p.u<=1 && p.v<=1;
        }
    }
    check(valid,"exported normals, UVs and layers are valid");
}
}
int main(int argc,char** argv) {
    javaFrost();
    effects();
    pose();
    if (argc>1) exported(argv[1]);
}
