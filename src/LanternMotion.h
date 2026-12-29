#pragma once
#include "InspectionFrame.h"
#include "ThirdPerson.h"

namespace punchy {
// The local lantern model already contains its static item profile. Apply
// the holder's arm tuning once, then swing only the model about its hook.
struct LanternMotion {
    struct Input {
        float yaw{},pitch{},vertical{},walkSpeed{},walkPhase{},lateral{},forward{},jump{},impact{};
        bool grounded{};
    };
    struct Pose { float x{},z{}; };
    Pose angle{},before{},velocity{};
    Input last{};
    bool initialized{};
    float cooldown{};
    int lastTick{-1};
    float lastAlpha{-1};

    struct Profile {
        glm::vec3 shift,rotation,pivot;
        float scale;
    };
    static Profile const& stock(bool left) {
        static const Profile right{{0,.14396882f,.100000024f},{-23.463028f,-99.80545f,-1.f},
                                   {-.03891051f,.023346305f,-.060000002f},1.01f};
        static const Profile off{{0,.14396882f,.100000024f},{-23.463028f,99.80545f,1.f},
                                 {.03891051f,.023346305f,-.060000002f},1.01f};
        return left?off:right;
    }
    static glm::mat4 arm(glm::mat4 const& motion,bool left,float tuning=1.f,Profile const* profile=nullptr) {
        if (!(tuning>0)) return motion;
        auto const& pose=profile?*profile:stock(left);
        auto const& bind=armFrame(left);
        auto frame=motion*bind;
        frame[3]+=glm::vec4(pose.shift,0)*tuning;
        return inspection::xyz(frame,pose.rotation*tuning)*glm::inverse(bind);
    }
    static glm::vec3 hook(bool left,Profile const* profile=nullptr) {
        auto const& pose=profile?*profile:stock(left);
        auto centre=glm::vec3{left?.04f:-.04f,-.14f,.11f};
        return glm::vec3(inspection::socket(left)*glm::vec4((centre+pose.pivot)*16.f*pose.scale,1));
    }
    static glm::mat4 swing(glm::mat4 const& item,Pose p,bool left,Profile const* profile=nullptr) {
        if (p.x==0 && p.z==0) return item;
        auto origin=glm::vec3(item*glm::vec4(hook(left,profile),1));
        auto turn=glm::translate(glm::mat4{1},origin);
        turn=glm::rotate(turn,glm::radians(p.z),{0,0,1});
        turn=glm::rotate(turn,glm::radians(-p.x),{1,0,0});
        return glm::translate(turn,-origin)*item;
    }
    static void apply(glm::mat4& armFrame,glm::mat4& itemFrame,Pose p,bool left,float tuning=1,
                      Profile const* profile=nullptr) {
        auto tuned=arm(armFrame,left,tuning,profile);
        auto attached=tuned*glm::inverse(armFrame)*itemFrame;
        armFrame=tuned;
        itemFrame=swing(attached,p,left,profile);
    }
    static float bob(Input const& i) {
        return i.walkSpeed>.01f ? std::sin(1.1f*i.walkPhase)*i.walkSpeed : 0.f;
    }
    static void axis(float& angle,float& speed,float target,float spring,float dt) {
        speed=(speed+(target-angle)*spring*dt)*std::exp(-4.45f*dt);
        angle+=speed*dt;
        if (std::abs(angle)>55.f) {
            if (speed*angle>0) speed*=-.025f;
            angle=std::clamp(angle,-55.f,55.f);
        }
        if (std::abs(angle)<.00025f && std::abs(speed)<.00025f) speed=angle=0;
    }
    Pose sample(int tick,float partial,float seconds,Input const& q) {
        if (!std::isfinite(q.yaw+q.pitch+q.walkSpeed+q.walkPhase+q.vertical+q.lateral+
                           q.forward+q.jump+q.impact+seconds) || !(partial>=0 && partial<=1)) {
            *this={};
            return {};
        }
        float target=std::clamp(q.pitch+.55f*std::clamp(-28.f*q.vertical,-18.f,18.f),-55.f,55.f);
        if (!initialized || tick<lastTick || tick-lastTick>4) {
            *this={};
            initialized=true;
            angle=before={target,0};
        } else if ((lastTick!=tick || lastAlpha!=partial) && seconds>0) {
            before=angle;
            auto dt=std::min(1.f/30,seconds);
            auto turn=std::remainder(q.yaw-last.yaw,360.f);
            velocity.z+=2.5f*turn-.2f*(576.f*(q.lateral-last.lateral)+18.f*(bob(q)-bob(last)));
            velocity.x+=-.5f*(q.pitch-last.pitch)+.2f*(512.f*(q.forward-last.forward)+
                          36.f*(q.jump-last.jump)+42.f*(q.impact-last.impact));
            float scale=std::clamp((1.f/60)/std::max(dt,.0001f),.35f,1.25f);
            velocity.x+=.55f*std::clamp(-460.f*(q.vertical-last.vertical)*scale,-120.f,120.f);
            cooldown=std::max(0.f,cooldown-dt);
            if (!cooldown && last.grounded && !q.grounded && q.vertical>.08f) {
                angle.x-=4.5f*.55f;
                velocity.x-=180.f*.55f;
                cooldown=.08f;
            } else if (!cooldown && !last.grounded && q.grounded) {
                angle.x+=6.f*.55f;
                velocity.x+=240.f*.55f;
                cooldown=.08f;
            }
            axis(angle.x,velocity.x,target,25.f,dt);
            axis(angle.z,velocity.z,0,15.f,dt);
        }
        last=q;
        lastTick=tick;
        lastAlpha=partial;
        return {std::lerp(before.x,angle.x,partial),std::lerp(before.z,angle.z,partial)};
    }
};
} // namespace punchy
