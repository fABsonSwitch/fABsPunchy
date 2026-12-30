#ifdef NDEBUG
#undef NDEBUG
#endif
#include "../src/HandProfiles.h"
#include "../src/HandHistory.h"
#include "../src/SliderText.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <atomic>
#include <cassert>
#include <chrono>
#include <cmath>
#include <fstream>
#include <limits>
#include <thread>

namespace {
using namespace punchy::profiles;
namespace fs = std::filesystem;
constexpr auto item = Target::Item;
constexpr auto arm = Target::Arm;
constexpr auto line = Target::Line;
constexpr auto id = Scope::Item;
constexpr auto group = Scope::Group;
constexpr auto tag = Scope::Tag;
constexpr auto all = Scope::All;
constexpr auto rod = "minecraft:fishing_rod";
constexpr auto wand = "custom:wand";
constexpr std::array<std::string_view, 3> tags{"#minecraft:tool", "minecraft:tool", "custom:magic"};

bool close(float a, float b) { return std::abs(a - b) < .00001f; }

void typedValues() {
    using namespace punchy::editor;
    ValueClick click;
    assert(!click.press(1,0,0,2000));
    assert(click.press(1,3,-3,2300));
    assert(!click.press(1,0,0,2301));
    assert(!click.press(1,4,0,2302));
    assert(!click.press(2,4,0,2303));
    assert(!click.press(2,4,0,2604));

    SliderText typed;
    EditorKeys keys;
    typed.open(0,.125f);
    assert(typed.visible()=="[0.125]");
    typed.key(VK_OEM_MINUS,keys);
    typed.key(VK_OEM_COMMA,keys);
    assert(!typed.parse());
    typed.key('5',keys);
    assert(typed.parse()==-.5);
    typed.key(VK_HOME,keys);
    typed.key(VK_DELETE,keys);
    assert(typed.parse()==.5);
    typed.key(VK_END,keys);
    typed.key(VK_BACK,keys);
    assert(!typed.parse());
    keys.key(VK_LCONTROL,true);
    typed.key('A',keys);
    keys.key(VK_LCONTROL,false);
    typed.key(VK_NUMPAD2,keys);
    typed.key(VK_DECIMAL,keys);
    typed.key('0',keys);
    typed.key('E',keys);
    typed.key(VK_SUBTRACT,keys);
    typed.key('2',keys);
    assert(typed.parse()==.02);
    typed.key(VK_LEFT,keys);
    keys.key(VK_SHIFT,true);
    typed.key(VK_END,keys);
    keys.key(VK_SHIFT,false);
    typed.key('1',keys);
    assert(typed.parse()==.2);
    typed.open(1,.125f);
    typed.key('9',keys);
    typed.key('0',keys);
    keys.key(VK_CONTROL,true);
    typed.key('Z',keys);
    assert(typed.text=="9" && typed.caret==1);
    typed.key('Z',keys);
    assert(typed.text=="0.125" && typed.caret==1 && typed.anchor==1);
    typed.key(VK_LEFT,keys);
    typed.key(VK_DELETE,keys);
    assert(typed.text.empty());
    typed.key('Z',keys);
    typed.key(VK_RIGHT,keys);
    typed.key(VK_BACK,keys);
    assert(typed.text.empty());
    keys.key(VK_CONTROL,false);
    for(int i=0;i<32;++i){typed.key('5',keys);typed.key(VK_BACK,keys);}
    assert(typed.history.size()==50);
    typed.open(1,0);
    assert(typed.history.empty());
    for(int k=0;k<24;++k)typed.key('9',keys);
    assert(typed.text.size()==16);
    typed.close();
    assert(typed.field==-1);
}

void editorHistory() {
    using namespace punchy::editor;
    EditorKeys keys;
    assert(keys.key('Y',true)==EditorKeys::None);
    keys.key(VK_LCONTROL,true);
    assert(keys.key('Z',true)==EditorKeys::Undo);
    assert(keys.key('Z',false)==EditorKeys::None);
    assert(keys.key('Y',true)==EditorKeys::Redo);
    keys.key(VK_RSHIFT,true);
    assert(keys.key('Z',true)==EditorKeys::Redo);
    keys.key(VK_SHIFT,false);
    assert(keys.key('Z',true)==EditorKeys::Undo);
    keys.key(VK_RMENU,true);
    assert(keys.key('Z',true)==EditorKeys::None);
    keys.key(VK_MENU,false);
    keys.key(VK_CONTROL,false);
    assert(!keys.ctrl()&&!keys.shift());
    auto angles=range(item,3);
    assert(sliderValue(-.25,angles)==0 && sliderValue(.25,angles)==.5f);
    assert(sliderKey(0,angles,VK_RIGHT,true)==5 && sliderKey(0,angles,VK_LEFT,false)==-.5f);
    assert(sliderKey(0,angles,VK_PRIOR,false)==36 && sliderKey(0,angles,VK_NEXT,true)==-36);
    assert(sliderKey(0,angles,VK_HOME,false)==-180 && sliderKey(0,angles,VK_END,false)==180);

    History journal;
    auto edit=[&](int value, std::uint64_t stamp) {
        journal.begin(item,id,wand,false,3);
        assert(set(item,id,wand,false,3,float(value)));
        journal.commit(stamp);
    };
    edit(1,1); edit(2,1000); edit(3,2000);
    assert(journal.count==2 && journal.step(false));
    assert(get(item,id,wand,false)[3]==2);
    assert(journal.step(false) && !dirty());
    assert(!journal.step(false) && journal.step(true) && journal.step(true));
    assert(get(item,id,wand,false)[3]==3 && !journal.step(true));
    journal.begin(item,id,wand,true);
    assert(mirror(item,id,wand,false));
    journal.commit(2001);
    assert(journal.step(false) && get(item,id,wand,true)==identity);
    assert(get(item,id,wand,false)[3]==3);
    assert(journal.step(true) && get(item,id,wand,true)[3]==3);
    journal.begin(item,id,wand,false);
    assert(reset(item,id,wand,false));
    journal.commit(2002);
    assert(journal.step(false) && get(item,id,wand,false)[3]==3);
    journal.begin(arm,group,"my_group",false,1);
    assert(set(arm,group,"my_group",false,1,.1f));
    assert(set(arm,group,"my_group",false,1,.4f));
    assert(!journal.step(false));
    journal.commit(2003);
    assert(!journal.step(true) && journal.step(false));
    assert(get(arm,group,"my_group",false)==identity && get(item,id,wand,false)[3]==3);
    cancel();
    assert(!journal.step(false) && !dirty()); // stale history cannot replace a reverted profile
    assert(!restoreRow(item,id,wand,false,identity,Values{})); // zero scale
    Values invalid=identity;
    invalid[3]=1;
    assert(!restoreRow(arm,all,"",false,identity,invalid)); // global arm rotation
    invalid[3]=std::numeric_limits<float>::quiet_NaN();
    assert(!restoreRow(item,id,wand,false,identity,invalid));

    for(int i=1;i<=60;++i)edit(i,1000ull*i);
    assert(journal.count==50);
    for(int i=0;i<50;++i)assert(journal.step(false));
    assert(!journal.step(false) && get(item,id,wand,false)[3]==10);
    journal.clear();
    assert(!journal.step(true));
    cancel();
}

void limitsAndScope() {
    assert(read()->empty() && !dirty());
    assert(read()->resolve(wand, false) == Pose{});
    assert(!editable(item, id, -1) && !editable(item, id, 10));
    assert(editable(item, all, 9) && editable(arm, all, 6));
    assert(!editable(arm, all, 3) && editable(arm, group, 5));
    assert(!editable(arm, id, 7) && !editable(line, tag, 1));
    assert(!set(line, all, rod, false, 0, .1f));
    assert(!set(line, id, wand, false, 0, .1f));
    assert(!set(item, id, "", false, 0, .1f));
    assert(!set(item, id, "bad:id:key", false, 0, .1f));
    assert(!set(item, tag, "#", false, 0, .1f));
    assert(!set(arm, group, "", false, 0, .1f));
    assert(!set(arm, id, wand, false, 0, std::numeric_limits<float>::infinity()));
    assert(!set(arm, id, wand, false, 0, std::numeric_limits<float>::quiet_NaN()));
    assert(!reset(item, id, wand, false, -2));
    assert(!dirty());
    assert(set(arm, id, "", false, 2, .148f));
    assert(close(read()->resolve("", false).arm[2], .15f));
    assert(set(item, all, "", false, 2, 55));
    assert(read()->resolve("", false).item == identity);
    assert(read()->resolve(wand, false).item[2] == 2);
    assert(set(item, id, wand, false, 6, 0));
    assert(get(item, id, wand, false)[6] == .1f);
    assert(set(item, id, wand, false, 4, 180.7f));
    assert(get(item, id, wand, false)[4] == 180);
    assert(set(item, id, wand, false, 7, -1.1f));
    assert(get(item, id, wand, false)[7] == -1);
    assert(set(line, id, rod, false, 0, -40));
    assert(set(line, id, rod, false, 1, .078f));
    assert(set(line, id, rod, false, 3, 800));
    assert(set(line, id, rod, false, 4, 23.2f));
    assert(set(line, id, rod, false, 6, 0));
    auto v = get(line, id, rod, false);
    assert(v[0] == -32 && v[1] == .1f && v[3] == 720 && v[4] == 23 && v[6] == .01f);
    assert(mirror(line, id, rod, false));
    auto mirrored = read()->resolve(rod, true).line;
    assert(mirrored[0] == 32 && mirrored[4] == -23 && mirrored[6] == .01f);
    cancel();
    assert(!dirty() && read()->empty());
}

void mirrorAndReset() {
    Values expected{.1f, .2f, .3f, 4, 5.5f, 6, 1.5f, .8f, .9f, 1};
    for (int i = 0; i < 10; ++i) assert(set(item, id, wand, true, i, expected[i]));
    assert(mirror(item, id, wand, true));
    assert(get(item, id, wand, true) == expected);
    for (int i : {0, 4, 5, 7}) expected[i] *= -1;
    assert(get(item, id, wand, false) == expected);
    assert(reset(item, id, wand, true, 6));
    assert(get(item, id, wand, true)[6] == 1);
    assert(reset(item, id, wand, true));
    assert(dirty());
    assert(mirror(item, id, wand, true));
    assert(!dirty() && read()->empty());
}

void layers() {
    auto old = read();
    assert(set(item, all, "ignored", false, 0, .1f));
    assert(set(item, group, "Tool", false, 0, .2f));
    assert(set(item, tag, "#minecraft:tool", false, 0, .3f));
    assert(set(item, tag, "custom:magic", false, 0, .4f));
    assert(set(item, id, wand, false, 0, .5f));
    assert(set(item, all, "", false, 6, .5f));
    assert(set(item, group, "Tool", false, 6, .4f));
    assert(set(item, id, wand, false, 6, 2.f));
    assert(set(arm, group, "Tool", true, 3, 12.f));
    assert(set(arm, id, "fishing_rod", true, 5, 45));
    assert(set(line, id, rod, true, 2, 7.05f));
    auto snap = read();
    assert(dirty() && !snap->empty() && old->empty());
    auto pose = snap->resolve(wand, false, "Tool", tags);
    assert(close(pose.item[0], 1.5f) && close(pose.item[6], .9f));
    assert(pose.arm == identity && pose.line == identity);
    assert(snap->resolve(wand, true, "Tool", tags).arm[3] == 12);
    assert(snap->resolve(wand, true, "Tool", tags).item == identity);
    assert(close(snap->resolve(rod, false, "Tool").item[0], .3f));
    assert(snap->resolve(rod, false, "Tool").item[6] == .1f);
    assert(snap->resolve(rod, true).line[2] == 7.05f);
    assert(snap->resolve(rod, true).arm[5] == 45);
}

void persistence(fs::path const& dir) {
    auto file = dir / "hand_profiles.json";
    assert(!fs::exists(file));
    auto snap = read();
    assert(save() && !dirty() && fs::exists(file));
    assert(reset(item, all, {}, false));
    assert(dirty());
    cancel();
    assert(!dirty() && read() == snap);
    assert(reset(item, id, wand, false));
    stop();
    assert(!dirty() && read()->empty());
    assert(!save() && !set(item, id, wand, false, 0, .1f));
    assert(start(dir) && read()->scopes == snap->scopes);
    assert(reset(arm, id, rod, true));
    // A reader that denies deletion prevents replacement. The saved file and draft must both survive.
    HANDLE guard = CreateFileW(file.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    assert(guard != INVALID_HANDLE_VALUE);
    assert(!save() && dirty() && read()->resolve(rod, true).arm == identity);
    assert(CloseHandle(guard));
    auto backup = read();
    cancel();
    assert(read()->scopes == snap->scopes);
    assert(reset(arm, id, rod, true) && read()->scopes == backup->scopes);
    assert(save());
    stop();
    assert(start(dir) && read()->resolve(rod, true).arm == identity);
    assert(read()->resolve(rod, true).line[2] == 7.05f);
    assert(set(arm, id, rod, true, 1, .5f));
    std::ofstream(file) << "external edit";
    assert(!save() && dirty());
    stop();
    assert(!start(dir) && read()->empty() && !save());
    assert(fs::file_size(file) == 13);
    std::ofstream(file) << R"({"version":2,"profiles":[]})";
    assert(!start(dir));
    std::ofstream(file) << R"({"version":1,"profiles":[{"scope":"item","target":"arm","key":"custom:wand","off":false,"values":[0,0,0,0,0,0,1,0,1,0]}]})";
    assert(!start(dir));
    fs::remove(file);
}

void snapshots(fs::path const& dir) {
    assert(start(dir));
    std::atomic<bool> done{};
    std::thread render([&] {
        while (!done.load()) {
            auto snap = read();
            auto v = snap->resolve(wand, false).arm;
            assert(v[6] == 1 && (v[0] == 0 || v[0] == 1));
            assert(v == snap->resolve(wand, false).arm);
        }
    });
    for (int i = 0; i < 500; ++i) assert(set(arm, id, wand, false, 0, float(i % 2)));
    done.store(true);
    render.join();
    stop();
}
} // namespace

int main() {
    auto dir = fs::current_path() / ("profiles-test-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    assert(fs::create_directory(dir));
    assert(punchy::profiles::start(dir));
    typedValues();
    editorHistory();
    limitsAndScope();
    mirrorAndReset();
    layers();
    persistence(dir);
    snapshots(dir);
    assert(fs::remove(dir));
}
