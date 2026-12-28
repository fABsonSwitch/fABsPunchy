#include "Transform.h"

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
        auto const wrist = glm::vec4{.38f, -.36f, -.56f, 1.f};
        auto const point = glm::inverse(base) * wrist;
        auto moved = arm * point;
        check(glm::length(moved - wrist - glm::vec4{p.x, p.y, p.z, 0.f}) < .00001f,
              "wrist pivot stays attached through scaled model rotation");
    });
    bool threw = false;
    try {
        drawWithMotion(stack, p, applied, [] { throw 1; });
    } catch (int) {
        threw = true;
    }
    check(threw && !applied && stack.frames.size() == 1 && stack.frames.back() == base,
          "exception restores matrix and nesting flag");
}
