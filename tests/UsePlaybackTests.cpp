#include "UsePlayback.h"
#include <cstdio>
#include <cstdlib>
#include <limits>

namespace {
using namespace punchy;
using Name = std::string_view;
using enum UseKind;
constexpr Selection player{42,0,1,34};
constexpr Name stone = "minecraft:stone";
void check(bool ok, char const* label) {
    std::printf("%s %s\n",ok ? "PASS" : "FAIL",label);
    if (!ok) std::exit(1);
}
bool nearMatrix(glm::mat4 const& a,glm::mat4 const& b) {
    for (int i=0; i<4; ++i) if (!(glm::length(a[i]-b[i]) < .00005f)) return false;
    return true;
}
bool same(clips::Hand const& a,clips::Hand const& b) {
    return nearMatrix(a.arm,b.arm) && nearMatrix(a.item,b.item);
}
void samples(clips::Bank const& bank) {
    struct Example { Name id, name; UseKind kind; float speed; bool left{},dual{}; };
    constexpr Example cases[]{
        {stone,"interact",Block,2.1f}, {"","interact",Entity,2.1f},
        {"minecraft:fire_charge","interact",Block,2.1f},
        {"minecraft:diamond_pickaxe","interact",Block,2.1f},
        {"minecraft:copper_axe","mining_use_foward",Block,1.5f},
        {"minecraft:iron_hoe","mining_use_foward_2",Block,5.5f},
        {"minecraft:wooden_shovel","new_mining_use_digging",Block,2.6f},
        {"minecraft:flint_and_steel","set_fire_right",Block,5.5f,false,true},
        {"minecraft:flint_and_steel","set_fire_left",Entity,5.5f,true,true},
        {"minecraft:shears","shears_right",Entity,2.4f,false,true},
        {"minecraft:shears","shears_left",Block,2.4f,true,true},
        {"minecraft:snowball","throw_item",Air,5.5f},
        {"minecraft:ender_eye","throw_item",Block,5.5f},
    };
    for (auto const& q : cases) {
        UsePlayback s;
        auto pose = s.update(&bank,player,q.id,103,.5f,1,{100,q.kind,q.left});
        auto t = .175f*q.speed;
        check(pose.active && pose.name == q.name && pose.dual == q.dual &&
              std::abs(pose.time-t) < .00005f &&
              same(pose.hand,Traversal::at(bank.clips.at(std::string(q.name)),t,q.left)) &&
              (!q.dual || same(pose.support,Traversal::at(bank.clips.at(std::string(q.name)),t,!q.left))) &&
              pose.meshStarted == q.name.starts_with("shears_") &&
              (pose.supportItem=="minecraft:flint") == q.name.starts_with("set_fire_"),q.name.data());
    }
    bool ok=true;
    for (auto id : {"egg","snowball","ender_pearl","ender_eye","experience_bottle","splash_potion",
                    "lingering_potion","wind_charge"})
        ok &= UsePlayback::select(std::string("minecraft:")+id,Air)=="throw_item";
    check(ok,"throw group");
    check(UsePlayback::select("minecraft:bone_meal",Block,false,true)=="interact" &&
          UsePlayback::select(stone,Block,false,true).empty() &&
          UsePlayback::select("minecraft:bone_meal",Entity,false,true).empty(),"fallback restricted");
    ok = true;
    for (auto id : {"bow","crossbow","trident","iron_spear","fishing_rod","goat_horn","shield","filled_map"})
        ok &= UsePlayback::select(std::string("minecraft:")+id,Air).empty();
    check(ok && UsePlayback::select("epicfight:bokken",Block).empty(),"reserved hands and owners");
}
void transition(clips::Bank& bank) {
    UsePlayback s;
    auto at = [&](int tick, int start, float alpha=0, Selection key=player) {
        return s.update(&bank,key,stone,tick,alpha,1,{start,Block});
    };
    auto old=at(4,0);
    auto now=at(4,4);
    check(now.active && now.time==0 && same(old.hand,now.hand),"continuous repeated use");
    auto mid=at(5,4,.5f);
    check(std::abs(mid.time-.1575f)<.00005f && std::abs(glm::determinant(mid.hand.arm)-1)<.0001f &&
          std::abs(glm::determinant(mid.hand.item)-1)<.0001f,"duplicate event advances with rigid grip");
    check(at(27,4).weight<1 && at(28,4).active && !at(32,4).active,"quarter second release");
    check(!at(33,4).active,"finished snapshot stays consumed");
    check(at(36,36).active,"fresh action");
    auto next=player;
    ++next.slot;
    check(!at(37,36,0,next).active && at(37,37,0,next).active,"slot boundary");
    s.cancel();
    check(!at(38,37,0,next).active,"cancel consumes snapshot");
    check(!at(40,42).active,"future event");
    s={};
    check(!at(30,4).active,"expired confirmed snapshot");
    auto shears="minecraft:shears";
    auto first=s.update(&bank,player,shears,31,.3f,1,{30,Entity});
    auto second=s.update(&bank,player,shears,32,.5f,1,{30,Entity});
    check(first.active && !first.meshStarted && second.meshStarted,"mesh timing");
    s={};
    auto fixed=s.update(&bank,player,stone,1,0,.5f,{0,Block});
    auto scaled=s.update(&bank,player,"minecraft:egg",3,0,.5f,{1,Air});
    check(std::abs(fixed.time-.105f)<.00005f && std::abs(scaled.time-.275f)<.00005f,
          "timeline and global clocks");
    check(!s.update(&bank,player,stone,5,0,std::numeric_limits<float>::quiet_NaN(),{5,Block}).active &&
          !s.update(nullptr,player,stone,6,0,1,{6,Block}).active,"invalid input");
    bank.clips.erase("interact");
    check(!at(7,7).active,"missing clip stays native");
}
}
int main(int argc,char** argv) {
    if (argc != 2) return 2;
    auto bank=punchy::clips::Bank::read(argv[1]);
    samples(bank);
    transition(bank);
}
