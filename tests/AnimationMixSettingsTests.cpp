#define PUNCHY_SETTINGS_TEST
#include "../src/Settings.cpp"
#include <cassert>
#include <cstdio>

int main() {
    using namespace punchy;
    using namespace punchy::settings;
    auto c=decode(Json{{"animationPackSelections",{{"kind:sword","heavy"}}},
                       {"animationPackTypeSelections",{{"kind:sword|INSPECT","light"}}},
                       {"mixSpecificForceOverride",{{"specific:minecraft:iron_sword",true}}}});
    assert(c.animationMix.animationPackSelections.at("kind:sword")=="pack:heavy");
    assert(c.animationMix.animationPackTypeSelections.at("kind:sword|inspect")=="pack:light");
    snapshot.store(std::make_shared<Config const>(c));
    mix::Row r;
    r.mode=mix::Row::Pack;
    r.key=r.slot="kind:sword";
    r.options={"punchy_default","pack:heavy","pack:light"};
    r.parent="pack:heavy";
    assert(getMix(&r)==1);
    setMix(&r,2);
    assert(getMix(&r)==2 && read()->animationMix.animationPackTypeSelections.empty());
    r.mode=mix::Row::Type;
    r.key="kind:sword|inspect";
    setMix(&r,1);
    assert(getMix(&r)==1);
    setMix(&r,2);
    assert(getMix(&r)==0);
    r.mode=mix::Row::Force;
    r.key="specific:minecraft:iron_sword";
    assert(getMixForce(&r));
    setMixForce(&r,0);
    assert(!getMixForce(&r));
    Json out=Json::object();
    encode(out,*read());
    auto copy=decode(out);
    assert(copy.animationMix.animationPackSelections==read()->animationMix.animationPackSelections);
    reset(nullptr);
    encode(out,*read());
    assert(out.at("animationPackSelections").empty());
    std::puts("PASS menu callbacks, type selection inheritance, JSON save and reset");
}
