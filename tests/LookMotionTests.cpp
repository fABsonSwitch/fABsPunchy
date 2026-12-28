#include "LookMotion.h"
#include <cstdio>
#include <cstdlib>
#include <limits>

using namespace punchy;

namespace {
void check(bool ok, char const* message) {
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", message);
    if (!ok) std::exit(1);
}
bool near(float a, float b) { return std::abs(a - b) < .00001f; }
}

int main() {
    LookMotion idle;
    idle.step(172.f, 0.f, 0.f);
    auto rest = idle.sample(1.f, true, true, false);
    check(near(rest.pitch, -.4374785f) && rest.x == 0.f, "first tick idle ramp and radians to degrees");
    check(idle.sample(1.f, false, true, false) == Pose{} && idle.sample(1.f, true, false, false) == Pose{},
          "idle and physics switches");
    LookMotion half;
    half.step(0.f, 0.f, .1f);
    check(near(half.sample(1.f, true, true, false).pitch, rest.pitch * .5f), "idle fades with input intent");
    LookMotion camera;
    camera.step(179.f, 0.f, .2f);
    check(camera.sample(1.f, true, true, false) == Pose{}, "first sample has no turn impulse");
    camera.step(-169.f, 6.f, .2f);
    auto turn = camera.sample(1.f, false, true, false);
    auto left = camera.sample(1.f, false, true, true);
    // +12 degrees of yaw and +6 of pitch. Six 1/120 s steps produce
    // -0.009794607 radians of arm lag on top of -0.0324 radians at the root.
    check(near(turn.yaw, 2.417573f) && near(turn.pitch, 1.424516f) && near(turn.roll, -.515662f),
          "wrapped turn, tilt smoothing and arm spring");
    check(near(turn.yaw, left.yaw) && near(turn.roll, left.roll) && turn.z != left.z,
          "both wrists rotate with the same camera around distinct pivots");
    auto middle = camera.sample(.5f, false, true, false);
    check(near(middle.yaw, turn.yaw * .5f) && near(middle.pitch, turn.pitch * .5f) &&
          camera.sample(1.f, false, true, false) == turn, "interpolation never advances the simulation");
    check(camera.sample(1.f, true, false, false) == Pose{}, "arm physics off suppresses camera motion");
    camera.step(-169.f, 6.f, .2f);
    check(camera.sample(0.f, false, true, false) == turn, "render continuity across a tick");
    for (int i = 0; i < 80; ++i) camera.step(-169.f, 6.f, .2f);
    auto settled = camera.sample(1.f, true, true, false);
    check(near(settled.yaw, 0.f) && near(settled.pitch, 0.f) && near(settled.y, 6.f * .01105f / 16.f),
          "turn settles while absolute pitch height stays in blocks");
    auto nan = std::numeric_limits<float>::quiet_NaN();
    check(camera.sample(nan, true, true, false) == Pose{}, "invalid partial frame");
    camera.step(nan, 0.f, 0.f);
    camera.step(92.f, 0.f, 1.f);
    check(camera.sample(1.f, true, true, false) == Pose{}, "invalid rotation resets the prior look direction");
}
