#pragma once
#include "ArmFrame.h"

namespace punchy {
// The default 3.2d movement path samples the jump spring per rendered frame,
// while the falling arms integrate once per simulation tick.
struct AirMotion {
    float height{}, velocity{}, cooldown{}, peakFall{}, minVertical{};
    // MovementStateMachine advances crouch at 20 Hz, independently from
    // the render-rate legacy jump. Tick while hidden so re-enabling the
    // option during a held crouch does not replay the initial impulse.
    struct Sneak {
        float previous{},value{},velocity{};
        bool active{};
        void step(bool down) {
            previous=value;
            if (active!=down) velocity+=down?-.4f:1.f;
            active=down;
            float target=down?-.12f:0.f;
            velocity+=(22.f*(target-value)-14.f*velocity)*.05f;
            value+=velocity*.05f;
            if (!down && std::abs(value)<.0001f && std::abs(velocity)<.0001f) value=velocity=0.f;
        }
        float sample(float t) const {return previous+(value-previous)*t;}
    } sneak;
    bool grounded{true}, jumped{};
    int frames{};
    struct Orbit { float blend{}, phase{}; };
    Orbit prev{}, now{};
    float speed{}, omega{};

    void frame(float dt, bool ground, bool slime, bool jump, float vy, float fall) {
        if (!(dt > 0) || !std::isfinite(vy) || !std::isfinite(fall)) return;
        dt = std::min(dt, 1.f/30);
        cooldown = std::max(0.f, cooldown-dt);
        ground |= slime && std::abs(vy) <= .1f && fall <= 0;
        if (grounded && !ground) {
            frames = 0;
            minVertical = vy;
            peakFall = 0;
            jumped = jump || vy > .1f;
            if (jumped && !slime && cooldown == 0) {
                velocity -= jump ? 2.8f : 1.4f;
                cooldown = .08f;
            }
        } else if (!grounded && ground) {
            if ((frames > 1 || peakFall > .05f || minVertical < -.1f) && cooldown == 0) {
                velocity += 2.4f * (slime ? .35f + .65f*std::clamp(peakFall,0.f,1.f) : 1.f);
                cooldown = .08f;
            }
            frames = 0;
            jumped = false;
            peakFall = minVertical = 0;
        }
        grounded = ground;
        if (!ground) {
            frames = std::min(2, frames+1);
            peakFall = std::max(peakFall,fall);
            minVertical = std::min(minVertical,vy);
        }
        velocity += (-75.f*height - 16.f*velocity)*dt;
        height += velocity*dt;
        if (std::abs(height)<1.e-4f && std::abs(velocity)<1.e-4f) height = velocity = 0;
    }

    bool retainStride() const { return grounded || (!jumped && peakFall < 3.f); }

    void step(bool falling, float vy, float fall) {
        prev = now;
        float target = 0;
        if (falling && std::isfinite(vy) && std::isfinite(fall)) {
            target = (-vy-.04f)/.85f;
            if (fall > .15f) target = std::max(target,fall/3.f);
            target = std::clamp(target,0.f,1.f);
        }
        float k = .05f/(target>now.blend ? .16f : .20f);
        now.blend = std::lerp(now.blend,target,k);
        speed = std::lerp(speed,target,k);
        if (now.blend > .001f) {
            omega = std::lerp(omega,-5.4f-3.4f*speed,.26f);
            now.phase += omega*.05f;
        } else omega = 0;
    }

    glm::mat4 travel(glm::mat4 base, float alpha, bool left, bool root=true) const {
        float blend = smooth(std::lerp(prev.blend,now.blend,alpha));
        if (blend > 0) {
            float p = std::lerp(prev.phase,now.phase,alpha)+(left ? 0.f : std::numbers::pi_v<float>);
            Pose orbit{0,1.17f*std::sin(p)*blend,.68f*std::cos(p)*blend,
                       .14f*std::sin(p+.35f)*blend,0,.1f*std::cos(p+.12f)*(left ? 1.f : -1.f)*blend};
            base *= armTravel(orbit,0,0,left);
        }
        // The Java arm-physics gate affects root impulses only. Arm-local
        // walk, sprint and falling orbit have their own independent gates.
        if (!root) return base;
        auto spring=[&](float v) {
            if (v==0.f) return;
            base[3].y+=.85f*v/16.f;
            base*=armTravel({0,0,0,1.65f*v,0,0},0,0,left);
        };
        spring(height);
        spring(sneak.sample(alpha));
        return base;
    }
};
} // namespace punchy
