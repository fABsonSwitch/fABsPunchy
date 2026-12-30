#pragma once
#include "ArmFrame.h"
#include "Ownership.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string_view>

namespace punchy::heldMaterial {
enum class Kind : unsigned char { None, Mace, Ball, Block };
inline Kind identify(std::string_view id) {
    if (id=="minecraft:mace") return Kind::Mace;
    if (id=="minecraft:slime_ball") return Kind::Ball;
    if (id=="minecraft:slime" || id=="minecraft:slime_block") return Kind::Block;
    return Kind::None;
}

// The projected drop includes the fall already travelled. Keep the start
// while empty-handed, so switching to a mace in mid-air still works.
struct Mace {
    std::uint64_t actor{};
    int dimension{},tick{-1};
    double start{};
    float previous{},pitch{};
    bool falling{};
    template<class Trace>
    void step(Selection key,int now,bool holding,bool grounded,bool weightless,
              float vertical,double feet,Trace&& groundBelow) {
        if (key.actor!=actor || key.dimension!=dimension || now<tick || now-tick>1) {
            *this={};
            actor=key.actor;
            dimension=key.dimension;
        }
        if (now==tick) return;
        tick=now;
        bool down=!grounded && !weightless && vertical<-.15f;
        if (down && !falling) start=feet;
        falling=down;
        bool high=holding && down && start-feet+groundBelow()>5.;
        previous=pitch;
        pitch+=.25f*((high ? -50.f : 0.f)-pitch);
    }
    float sample(Selection key,float t) const {
        if (key.actor!=actor || key.dimension!=dimension) return 0;
        float deg=previous+t*(pitch-previous);
        return std::abs(deg)>=.01f ? deg : 0.f;
    }
};

// Punchy 3.2d advances slime deformation at frame rate, independently
// for each hand. Do not advance twice for the model and native draws.
struct Slime {
    float value{},velocity{},previous{},peakSpeed{},peakDrop{};
    bool onGround{true};
    void frame(float dt,bool ground,bool weightless,float vy,float fall,bool jump) {
        if (!(dt>0.f)) return;
        dt=std::min(.1f,dt);
        previous=value;
        auto ratio=[](float speed,float drop) {
            return std::max(std::clamp(speed/.6f,0.f,1.f),std::clamp(drop/6.f,0.f,1.f));
        };
        if (onGround && !ground) velocity+=jump ? -1.8f : -1.17f;
        else if (!onGround && ground) {
            velocity+=-9.6f*(.6f+.7f*ratio(peakSpeed,peakDrop));
            peakSpeed=peakDrop=0;
        }
        onGround=ground;
        float target{};
        if (!ground && !weightless) {
            if (vy<-.001f) {
                float speed=std::min(-vy,.6f);
                target=.6f*ratio(speed,fall);
                peakSpeed=std::max(peakSpeed,speed);
                peakDrop=std::max(peakDrop,fall);
            } else if (vy>.001f) target=-.45f*(std::min(vy,.6f)/.6f);
        }
        velocity+=(-192.375f*(value-target)-32.90625f*velocity)*dt;
        value=std::clamp(value+velocity*dt,-.9f,.9f);
        if (std::abs(value)<1.e-4f && std::abs(velocity)<1.e-4f && target==0) value=velocity=0;
    }
    float sample(float t) const {
        float deform=previous+t*(value-previous);
        return std::abs(deform)>=.0001f ? deform : 0.f;
    }
};

struct Pose {
    Kind kind{};
    float amount{};
    bool active() const { return amount!=0.f && kind!=Kind::None; }
    // Work in camera space before armToWorld. Rotating around the
    // animated shoulder preserves the grip and any item-only adjustment.
    void apply(glm::mat4& arm,glm::mat4& item,bool left) const {
        if (!active()) return;
        if (kind==Kind::Mace) {
            auto frame=arm*armFrame(left);
            if (!(std::abs(glm::determinant(glm::mat3(frame)))>1.e-10f)) return;
            auto delta=glm::rotate(frame,glm::radians(amount),{1,0,0})*glm::inverse(frame);
            arm=delta*arm;
            item=delta*item;
        } else {
            // The Bedrock bind is at the hand contact for both shapes.
            // Pivot there to absorb Java's half-item ball centre offset.
            auto contact=armFrame(left)*glm::vec4{left?1.f:-1.f,8,0,1};
            auto pivot=glm::vec3(item*contact);
            float h=1.f-.5f*amount;
            auto scale=glm::scale(glm::mat4{1},{h,1.f+amount,h});
            scale[3]=glm::vec4(pivot-glm::mat3(scale)*pivot,1.f);
            item=scale*item;
        }
    }
};

struct Hand {
    Slime spring{};
    std::uint64_t actor{};
    int dimension{};
    Pose pose(Selection key,Kind kind,Mace const& mace,float t,float dt,bool ground,
              bool weightless,float vy,float fall,bool jump) {
        if (key.actor!=actor || key.dimension!=dimension || kind==Kind::None || kind==Kind::Mace) {
            spring={};
            actor=key.actor;
            dimension=key.dimension;
        }
        if (kind==Kind::None) return {};
        if (kind==Kind::Mace) return {kind,mace.sample(key,t)};
        spring.frame(dt,ground,weightless,vy,fall,jump);
        return {kind,spring.sample(t)};
    }
};
}
