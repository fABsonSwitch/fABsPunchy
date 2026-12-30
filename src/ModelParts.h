#pragma once
#include "HeldModels.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <map>
#include <memory>
#include <string_view>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

namespace punchy::parts {
struct Settings {
    float up{},down{},force{},speed{},camera{},gravity{},motion{};
    bool full{},invert{};
};
struct Input {
    float dt{},partial{},deltaYaw{},deltaPitch{},pitch{},walkSpeed{},walkPhase{},vertical{};
    float lateral{},forward{},jump{},impact{},shield{},action[2]{},kick[2]{};
    float walkForce{1},remainingForce{1};
    bool grounded{true},active{};
    std::uint64_t serial{},actor{};
    int dimension{},tick{};
};
struct Angle { float x{},z{}; };

struct Clock {
    Input previous{};
    float yaw{};
    struct Action {
        float value{},velocity{};
        bool playing{};
        void step(bool trigger,float dt,float& amount,float& kick){
            kick=trigger&&!playing?1.f:0.f;
            playing=trigger;
            velocity+=kick*10.f;
            velocity+=(-60.f*value-15.5f*velocity)*dt;
            value+=velocity*dt;
            if(std::abs(value)<.0001f&&std::abs(velocity)<.0001f)value=velocity=0;
            amount=value;
        }
    } actions[2];
    Input frame(Input next,float heading,bool rightAction,bool leftAction) {
        if(!next.actor||!std::isfinite(next.pitch+heading+next.dt+next.partial+next.vertical+
           next.walkSpeed+next.walkPhase+next.lateral+next.forward+next.jump)||
           !(next.partial>=0&&next.partial<=1))return {};
        bool changed=previous.actor!=next.actor||previous.dimension!=next.dimension||
                     next.tick<previous.tick||std::int64_t(next.tick)-previous.tick>4;
        if(!changed&&previous.tick==next.tick&&previous.partial==next.partial&&previous.active==next.active)
            return previous;
        if(!changed){
            next.deltaYaw=std::fmod(heading-yaw,360.f);
            if(next.deltaYaw>=180)next.deltaYaw-=360;
            if(next.deltaYaw< -180)next.deltaYaw+=360;
            next.deltaPitch=next.pitch-previous.pitch;
        }else {actions[0]={};actions[1]={};}
        next.serial=previous.serial+1;
        auto dt=std::clamp(next.dt,0.f,.1f);
        actions[0].step(rightAction,dt,next.action[0],next.kick[0]);
        actions[1].step(leftAction,dt,next.action[1],next.kick[1]);
        previous=next;
        yaw=heading;
        return previous;
    }
};

// Non-default channels enter through PendulumPhysics.State.update, even
// on their first frame. One update per arm, profile and named bone.
struct Swing {
    Angle angle{},before{},velocity{};
    float lastY{},lastLateral{},lastForward{},lastBob{},lastJump{},lastImpact{},lastShield{},lastAction{},cooldown{};
    bool initialized{},grounded{};
    std::uint64_t serial{};
    static void clamp(float& value,float& speed,float previous,float low,float high) {
        if (!high && !low) value=speed=0;
        bool inside=previous>low && previous<high;
        if(value>high){
            value=high;
            if(inside && speed>0)speed=-speed*.1f*.25f;
        }else if(value<low){
            value=low;
            if(inside && speed<0)speed=-speed*.1f*.25f;
        }
        if(std::abs(value)<.00025f && std::abs(speed)<.00025f)value=speed=0;
    }
    void update(Settings const& spec,Input const& f,bool left) {
        float dt=std::min(1.f/30.f,f.dt);
        if(!(dt>0))return;
        before=angle;
        float remaining=f.remainingForce;
        float force=spec.force*20.f;
        velocity.z-=(-f.deltaYaw*spec.camera*remaining)*force*5.f;
        velocity.x+=(-f.deltaPitch*spec.camera*remaining)*force;
        float bob=f.walkSpeed>.01f ? float(std::sin(double(f.walkPhase*1.1f)))*f.walkSpeed : 0.f;
        float action=f.action[left];
        if(initialized) {
            if(spec.motion!=0){
                velocity.z-=((f.lateral-lastLateral)*32.f*18.f*f.walkForce+
                             (bob-lastBob)*18.f*f.walkForce)*spec.motion;
                velocity.x+=((f.forward-lastForward)*32.f*16.f*f.walkForce+
                             (f.jump-lastJump)*remaining*36.f+
                             (f.impact-lastImpact)*remaining*42.f+
                             (f.shield-lastShield)*remaining*30.f)*spec.motion;
            }
            velocity.x+=(action-lastAction)*remaining*34.f;
        }
        float impulse=f.kick[left]*remaining;
        velocity.x+=impulse*220.f;
        angle.x+=impulse*1.8f;
        lastBob=bob; lastLateral=f.lateral; lastForward=f.forward;
        lastJump=f.jump; lastImpact=f.impact; lastShield=f.shield; lastAction=action;
        cooldown=std::max(0.f,cooldown-dt);
        if(initialized) {
            float scale=std::clamp((1.f/60.f)/std::max(.0001f,dt),.35f,1.25f);
            velocity.x+=std::clamp(-(f.vertical-lastY)*460.f*scale,-120.f,120.f)*remaining;
            if(cooldown<=0 && grounded && !f.grounded && f.vertical>.08f) {
                angle.x-=4.5f*remaining;
                velocity.x-=180.f*remaining;
                cooldown=.08f;
            } else if(cooldown<=0 && !grounded && f.grounded) {
                angle.x+=6.f*remaining;
                velocity.x+=240.f*remaining;
                cooldown=.08f;
            }
        }
        initialized=true; lastY=f.vertical; grounded=f.grounded;
        float up=spec.up>0?spec.up:spec.down, down=spec.down>0?spec.down:spec.up;
        float target=std::clamp(f.pitch*remaining+std::clamp(-f.vertical*28.f,-18.f,18.f)*remaining*
                                std::max(.55f,std::abs(spec.motion)),-down,up);
        float damping=2.2f/std::max(spec.speed,.001f)+.45f*std::sqrt(std::max(0.f,spec.gravity));
        float drag=float(std::exp(double(-damping*dt)));
        velocity.x=(velocity.x+(target-angle.x)*spec.gravity*dt)*drag;
        velocity.z=(velocity.z-angle.z*(spec.gravity*.6f)*dt)*drag;
        angle.x+=velocity.x*dt;
        angle.z+=velocity.z*dt;
        float side=std::max(up,down);
        clamp(angle.x,velocity.x,before.x,-down,up);
        clamp(angle.z,velocity.z,before.z,-side,side);
        if(!std::isfinite(angle.x+angle.z+velocity.x+velocity.z))*this={};
    }
    Angle sample(Settings const& spec,Input const& f,bool left) {
        if(!f.active)return {};
        if(!initialized || serial!=f.serial) {update(spec,f,left);serial=f.serial;}
        float s=spec.invert?-1.f:1.f;
        return {s*(before.x+(angle.x-before.x)*f.partial),
                spec.full?s*(before.z+(angle.z-before.z)*f.partial):0.f};
    }
};

using Mat=glm::mat4;
inline bool finite(Mat const& m){
    for(int i=0;i<4;++i)for(int j=0;j<4;++j)if(!std::isfinite(m[i][j]))return false;
    return true;
}
// Camera coordinates. Java's forward and right axes turn into -Z and
// +X in this space. Remove scale before conjugating the angular change.
inline Mat applied(Mat const& source,glm::vec3 pivot,Angle a) {
    if((!a.x && !a.z) || !finite(source))return Mat{1};
    bool mirror=glm::determinant(glm::mat3(source))<0;
    auto basis=source;
    if(mirror){basis[0]=-basis[0];pivot.x=-pivot.x;}
    auto anchor=glm::vec3(basis*glm::vec4(pivot,1));
    glm::mat3 axes{basis};
    for(int i=0;i<3;++i){
        if(!(glm::length(axes[i])>1.e-8f))return Mat{1};
        axes[i]=glm::normalize(axes[i]);
    }
    auto rotation=glm::quat_cast(axes);
    if(!(glm::dot(rotation,rotation)>1.e-8f))return Mat{1};
    auto rigid=glm::mat4_cast(glm::normalize(rotation));
    rigid[3]=basis[3];
    auto change=glm::translate(Mat{1},anchor);
    if(a.z)change=glm::rotate(change,glm::radians(-a.z),{0,0,1});
    if(a.x)change=glm::rotate(change,glm::radians(a.x),{1,0,0});
    change=glm::translate(change,-anchor);
    auto m=glm::inverse(rigid)*change*rigid;
    if(mirror){
        m[0]=-m[0];
        for(int i=0;i<4;++i)m[i].x=-m[i].x;
    }
    return finite(m)?m:Mat{1};
}
constexpr std::size_t maxBones=16;
struct Bone {
    Mat world{1},inverse{1};
    glm::vec3 pivot{};
    Settings physics{};
    int parent{-1};
    bool dynamic{};
    models::Model model;
};
struct Profile {
    std::vector<Bone> bones;
    Mat display[2]{Mat{1},Mat{1}};
    std::size_t offset{};
};
struct Library {
    std::map<std::string,Profile,std::less<>> items;
    std::size_t bones{},dynamic{};
};
Library read(std::filesystem::path const& root);

struct Cache {
    std::weak_ptr<Library const> library;
    Profile const* selected{};
    std::uint64_t actor{};
    int tick{-1},dimension{};
    std::vector<Swing> swings;
    models::Model model;
    models::Model const* sample(std::shared_ptr<Library const> const& lib,std::string_view id,
                                Input const& f,bool left,Mat const& camera) {
        if(!lib||!f.actor||!finite(camera))return nullptr;
        auto it=lib->items.find(id);
        if(it==lib->items.end())return nullptr;
        auto const& p=it->second;
        if(library.lock()!=lib || f.actor!=actor || f.dimension!=dimension || f.tick<tick){
            library=lib;
            swings.assign(lib->bones,{});
            selected=nullptr;
            actor=f.actor;dimension=f.dimension;
        }
        tick=f.tick;
        if(selected!=&p){
            models::Model staging;
            for(auto const& bone:p.bones)staging.insert(staging.end(),bone.model.begin(),bone.model.end());
            model=std::move(staging);
            selected=&p;
        }
        Mat const display=p.display[left];
        std::array<Mat,maxBones> delta;
        std::size_t n{};
        for(std::size_t i=0;i<p.bones.size();++i) {
            auto const& b=p.bones[i];
            auto inherited=b.parent>=0?delta[b.parent]:Mat{1};
            auto posed=inherited*b.world;
            if(b.dynamic && f.active) {
                auto a=swings[p.offset+i].sample(b.physics,f,left);
                if(a.x||a.z) {
                    // The source orientation is the unmodified bone. Inherited
                    // motion is applied to the result, not to the pivot twice.
                    posed*=applied(camera*display*b.world,b.pivot,a);
                    inherited=posed*b.inverse;
                }
            }
            delta[i]=inherited;
            auto m=display*posed;
            if(!finite(m))return nullptr;
            for(auto const& batch:b.model){
                auto& dst=model[n++].quads;
                for(std::size_t q=0;q<batch.quads.size();++q)for(int j=0;j<4;++j) {
                    auto const& src=batch.quads[q][j];
                    auto point=m*glm::vec4{src.x,src.y,src.z,1};
                    dst[q][left?3-j:j]={point.x,point.y,point.z,src.u,src.v};
                }
            }
        }
        return &model;
    }
};
} // namespace punchy::parts
