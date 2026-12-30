#pragma once
#include "ArmFrame.h"
#include <array>

namespace punchy {
// The first-person pass may run after Bedrock has advanced mPosPrev.
// Measure consecutive positions at the same point in each simulation tick.
struct StrideDistance {
    int tick{-1};
    float x{}, z{}, distance{};
    float sample(int now, float px, float pz) {
        if (!std::isfinite(px) || !std::isfinite(pz)) {
            *this = {};
            return 0.f;
        }
        if (now == tick) return distance;
        auto ticks = std::int64_t(now) - tick;
        distance = tick >= 0 && ticks > 0 && ticks <= 4 ?
            std::hypot(px - x, pz - z) / float(ticks) : 0.f;
        if (distance > 1.f) distance = 0.f;
        x = px;
        z = pz;
        tick = now;
        return distance;
    }
};

// Punchy 3.2d MovementStateMachine. Keep phase, target strength and the
// filtered arm poses separate. The two gaits advance together during a run.
struct GroundMotion {
    struct Cycle {
        float weight{}, speed{}, velocity{};
        double phase{};
        void advance(bool active, float effort, float rise, float decay,
                     float slow, float fast, float tempo) {
            float k = .05f / (active ? rise : decay);
            weight = std::lerp(weight, active ? 1.f : 0.f, active ? k : k*k);
            speed = std::lerp(speed, active ? effort : 0.f, k);
            velocity = std::lerp(velocity, std::lerp(slow, fast, speed) * tempo, .25f);
            phase += .05 * velocity;
        }
    };
    // Arm-local radians and model pixels until conversion at the wrist.
    static Pose walkTarget(float phase, float gain, bool left) {
        if (gain <= .0001f) return {};
        float sign = left ? 1.f : -1.f;
        float t = phase + (left ? 0.f : std::numbers::pi_v<float>);
        float s = std::sin(t);
        float pitch = .085f*s + .035f*.55f*std::sin(2*t+.35f);
        float yaw = .03f*.75f*std::sin(t+1.1f) + .012f*.5f*std::sin(2*t+.2f) + .022f;
        float roll = .038f*.8f*std::cos(t+.35f) + .016f*.45f*std::sin(1.4f*t+.3f) + .018f;
        float side = std::sin(t+.4f)*1.85f*.7f;
        float up = -.06f*.55f*std::abs(s) + .06f*.25f*std::cos(2*t+.2f) + s*s*.11f*.35f;
        return Pose{side*sign, 0, up, pitch*1.22f, yaw*sign*1.22f, roll*sign*1.22f} * gain;
    }
    static Pose sprintTarget(float phase, float blend, float speed, float intensity, bool left) {
        float force = blend * intensity * .75f;
        float gain = force * speed;
        if (gain <= .0001f) return {};
        float sign = left ? 1.f : -1.f;
        float t = phase + (left ? 0.f : std::numbers::pi_v<float>);
        float s = std::sin(t), twice = std::sin(2*t+.2f);
        float forward = (std::max(0.f,s)*3.6f*.9f + twice*1.56f*.45f)*gain;
        float pitch = (.135f*1.2f*s + .06f*.9f*twice - .035f*std::abs(s)
                     - .28f*std::clamp(forward,0.f,1.f))*gain;
        float yaw = (.0375f*.65f*std::sin(t+1.1f) + .015f*.45f*std::sin(2.2f*t+.22f) + .045f)*gain
                  + (25.f*std::numbers::pi_v<float>/180.f)*force;
        float roll = (.0525f*.85f*std::cos(t+.35f) + .0225f*.55f*std::sin(1.6f*t+.35f) + .03f)*gain;
        float up = (-.12f*.7f*std::abs(s) + .12f*.25f*std::cos(2*t+.3f))*gain;
        return {0,forward,up,pitch*1.28f,yaw*1.28f*sign,roll*1.28f*sign};
    }
private:
    Cycle walk{}, run{};
    float stride{};
    struct State {
        std::array<Pose,2> walking{}, sprinting{};
        std::array<float,2> lateralGate{1.f,1.f};
        float runWeight{}, runSpeed{}, lateral{}, forward{};
        float emptyWeight{1.f};
    } last{}, now{};
    static Pose mix(Pose a, Pose b, float k) { return a*(1.f-k)+b*k; }
public:
    void step(float sideways, float forward, float distance, bool sprint, bool grounded,
              bool allowed, MotionTuning const& tuning, std::array<bool,2> tilt = {true,true}) {
        if (!std::isfinite(sideways) || !std::isfinite(forward) || !std::isfinite(distance)) {
            *this = {};
            return;
        }
        last = now;
        now.lateral = std::lerp(now.lateral, 1.5f*sideways, .3f);
        now.forward = std::lerp(now.forward, -1.6f*forward, .3f);
        stride = std::lerp(stride, std::clamp(4.f*distance, 0.f, 1.f), .4f);
        for (int i=0; i<2; ++i)
            now.lateralGate[i] = std::lerp(now.lateralGate[i], tilt[i] ? 1.f : 0.f, .28f);
        if (!grounded) return;
        float effort = std::min(1.f, std::max(std::hypot(sideways,forward),stride));
        bool running = allowed && sprint && tuning.sprint && tuning.sprintIntensity > 0 &&
                       (forward > .1f || stride > .05f);
        bool walking = allowed && tuning.walk && effort > .02f;
        run.advance(running,std::min(1.f,stride*1.6f),.07f,.35f,6.63f,9.69f,tuning.sprintRate);
        walk.advance(walking,effort,.35f,.6f,5.31f,8.13f,1.f);
        if (!walking && walk.weight <= .001f) {
            walk.weight = walk.velocity = 0;
            now.walking = {};
        }
        for (int i=0; i<2; ++i) {
            auto w = walkTarget(float(walk.phase), smooth(walk.weight)*walk.speed, i==1);
            auto r = sprintTarget(float(run.phase),smooth(run.weight),run.speed,tuning.sprintIntensity,i==1);
            if (!tilt[i]) r.roll = 0.f;
            now.walking[i] = mix(now.walking[i], w, .4f);
            now.sprinting[i] = mix(now.sprinting[i], r, .48f);
        }
        now.runWeight = run.weight;
        now.runSpeed = run.speed;
        // EmptyHandSprintTuningBlend moves towards the inverse sprint blend.
        float target = 1.f - smooth(run.weight)*smooth(run.speed);
        now.emptyWeight += std::clamp(target-now.emptyWeight,-.05f/.12f,.05f/.35f);
    }
    glm::vec2 pendulumOffset() const { return {now.lateral,now.forward}; }
    float emptyWeight(float partial) const {
        return std::lerp(last.emptyWeight,now.emptyWeight,std::clamp(partial,0.f,1.f));
    }
    glm::mat4 sample(float partial, bool left) const {
        if (!(partial >= 0 && partial <= 1)) return glm::mat4{1};
        auto amount = smooth(std::lerp(last.runWeight,now.runWeight,partial)) *
                      smooth(std::lerp(last.runSpeed,now.runSpeed,partial));
        auto p = mix(mix(last.walking[left],now.walking[left],partial),
                     mix(last.sprinting[left],now.sprinting[left],partial),amount);
        auto gate = std::lerp(1.f,std::lerp(last.lateralGate[left],now.lateralGate[left],partial),amount);
        p.yaw *= gate;
        p.roll *= gate;
        p.x *= gate;
        return armTravel(p,std::lerp(last.lateral,now.lateral,partial),
                         std::lerp(last.forward,now.forward,partial),left);
    }
};
} // namespace punchy
