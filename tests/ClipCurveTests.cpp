#include "ClipCurve.h"

#include <cstdio>
#include <cstdlib>
#include <limits>

namespace {
using glm::vec3;
using namespace punchy::curve;

void check(bool ok, char const* name) {
    if (!ok) {
        std::fprintf(stderr, "FAIL %s\n", name);
        std::exit(1);
    }
    std::printf("PASS %s\n", name);
}

bool near(vec3 a, vec3 b) {
    return std::abs(a.x - b.x) < .00001f && std::abs(a.y - b.y) < .00001f && std::abs(a.z - b.z) < .00001f;
}

Key point(float time, float value, Mode mode = Mode::Linear) {
    return {time, vec3{value}, vec3{value}, mode};
}
}

int main() {
    vec3 const fallback{1.f, 2.f, 3.f}, one{1.f}, zero{0.f};
    check(valid({}) && sample({}, 0.f, fallback) == fallback, "missing channel uses caller default");
    Key constant[]{point(0.f, 0.f)};
    check(sample(constant, -1.f, one) == zero && sample(constant, 10.f, one) == zero,
          "a static zero scale is retained");

    Key split[]{{.5f, one, zero}, {2.5f, {2.f, 4.f, -6.f}, {3.f, 0.f, 1.f}}, {3.f, one, zero}};
    check(valid(split) && sample(split, 0.f, fallback) == one && sample(split, .5f, fallback) == zero,
          "first key changes from pre to post at its timestamp");
    check(sample(split, 1.f, fallback) == vec3{.5f, 1.f, -1.5f},
          "nonuniform timing interpolates each component from post to pre");
    check(near(sample(split, std::nextafter(2.5f, 0.f), fallback), split[1].pre) &&
          sample(split, 2.5f, fallback) == split[1].post &&
          sample(split, 2.75f, fallback) == vec3{2.f, .5f, 1.f}, "interior jump is right continuous");
    check(sample(split, 3.f, fallback) == zero && sample(split, 8.f, fallback) == zero,
          "final post value held without extrapolation");

    Key ease[]{point(0, 0, Mode::OutBack), point(1, 1, Mode::InOutSine), point(2, 2)};
    check(near(sample(ease, .25f, fallback), vec3{.14644661f}) &&
          near(sample(ease, .75f, fallback), vec3{.85355339f}) &&
          sample(ease, 1.25f, fallback) == vec3{1.25f}, "sine ease applies only to the incoming segment");
    ease[1].mode = Mode::OutBack;
    check(near(sample(ease, .5f, fallback), vec3{1.0876975f}) && sample(ease, 1.f, fallback) == one,
          "back easing overshoots and lands exactly");

    Key spline[]{point(0, -2), point(1, 0), point(3, 2, Mode::CatmullRom), point(4, 10)};
    // At the midpoint the tangent correction is ((2 - -2) - (10 - 0)) / 16.
    check(sample(spline, 2.f, fallback) == vec3{.625f}, "Catmull destination uses both neighbors");
    spline[1].mode = Mode::CatmullRom;
    spline[2].mode = Mode::OutBack;
    check(sample(spline, 2.f, fallback) == vec3{.625f}, "Catmull source also selects the spline");
    spline[1].pre = vec3{-15.f};
    spline[2].post = vec3{25.f};
    check(sample(spline, 1.5f, fallback) == vec3{.40625f} && sample(spline, 3.f, fallback) == vec3{25.f},
          "spline tangents stop at discontinuities");
    Key edge[]{point(0, 0), point(1, 1, Mode::CatmullRom)};
    check(sample(edge, .25f, fallback) == vec3{.203125f} &&
          sample(edge, .75f, fallback) == vec3{.796875f}, "two-key spline duplicates missing neighbors");

    float const nan = std::numeric_limits<float>::quiet_NaN();
    float const infinity = std::numeric_limits<float>::infinity();
    check(sample(edge, nan, fallback) == fallback && sample(edge, infinity, fallback) == fallback,
          "invalid sample times use fallback");
    bool rejected = true;
    for (Key bad : {point(0, 1), point(-1, 1), point(nan, 1), point(infinity, 1),
                    Key{1, {1.f, nan, 2.f}, zero}, Key{1, zero, {1.f, 2.f, infinity}},
                    point(1, 1, static_cast<Mode>(99))}) {
        Key invalid[]{point(0, 0), bad};
        rejected &= !valid(invalid) && sample(invalid, -4.f, fallback) == fallback;
    }
    check(rejected, "duplicate, descending and nonfinite keys and invalid modes rejected before lookup");
}
