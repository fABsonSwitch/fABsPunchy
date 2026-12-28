#include "Transform.h"
#include "ClipView.h"
#include "SupportCheck.h"

#include <cstdio>
#include <cstdlib>
#include <vector>

namespace {
struct TestStack {
    std::vector<glm::mat4> frames;
    std::vector<glm::mat4>* stack = &frames;
    struct Scope {
        TestStack& owner;
        ~Scope() { owner.frames.pop_back(); }
    };
    Scope push(bool) {
        frames.push_back(frames.back());
        return {*this};
    }
    struct Matrix { glm::mat4* _m; };
    Matrix getTop() { return {&frames.back()}; }
};

void check(bool ok, char const* name) {
    if (!ok) {
        std::fprintf(stderr, "FAIL %s\n", name);
        std::exit(1);
    }
    std::printf("PASS %s\n", name);
}
}

int main() {
    using namespace punchy;
    bool anchored = true;
    for (int angle = -360; angle <= 360; angle += 5) {
        glm::vec4 wrist{-.675f,-.55f,.96f,1.f};
        glm::vec4 elbow{-.90f,-.99f,.42f,1.f};
        auto arm = wristMatrix({-.25f,.17f,.05f,15.f,12.f,float(angle)});
        auto corrected = clips::anchorSleeve(arm);
        anchored &= glm::length(corrected * wrist - arm * wrist) < .00001f;
        auto sleeve = glm::normalize(glm::vec3(corrected * (elbow - wrist)));
        anchored &= glm::dot(sleeve, glm::normalize(glm::vec3(elbow - arm * wrist))) > .9999f;
    }
    check(anchored, "sleeve follows the shoulder without moving the grip through two turns");
    bool framed = true;
    for (float step : {-2.f, -.5f, 0.f, .5f, 2.f}) {
        auto arm = wristMatrix({step,step,step,40.f,30.f,15.f});
        auto grip = glm::translate(arm, {0,.02f,.03f});
        auto fit = clips::frameInspection({arm,grip});
        glm::vec4 w{-.675f,-.55f,.96f,1.f};
        auto target = fit.arm * w;
        framed &= target.x >= -.816f && target.x <= .066f && target.z >= .839f && target.z <= 1.271f;
        framed &= glm::length((fit.item * w - target) - (grip * w - arm * w)) < .00001f;
        framed &= glm::mat3(fit.item) == glm::mat3(grip);
        auto baseBone = clips::firstPersonFrame() * glm::mat3(glm::scale(glm::mat4(1), {1,-1,1})) *
                        clips::boneBasis({95,-45,115});
        auto offset = clips::itemBonePose(fit).shift;
        auto moved = glm::mat3(fit.arm) * baseBone * offset * .05859375f;
        framed &= glm::length(moved - glm::vec3(fit.item * w - target)) < .00001f;
        auto support = clips::supportBonePose(arm, arm);
        framed &= glm::length(support.shift - glm::vec3{-13.5f,-10.f,12.f}) < .0001f;
        framed &= glm::length(support.turn) < .0001f;
        auto local = clips::itemBoneRotation(fit);
        auto tool = clips::mountedPose(fit, true);
        constexpr glm::vec3 palm{-.35f,-1.75f,1.45f};
        framed &= glm::length(tool.shift + clips::boneBasis(tool.turn)*palm - offset - palm) < .00001f;
        framed &= clips::mountedPose(fit, false).shift == offset;
        auto nested = glm::mat3(fit.arm) * baseBone * clips::boneBasis(local);
        auto desired = glm::mat3(fit.item) * baseBone;
        for (int i = 0; i < 3; ++i)
            framed &= glm::length(nested[i] - desired[i]) < .00001f;
    }
    check(framed, "projection preserves spin and hand contact across long reaches");
    bool independent = true;
    auto model = support_test::playerBone({14,-9,3}) * clips::firstPersonFrame();
    for (int i = -180; i <= 180; i += 5) {
        auto main = wristMatrix({-.2f,.14f,.01f,42.f,-22.f,float(i)});
        auto off = wristMatrix({.04f,-.01f,.12f,float(-i),float(i/2),18.f}, true);
        independent &= support_test::follows(main, off, model, {.02f,-.18f,.06f});
    }
    check(independent, "main arm rotation and view sway leave the supporting arm on its own track");
    check(glm::length(clips::itemBoneRotation({})) < .0001f, "resting grip leaves the attachment unchanged");
    TestStack stack;
    bool applied = false;
    int calls = 0;
    Pose p{.01f, -.07f, .02f, 3.f, 9.f, -11.f};
    drawWithMotion(stack, p, applied, [&] { ++calls; });
    check(calls == 1 && !applied && stack.frames.empty(), "empty stack draws once without a push");
    auto base = glm::scale(glm::mat4{1.f}, glm::vec3{.0625f});
    stack.frames.push_back(base);
    drawWithMotion(stack, {}, applied, [&] {
        check(!applied && stack.frames.size() == 1, "neutral pose bypasses transform");
    });
    glm::mat4 arm{1.f};
    drawWithMotion(stack, p, applied, [&] {
        arm = stack.frames.back();
        check(applied && stack.frames.size() == 2 && arm != base, "arm transform enters scope");
        drawWithMotion(stack, p, applied, [&] {
            check(stack.frames.size() == 2 && arm == stack.frames.back(), "nested item inherits one transform");
        });
    });
    check(!applied && stack.frames.size() == 1 && stack.frames.back() == base, "matrix restored");
    drawWithMotion(stack, p, applied, [&] {
        check(stack.frames.back() == arm, "separate item draw has identical grip");
        auto const wrist = glm::vec4{-.675f, -.55f, .96f, 1.f};
        auto const point = glm::inverse(base) * wrist;
        auto moved = arm * point;
        check(glm::length(moved - wrist - glm::vec4{-p.x, p.y, -p.z, 0.f}) < .00001f,
              "wrist pivot stays attached through scaled model rotation");
    });
    auto left = forSide(p, true);
    drawWithMotion(stack, left, applied, [&] {
        auto const wrist = glm::vec4{.675f, -.55f, .96f, 1.f};
        auto moved = stack.frames.back() * (glm::inverse(base) * wrist);
        check(glm::length(moved - wrist - glm::vec4{-left.x, left.y, -left.z, 0.f}) < .00001f,
              "offhand rotation uses the left wrist pivot");
        auto mirror = glm::scale(glm::mat4{1.f}, glm::vec3{-1.f, 1.f, 1.f});
        auto expected = mirror * arm * mirror;
        bool matches = true;
        for (int i = 0; i < 4; ++i)
            matches &= glm::length(stack.frames.back()[i] - expected[i]) < .00001f;
        check(matches, "mirrored rotations and translations preserve blade alignment");
    }, true);
    check(!applied && stack.frames.size() == 1 && stack.frames.back() == base, "offhand restores stack");
    for (float brace : {.01f, .5f, 1.f}) {
        auto local = supportOffset(p, brace);
        auto anchor = wristMatrix(p) * glm::vec4{-(5.f + local.x) * .05859375f,
            (local.y - 2.f) * .05859375f - .205f, local.z * .05859375f, 1.f};
        check(std::abs(anchor.y + 1.48f - .57f * brace) < .00001f &&
              std::abs(anchor.x - .38f + .2f * brace) < .00001f,
              "inspection keeps free shoulder below the frame");
    }
    bool threw = false;
    try {
        drawWithMotion(stack, p, applied, [] { throw 1; });
    } catch (int) {
        threw = true;
    }
    check(threw && !applied && stack.frames.size() == 1 && stack.frames.back() == base,
          "exception restores matrix and nesting flag");
}
