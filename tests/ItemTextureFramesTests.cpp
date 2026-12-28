#include "../src/ItemTextureFrames.h"
#include <cassert>
#include <initializer_list>
#include <sstream>

using punchy::models::ItemTextureFrames;

static ItemTextureFrames load(std::initializer_list<unsigned> words) {
    std::string bytes;
    for (auto word : words) {
        bytes += char(word & 255);
        bytes += char(word >> 8);
    }
    std::istringstream in(bytes);
    return ItemTextureFrames::read(in);
}

static bool rejected(std::initializer_list<unsigned> words) {
    try { load(words); }
    catch (std::runtime_error const&) { return true; }
    return false;
}

int main() {
    auto still = load({0});
    assert(!still.period() && still.at(100).v(.7f) == .7f);
    auto blink = load({2,1,2,0,0,2,1,90});
    assert(blink.period() == 92 && !blink.needsInterpolation());
    assert(blink.at(-1).v(0) == 0 && blink.at(1).v(1) == .5f);
    assert(blink.at(2).v(.5f) == .75f && blink.at(91).v(0) == .5f && blink.at(92).v(0) == 0);
    auto grid = load({2,2,2,1,3,65535,1,65535});
    assert(grid.period() == 131070 && grid.needsInterpolation());
    assert(grid.at(0).u(.5f) == .75f && grid.at(65535).v(0) == 0);
    assert(rejected({1,1,1,0,0}) && rejected({1,1,1,0,0,0}) && rejected({1,1,1,0,1,1}));
    assert(rejected({257,1,1,0}) && rejected({1,0,1,0}) && rejected({1,65535,65535,0}));
}
