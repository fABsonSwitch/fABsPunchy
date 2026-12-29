#include "Gesture.h"
#include "InspectionFrame.h"
#include <cassert>
#include <iostream>
using namespace punchy;
using glm::mat4;
using glm::vec3;
using glm::vec4;

static mat4 turn(vec3 r) {
    return glm::mat4_cast(glm::quat(glm::radians(r)));
}

// Independent samples of the linear tracks in the 3.2d sword clips.
static vec3 at(std::vector<curve::Key> const& keys,float time,bool legacy=false,vec3 fallback=vec3{}) {
    if (keys.empty()) return fallback;
    if (time<=keys.front().time) return keys.front().post;
    auto a=keys.begin();
    for (auto b=a+1;b!=keys.end();++a,++b) {
        assert(b->mode==curve::Mode::Linear);
        if (b->time<time) continue;
        auto target=b->pre;
        if (legacy) for(int i=0;i<3;++i) {
            auto angle=target[i]-a->post[i];
            if (angle>180.f && angle<359.9999f) target[i]-=360;
            if (angle< -180.f && angle> -359.9999f) target[i]+=360;
        }
        return glm::mix(a->post,target,(time-a->time)/(b->time-a->time));
    }
    return keys.back().post;
}
static float error(mat4 a,mat4 b) {
    float diff=0;
    for (int i=0;i<4;++i) diff=std::max(diff,glm::length(a[i]-b[i]));
    return diff;
}
static void nativeInspections(clips::Bank const& bank) {
    using enum InspectStyle;
    struct Case { InspectStyle style; Mount mount; std::string_view id; };
    Case const cases[]={{General,Mount::Sword,"minecraft:iron_sword"},
        {Rework,Mount::Sword,"minecraft:diamond_sword"},{Classic,Mount::Sword,"minecraft:wooden_sword"},
        {Pickaxe,Mount::Handle,"minecraft:iron_pickaxe"},{Horn,Mount::Flat,"minecraft:goat_horn"},
        {GoldenDandelion,Mount::Flat,"minecraft:golden_dandelion"}};
    auto native=glm::translate(mat4{1},{-.56f,-.525f,.717f});
    native=glm::scale(glm::rotate(native,glm::radians(-135.f),{0,1,0}),vec3{.4f});
    auto palm=palmPosition(armModelFrame());
    unsigned frames=0;
    for(auto const& [style,mount,id]:cases) {
        Inspection spec{5,11,style};
        assert(spec.playable(true) && spec.playable(false)==swordInspection(style));
        auto left=spec;
        left.offhand=true;
        assert(left.playable(true)==(swordInspection(style) || style==Horn || style==Pickaxe));
        assert(left.playable(false)==swordInspection(style));
        for(bool model:{false,true}) assert(inspection::direct(model,true,false,mount,id));
        assert(!inspection::direct(false,false,false,mount,id));
        assert(!inspection::direct(false,true,true,mount,id));
        auto clip=inspection::findClip(&bank,spec.clipName());
        assert(clip && !inspection::findClip(nullptr,spec.clipName()));
        auto nativeGrip=glm::inverse(native)*vec4(nativeContact(mount),1);
        for(int i=0;i<=int(spec.seconds()*60);++i) {
            auto seconds=i/60.f;
            auto pose=inspection::enter(inspection::at(*clip,seconds*clip->speed,false),seconds,false);
            // The first-person pass is submitted in world axes. Changing view
            // orientation must rotate arm and item together exactly once.
            auto view=turn({float(i%170-85),float(i%360-180),0});
            auto camera=armToWorld(view);
            auto arm=camera*pose.arm*armModelFrame();
            auto actual=heldFrame(camera*pose.item,palm,mount)*nativeGrip;
            assert(glm::length(actual-camera*pose.item*vec4(palm,1))<1.e-5f);
            assert(glm::length(palmPosition(arm)-vec3(camera*pose.arm*vec4(palm,1)))<1.e-5f);
            auto early=view*camera*pose.item;
            assert(error(early,glm::scale(mat4{1},{-1,1,-1})*cameraOrigin()*pose.item)<1.e-5f);
            if (style==Rework && i==138)
                assert(glm::length(vec3(actual)-palmPosition(arm))<1.e-5f);
            ++frames;
        }
    }
    assert(!inspection::direct(false,true,false,Mount::Native,"minecraft:iron_sword"));
    assert(!inspection::direct(false,true,false,Mount::Sword,"other:blade"));
    clips::Bank empty;
    assert(!inspection::findClip(&empty,"missing"));
    auto& invalid=empty.clips["empty"];
    invalid.length=1.f;
    assert(!inspection::findClip(&empty,"empty"));
    invalid.tracks[clips::RightArm].rotation.push_back({});
    invalid.renderable=false;
    assert(!inspection::findClip(&empty,"empty"));
    std::cout<<"PASS "<<frames<<" inspection frames, camera-relative palm and item transforms, missing clips\n";
}
int main(int argc, char** argv) {
    if (argc!=2) return 2;
    auto bank=clips::Bank::read(argv[1]);
    nativeInspections(bank);
    int total=0;
    for(bool classic : {true,false}) for(bool left : {false,true}) {
        if (classic && left) continue; // Only one classic track in the archive.
        Inspection spec{5,11,classic?InspectStyle::Classic:InspectStyle::Rework,left};
        auto const& clip=bank.clips.at(std::string(spec.clipName()));
        assert(clip.renderable && clip.v2!=classic && std::abs(clip.length/clip.speed-spec.seconds())<1.e-5f);
        auto const& arm=clip.tracks[left?clips::LeftArm:clips::RightArm];
        auto const& grip=clip.tracks[left?clips::LeftGrip:clips::RightGrip];
        auto samples=int(std::ceil(spec.seconds()*60));
        float worst=0,prior=0,at23=0;
        for(int i=0;i<=samples;++i) {
            float t=std::min(clip.length,i/60.f*clip.speed);
            auto actual=inspection::at(clip,t,left);
            float s=left ? -1.f : 1.f;
            auto base=glm::scale(mat4{1},vec3{1,-1,-1}/16.f);
            vec3 org{-11*s,11.4f,-7},rest{-100.03983f,-6.46188f*s,-8.56324f*s};
            auto p=at(arm.position,t),r=at(arm.rotation,t,classic);
            auto scale=at(arm.scale,t,false,vec3{1});
            auto shoulder=classic ?
                glm::translate(glm::translate(base,org)*turn(rest),{p.x,-p.z,-p.y})*turn({r.x,-r.z,r.y}) :
                glm::translate(base,org+vec3{p.x,-p.y,p.z})*turn(rest+r);
            shoulder=glm::scale(shoulder,scale);
            auto axes=turn({-90,0,0})*turn({0,180,0});
            auto wrist=glm::translate(shoulder,{-s,10,-2})*axes;
            auto pivot=vec3{-.04f*s,-.14f,.11f}*16.f;
            auto d=at(grip.position,t),g=at(grip.rotation,t,classic);
            auto rotation=classic?glm::inverse(turn({g.x,-g.z,g.y})):glm::inverse(axes)*turn(g)*axes;
            auto item=glm::translate(glm::translate(wrist,pivot+vec3{-d.x,-d.z,d.y})*rotation,-pivot);
            float diff=std::max(error(actual.arm*armFrame(left),shoulder),
                                error(actual.item*inspection::socket(left),item));
            assert(std::isfinite(diff) && diff<.00005f);
            worst=std::max(worst,diff);
            if (i==138) at23=diff;
            if (classic) {
                auto baseline=Traversal::at(clip,t,left);
                prior=std::max(prior,error(baseline.item*inspection::socket(left),item));
            }
            ++total;
        }
        if (classic) assert(prior>.05f);
        std::cout<<spec.clipName()<<" frames="<<samples+1<<" max="<<worst<<" at2.3s="<<at23
                 <<" legacyWithoutFix="<<prior<<"\n";
    }
    for(bool classic:{false,true}) for(float speed:{.5f,1.f,2.f}) {
        Gesture input;
        auto press=[&](float elapsed,bool down) {
            return input.update(Owner::Standalone,{5,0,0,42},-1,11+int(elapsed),Grip::Blade,Grip::Fist,
                                false,down&&classic,true,down&&!classic,{}, {},elapsed-int(elapsed),speed);
        };
        auto start=press(0,true);
        assert(start.actor && start.start==11);
        float end=start.seconds()*20.f/speed;
        assert(press(end-.01f,true).actor);
        assert(!press(end+.01f,true).actor);
        assert(!press(end+1,true).actor);
        assert(!press(end+2,false).actor);
        assert(press(end+3,true).actor);
    }
    // Crossing 180 takes the short path, intentional complete spins remain.
    for(float n : {-720.f,-360.f,-350.f,-180.f,180.f,350.f,360.f,720.f}) {
        std::vector<curve::Key> keys{{0,vec3{0},vec3{0}},{1,vec3{n},vec3{n}}};
        assert(curve::sampleValidated(keys,.5f,vec3{0},true).x==(std::abs(n)==350.f?-.5f*n/35.f:n*.5f));
        assert(curve::sampleValidated(keys,.5f,vec3{0}).x==n*.5f);
    }
    std::cout<<"PASS "<<total<<" authored arm and grip poses, 6 release/retrigger cases, 8 angular boundaries\n";
}
