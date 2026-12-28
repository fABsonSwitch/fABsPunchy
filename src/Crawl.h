#pragma once
#include "ClipBank.h"

namespace punchy {
struct CrawlPose {
    glm::mat4 arm{1.f}; // Postmultiply the shoulder bind, in local model pixels.
    float weight{}, drop{}; // Exit fade is baked in. Apply drop down the view Y axis in pixels.
    bool active{}, withdraw{};
};

// Punchy 3.2d first-person bank. The only available direction is "crawl".
// CrawlDirections routes missing side/back tracks to this slot. Signed travel
// controls the loop, including reverse playback and pauses against a wall.
class Crawl {
    static float smooth(float u) { return u * u * (3.f - 2.f * u); }
    struct Palm {
        float from{}, target{}, previous{}, progress{};
        float angle(float part) const {
            return std::lerp(from, target, smooth(std::lerp(previous, progress, part)));
        }
        void step(float wanted, bool entering) {
            previous = progress;
            progress = std::min(1.f, progress + .2f);
            if (entering || wanted != target) {
                from = entering ? wanted : angle(1.f);
                target = wanted;
                previous = progress = 0.f;
            }
        }
    };
    Palm palms[2];
    clips::Clip const* clip{};
    float gripSpeed{}, phase{}, lastPhase{}, speed{};
    int airTicks{}, exitTicks{};
    bool running{}, withdrawLeft{};

    // Measure the planted portion of each arm's curve once per bank.
    // In both formats raw Y is lift and raw X/Z are the contact plane.
    static float measure(clips::Clip const& source) {
        float distance{}, elapsed{};
        float const dt = source.length / 240.f;
        for (auto bone : {clips::RightArm, clips::LeftArm}) {
            auto const& keys = source.tracks[bone].position;
            auto prev = curve::sampleValidated(keys, 0.f, glm::vec3{0});
            for (int i = 1; i <= 240; ++i) {
                float const t = std::min(source.length - .0001f, i * dt);
                auto p = curve::sampleValidated(keys, t, glm::vec3{0});
                float travel = std::hypot(p.x - prev.x, p.z - prev.z);
                if (prev.y <= .05f && p.y <= .05f && travel > .0001f) {
                    distance += travel;
                    elapsed += dt;
                }
                prev = p;
            }
        }
        return elapsed > 0.f ? distance / elapsed / 16.f : 0.f;
    }
    void advance(float desired) {
        speed += .6f * (desired - speed);
        if (std::abs(speed) < .00001f) speed = 0.f;
        float const next = phase + speed;
        // Subtract the same turn from both samples for seam-safe interpolation.
        lastPhase = phase - std::floor(next);
        phase = next - std::floor(next);
    }
public:
    // One step per game tick. The bank must stay alive through sample().
    // dx/dz are actual world displacements in blocks. Positive yaw faces -X.
    void step(clips::Bank const* bank, bool crawling, bool onGround, float forward, float strafe,
              float dx, float dz, float yawDegrees, bool rightEmpty, bool leftEmpty) {
        if (!bank) { *this = {}; return; }
        if (!running && !exitTicks && !crawling) return;
        auto it = bank->clips.find("crawl");
        if (it == bank->clips.end() || !(it->second.length > 0.f)) { *this = {}; return; }
        if (clip != &it->second) {
            *this = {};
            clip = &it->second;
            gripSpeed = measure(*clip);
        }
        if (exitTicks && --exitTicks) advance(0.f);
        airTicks = onGround ? 0 : std::min(7, airTicks + 1);
        if (!crawling || !(running ? airTicks <= 6 : onGround)) {
            if (running) {
                running = false;
                exitTicks = 5;
                withdrawLeft = leftEmpty;
            }
            return;
        }
        exitTicks = 0;
        palms[0].step(rightEmpty ? -90.f : 0.f, !running);
        palms[1].step(leftEmpty ? 90.f : 0.f, !running);
        if (!running) lastPhase = phase = speed = 0.f;
        running = true;
        float const yaw = glm::radians(yawDegrees);
        float const travel = dz * std::cos(yaw) - dx * std::sin(yaw);
        float seconds = 0.f;
        if (gripSpeed > .0001f) seconds = travel / gripSpeed;
        else if (std::abs(forward) > .001f || std::abs(strafe) > .001f)
            seconds = .05f * clip->speed * ((travel > 0.f) - (travel < 0.f));
        advance(std::isfinite(seconds) ? seconds / clip->length : 0.f);
    }
    float cycle(float partial) const {
        float const u = std::lerp(lastPhase, phase, std::clamp(partial, 0.f, 1.f));
        return u - std::floor(u);
    }
    CrawlPose sample(float partial, bool left) const {
        if (!running && !exitTicks) return {};
        partial = std::clamp(partial, 0.f, 1.f);
        float const fade = running ? 0.f : smooth((5.f - exitTicks + partial) / 5.f);
        bool const withdraw = !running && left && withdrawLeft;
        float const w = withdraw ? 1.f : 1.f - fade;
        auto const& track = clip->tracks[left ? clips::LeftArm : clips::RightArm];
        float const t = cycle(partial) * clip->length;
        auto const raw = curve::sampleValidated(track.position, t, glm::vec3{0});
        // The supplied legacy clip has only X rotation and unit scale.
        // PunchyAnimationLoader maps its position to (x, -z, -y).
        auto const p = glm::vec3{raw.x, -raw.z, -raw.y};
        float const pitch = curve::sampleValidated(track.rotation, t, glm::vec3{0}).x;
        auto m = glm::translate(glm::mat4{1.f}, p * w);
        m = glm::rotate(m, glm::radians(pitch * w), {1,0,0});
        m = glm::rotate(m, glm::radians(palms[left].angle(partial)), {0,1,0});
        return {m, 1.f - fade, withdraw ? 1.2f * fade : 0.f, true, withdraw};
    }
};
} // namespace punchy
