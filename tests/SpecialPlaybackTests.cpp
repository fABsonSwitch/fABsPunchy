#include "SpecialRoute.h"
#include "StrikeSelection.h"
#include <cstdio>
#include <cstdlib>

namespace {
using namespace punchy;
using S=SpecialPlayback;
using enum S::Action;
using Name=std::string_view;
constexpr Selection player{1,0,2,400};
constexpr Name bow="minecraft:bow", crossbow="minecraft:crossbow", shield="minecraft:shield";
constexpr Name trident="minecraft:trident", rod="minecraft:fishing_rod", spear="minecraft:iron_spear";
void check(bool yes,char const* label) {
    std::printf("%s %s\n",yes?"PASS":"FAIL",label);
    if (!yes) std::exit(1);
}
bool close(float a,float b) {return std::abs(a-b)<.0001f;}
bool same(glm::mat4 const& a,glm::mat4 const& b) {
    for (int i=0;i<4;++i) if (!(glm::length(a[i]-b[i])<.00005f)) return false;
    return true;
}
bool good(clips::Hand const& h) {
    return close(glm::determinant(h.arm),1.f) && close(glm::determinant(h.item),1.f);
}
void integration(clips::Bank& bank) {
    SpecialRoute route;
    SpecialRoute::Input in;
    in.key=player;
    in.id=rod;
    auto frame=[&](int tick) { return route.update(&bank,in,tick,.5f,1); };
    check(!frame(0).active,"rod initial state");
    in.cast=true;
    auto cast=frame(1);
    check(cast.name=="throw_fishing_rod" && frame(2).time>cast.time,"cast once on observed hook appearance");
    in.cast=false;
    check(frame(3).name=="pull_fishing_rod","reel on hook disappearance");
    in.key.slot++;
    in.cast=true;
    check(!frame(4).active,"no rod transition across selected slot");
    in.cast=false;
    check(!frame(10).active,"no stale action after skipped frames");
    in={};
    in.id=bow;
    in.key=player;
    in.usingItem=true;
    auto draw=frame(11);
    check(draw.dual && !draw.left && draw.supportItem=="minecraft:arrow","mainhand draw with temporary prop");
    draw=frame(14);
    check(same(SpecialRoute::itemFrame(draw,bow,false),
               Traversal::pivotGrip(draw.hand,{-.05f,.05f,-.01f},false)),"actual bow pivot");
    in.blocked=true;
    check(!frame(15).active,"blocked hand clears use");
    in.blocked=false;
    in.usingItem=false;
    check(!frame(16).active,"no stale shot on provider release");
    in.id="minecraft:iron_sword";
    in.off=shield;
    in.offId=10;
    in.blocking=true;
    auto guard=frame(17);
    check(guard.action==Guard && guard.left && !guard.dual &&
          !same(frame(21).hand.arm,glm::mat4{1}),"offhand native guard uses actual left track");
    in.blocking=false;
    in.sneaking=true;
    check(frame(22).active && frame(26).active && frame(29).active,"crouch retains guard during blocking gap");
    in.sneaking=false;
    check(frame(30).active && frame(33).active && !frame(35).active,"guard release fade");
    in.id=shield;
    in.blocking=true;
    check(!frame(36).left && frame(36).action==Guard,"main shield wins unqualified guard");
    in.offUse=in.usingItem=true;
    check(frame(37).left && frame(37).action==Guard,"active slot selects offhand guard");
    in={};
    in.id=crossbow;
    in.key=player;
    in.quickCharge=3;
    in.usingItem=true;
    frame(38);
    frame(42);
    auto load=frame(45);
    check(load.action==Load && load.meshStarted && close(load.time,.9375f),"native Quick Charge III");
    in.charged=true;
    in.usingItem=false;
    frame(46);
    in.charged=false;
    auto shot=frame(47);
    check(shot.action==Shot && frame(48).time>shot.time,"one shot on loaded to empty");
    in.id=trident;
    in.key.item++;
    in.usingItem=true;
    in.loyalty=true;
    in.elapsed=11;
    check(frame(49).action==Aim,"native item-in-use duration");
    in.id="";
    in.key.item=-1;
    in.usingItem=false;
    check(frame(50).name=="use_trident_throw_loyalty","same-slot launch after native removal");
    in.id=spear;
    in.key.item=400;
    in.usingItem=true;
    in.elapsed=124;
    check(frame(51).hideItem && frame(51).stage==3,"third spear stage exposed to renderer");
    in.id="minecraft:spyglass";
    in.key.item++;
    check(frame(52).hideHands,"zoom stays native");
}
void shieldAndView(clips::Bank& bank) {
    for (bool off:{false,true}) {
        SpecialRoute route;
        SpecialRoute::Input in;
        in.key=player;
        in.id=off ? "minecraft:iron_sword" : shield;
        in.off=off ? shield : Name{};
        in.offId=off ? 42 : -1;
        in.useHeld=true;
        auto at=[&](int tick) { return route.update(&bank,in,tick,.5f,1); };
        check(!at(0).active,"holding Use cannot start an unconfirmed guard");
        in.blocking=true;
        auto raised=at(1);
        check(raised.action==Guard && raised.left==off,"confirmed block owns the shield hand");
        in.blocking=false;
        if (off) ++in.key.slot;
        check(at(4).action==Guard && at(8).weight==1 && at(10).left==off,
              "held Use preserves the same guard through timer gaps");
        in.useHeld=false;
        check(at(11).active && at(14).weight<1 && !at(16).active,"guard releases in five ticks");
        in.useHeld=in.blocking=true;
        check(at(17).action==Guard,"second block begins");
        in.blocking=false;
        if (off) in.off={};
        else ++in.key.slot;
        check(!at(18).active,"held Use cannot carry a guard into a new slot");
    }
    SpecialRoute route;
    SpecialRoute::Input in;
    in.key=player;
    in.off=shield;
    in.offId=42;
    in.blocking=true;
    auto frame=[&](int tick){return route.update(&bank,in,tick,0,1);};
    in.id="minecraft:empty_map";
    check(frame(0).action==Guard,"empty map model can accompany a shield");
    in.id="minecraft:filled_map";
    check(!frame(1).active,"live map keeps native drawing when blocking");
    in.id="minecraft:map";
    check(!frame(2).active,"map alias keeps native drawing");
    in.id="minecraft:spyglass";
    in.blocking=false;
    auto idle=frame(3);
    check(!idle.active && !idle.hideHands && !SpecialRoute::nativeZoom(false,{}) &&
          !SpecialRoute::nativeZoom(false,bow),"idle spyglass and other items do not engage zoom");
    check(SpecialRoute::nativeZoom(true,{}) && SpecialRoute::nativeZoom(false,in.id),
          "camera scope and active spyglass independently retain the native zoom pass");
}
void shieldImpact(clips::Bank& bank) {
    for (bool off:{false,true}) {
        SpecialRoute route,plain;
        SpecialRoute::Input in;
        in.key=player;
        in.id=off ? "minecraft:iron_sword" : shield;
        in.off=off ? shield : Name{};
        in.offId=off ? 42 : -1;
        in.blocking=true;
        auto hit=[&](int tick,float partial,bool flag) {
            in.shieldHit=false;
            auto base=plain.update(&bank,in,tick,partial,1);
            in.shieldHit=flag;
            auto p=route.update(&bank,in,tick,partial,1);
            if (!same(base.hand.arm,p.hand.arm) || p.left!=base.left || p.action!=base.action)
                check(false,"shield impact must leave the player's actual arm and active hand unchanged");
            auto frame=base.hand.arm*armFrame(off);
            return glm::inverse(frame)*p.hand.item*glm::inverse(base.hand.item)*frame;
        };
        auto neutral=glm::mat4{1};
        check(same(hit(1,0,false),neutral) && same(hit(5,0,true),neutral),
              "guard and first impact instant are neutral");
        auto rising=hit(5,.75f,true);
        auto half=hit(6,0,true);
        if (off) ++in.key.slot;
        auto peak=hit(7,0,true);
        float weight=-peak[3].z/(16.f*.12f);
        check(weight>=.95f && weight<=1.05f && std::abs(half[3].z)<1.02f &&
              std::abs(rising[3].z)<std::abs(half[3].z) && std::abs(rising[3].z)>.5f,
              "shield impact rises over two ticks with partial time and bounded jitter");
        auto expected=glm::translate(neutral,glm::vec3{0,-.02f,-.12f}*16.f*weight);
        expected=glm::rotate(expected,glm::radians(-18.f*weight),{1,0,0});
        expected=glm::rotate(expected,glm::radians((off?-4.f:4.f)*weight),{0,0,1});
        check(same(peak,expected) && same(peak,hit(7,0,true)),
              "impact is applied once before the shield display with mirrored roll");
        check(!same(hit(9,.5f,true),neutral) && same(hit(10,0,true),neutral) &&
              same(hit(12,.5f,true),neutral),"a latched hit flag cannot repeat the five-tick impact");
        check(same(hit(13,0,false),neutral) && !same(hit(14,.8f,true),neutral),
              "next genuine hit retriggers after the native flag clears");
        if (off) ++in.offId;
        else ++in.key.slot;
        check(same(hit(15,0,true),neutral),"replacement shield cannot inherit an earlier impact");
        in.blocking=false;
        in.useHeld=true;
        check(same(hit(16,0,false),neutral) && same(hit(17,.5f,true),neutral),
              "input-only retention cannot confirm a fresh hit");
    }
}
void recoil(clips::Bank& bank) {
    for (bool off:{false,true}) {
        SpecialRoute route;
        SpecialRoute::Input q;
        q.key=player;
        q.id=off?"minecraft:iron_sword":shield;
        q.off=off?shield:Name{};
        q.offId=off?42:-1;
        q.blocking=true;
        auto at=[&](int tick,float alpha){return route.update(&bank,q,tick,alpha,1);};
        check(!at(3,.5f).rootImpulse,"raising alone cannot cause recoil");
        q.shieldHit=true;
        auto first=at(4,.5f);
        check(close(first.rootImpulse,.05625f) && close(at(4,.5f).rootImpulse,first.rootImpulse),
              "shield recoil follows the half-tick spring with no double integration");
        auto own=SpecialRoute::impactRoot(first,off),other=SpecialRoute::impactRoot(first,!off);
        check(close(own[3].z,-.05625f*5.f/16.f) && close(other[3].z,own[3].z*.6f) &&
              close(own[1].z,std::sin(-.05625f*.5f)) && close(glm::determinant(own),1.f),
              "root rotates around X and shifts both grips in model pixels");
        auto grip=glm::inverse(first.hand.arm)*first.hand.item;
        check(same(grip,glm::inverse(own*first.hand.arm)*own*first.hand.item),
              "root kick leaves the shield's separate local tilt intact");
        double x{},v{10};
        bool exact=true;
        for (int t=4;t<80;++t) {
            q.shieldHit=t<12 || t==17;
            if (t==17) v+=10;
            auto previous=x;
            v+=(-60*x-15.5*v)*.05;
            x+=v*.05;
            if (std::abs(x)<.0001 && std::abs(v)<.0001) x=v=0;
            auto p=at(t,.7f);
            exact &= close(p.rootImpulse,float(std::lerp(previous,x,.7)));
        }
        check(exact && !at(80,.7f).rootImpulse,
              "76 shield ticks match two confirmed impulses through settling");
        q.shieldHit=true;
        check(at(81,.5f).rootImpulse>0,"subsequent impact restarts the spring");
        if (off) ++q.offId;
        else ++q.key.slot;
        check(!at(82,.5f).rootImpulse,"replacing the shield clears outstanding root motion");
        q.shieldHit=false;
        at(83,.5f);
        q.shieldHit=true;
        check(at(84,.5f).rootImpulse>0,"guard still accepts an impact on a replacement shield");
        q.shieldPhysics=false;
        auto still=at(85,.5f);
        check(still.active && !still.rootImpulse && still.left==off && !at(86,.5f).rootImpulse,
              "disabling item physics cancels the shield spring while keeping the guard pose");
    }
}
void spearRecoil(clips::Bank& bank) {
    check(SpecialRoute::spearContact(true,false,-1) &&
          SpecialRoute::spearContact(false,true,8.999f) &&
          !SpecialRoute::spearContact(false,true,9.f) &&
          !SpecialRoute::spearContact(false,true,-1.f) &&
          !SpecialRoute::spearContact(false,false,1.f),
          "spear contact accepts an entity or a block strictly inside three blocks");
    for (bool dual:{false,true}) {
        SpecialRoute route;
        SpecialRoute::Input q;
        q.key=player;
        q.id=spear;
        q.elapsed=dual?124:4;
        auto at=[&](int tick,float partial=.5f){return route.update(&bank,q,tick,partial,1);};
        q.spearHit=true;
        check(!at(1).rootImpulse,"idle crosshair cannot kick a spear");
        q.usingItem=true;
        auto p=at(2);
        auto own=SpecialRoute::impactRoot(p,false),other=SpecialRoute::impactRoot(p,true);
        float v=.1125f*(dual?.75f:1.f);
        check(p.action==S::Action::Spear && p.dual==dual && close(p.rootImpulse,.1125f) &&
              close(own[3].y,-.5f*v/16.f) && close(own[3].z,2.5f*v/16.f) &&
              close(own[1].z,std::sin(-.6f*v)) && same(other,dual?own:glm::mat4{1}),
              "spear recoil affects its charging arm and synchronizes a dual pose");
        check(close(at(2).rootImpulse,p.rootImpulse) && close(at(3,1).rootImpulse,.241875f),
              "a constant target and repeated render generate one kick");
        q.spearHit=false;
        at(4);
        q.spearHit=true;
        check(at(5,1).rootImpulse>.38f,"regaining contact gives a new impulse");
        q.id=shield;
        q.key.item++;
        check(!at(6).rootImpulse,"spear motion cannot leak to a shield");
    }
}
void chargeRelease(clips::Bank& bank) {
    for (int variant=0;variant<3;++variant) {
        SpecialRoute route;
        SpecialRoute::Input q;
        q.key=player;
        q.id=trident;
        q.loyalty=variant==1;
        q.riptide=variant==2;
        q.useHeld=true;
        auto frame=[&](int tick){return route.update(&bank,q,tick,0,1);};
        check(!frame(0).active,"held input alone cannot start a trident aim");
        q.usingItem=true;
        q.elapsed=11;
        check(frame(1).action==Aim,"confirmed trident aim");
        q.usingItem=false;
        check(frame(2).action!=Throw,"ending native use while still held cannot launch a trident");
        q.useHeld=false;
        check(frame(3).action!=Throw && !frame(7).active,"release after cancellation cannot launch late");
        q.usingItem=true;
        check(frame(8).action==Aim,"native use without a keyboard signal still aims");
        q.usingItem=false;
        Name expected=variant==0?"use_trident_throw":variant==1?"use_trident_throw_loyalty":
            "use_trident_throw_riptide";
        check(frame(9).name==expected,"genuine trident release preserves the selected throw");
    }
    SpecialRoute route;
    SpecialRoute::Input q;
    q.key=player;
    q.id=spear;
    q.useHeld=true;
    auto frame=[&](int tick){return route.update(&bank,q,tick,0,1);};
    check(!frame(0).active,"held input alone cannot start a spear charge");
    q.usingItem=true;
    q.elapsed=214;
    check(frame(1).stage==3,"last iron spear charge tick");
    q.elapsed=215;
    frame(2);
    q.usingItem=false;
    frame(3);
    q.usingItem=true;
    q.elapsed=1;
    frame(5);
    check(!frame(7).active,"held exhausted spear survives a timer gap without restarting");
    q.useHeld=q.usingItem=false;
    frame(8);
    q.usingItem=true;
    check(frame(9).stage==1,"a new press can charge the spear again");
    for(auto id:{spear,trident}) {
        route.cancel();
        q.id=id;
        q.usingItem=true;
        q.elapsed=12;
        check(frame(10).active,"confirmed charged weapon");
        q.key.slot++;
        q.blocked=!SpecialRoute::sameRangedUse(q.key.slot,q.key.slot-1,12,12,true);
        check(!frame(11).active,"same-type weapon in a new slot rejects old charge");
        q.blocked=!SpecialRoute::sameRangedUse(q.key.slot,q.key.slot,13,12,true);
        check(!frame(12).active,"different server weapon stack rejects old charge");
        q.usingItem=q.blocked=false;
        check(!frame(13).active,"slot cancellation clears any pending throw");
    }
}
// Shoulder and grip axes from 3.2d PoseHandler.sampleClipPoseClamped.
// Compare in local space so a common mistake in two playback paths cannot cancel.
void legacyAxes(clips::Bank const& bank) {
    auto axis = [&](char const* name,float time,bool left,bool grip,int column,glm::vec3 expected) {
        auto hand=Traversal::at(bank.clips.at(name),time,left,Name{name}=="sword_inspect_old");
        auto const& frame=grip ? Traversal::gripFrame(left) : armFrame(left);
        auto local=glm::inverse(frame)*(grip ? glm::inverse(hand.arm)*hand.item : hand.arm)*frame;
        auto rotation=glm::mat3(local);
        if (grip) rotation=glm::transpose(rotation);
        check(glm::length(rotation[column]-expected)<.0001f,name);
    };
    axis("attack_mace",.1667f,false,false,0,{.99619466f,.07309495f,-.04746841f});
    axis("use_crossbow_right",1.5833f,true,false,0,{.62181360f,.58759087f,.51776940f});
    axis("use_crossbow_shot",.5f,true,true,0,{.99904841f,.04324622f,-.00569347f});
    axis("use_trident",.5417f,false,false,1,{.28551668f,.73727745f,.61229271f});
    // Shorten the 230 degree throw and the ordinary projectile's 183 degree turn.
    axis("use_trident_throw_loyalty",.125f,false,false,1,{.04361939f,-.98387057f,-.17348237f});
    // The rigid arm uses the unit axis, before the Java throw's uniform scale.
    axis("throw_item",.39585f,false,false,1,glm::vec3{-.02128563f,-.61190140f,-.40302277f}/.73301005f);
    // Full spins remain authored, including the classic inspection's multi-turn sweep.
    axis("use_trident",.33335f,false,true,0,{-1,0,0});
    axis("attack_critical",.97220838f,false,true,1,{-.02424234f,-.75848132f,-.65124363f});
    axis("sword_inspect_old",5.77085018f,false,true,1,{.03344620f,.95777380f,-.28557107f});
}
void run(clips::Bank& bank) {
    legacyAxes(bank);
    chargeRelease(bank);
    integration(bank);
    shieldAndView(bank);
    shieldImpact(bank);
    recoil(bank);
    spearRecoil(bank);
    S state;
    constexpr S::Input use{true,true};
    auto at=[&](Name id,int tick,S::Input input={},Selection key=player,float rate=1.f) {
        return state.update(&bank,key,id,tick,0,rate,input);
    };
    for (bool left:{false,true}) {
        S::Input held{true,true,left};
        state.cancel();
        int heard=0;
        for (int n=0;n<=300;++n) {
            int tick=n/4;float partial=float(n%4)*.25f;
            held.elapsedTicks=tick;
            auto p=state.update(&bank,player,bow,tick,partial,1.f,held);
            if (p.loadBow) {
                ++heard;
                check(n==90 && close(p.time,1.125f),"bow cue at the exact draw time");
            }
        }
        check(heard==1 && !at(bow,76,{false,false,left}).loadBow,"one cue per complete draw, no release echo");
        state.cancel();
        held.elapsedTicks=0;
        at(bow,0,held);
        check(!at(bow,22,held).loadBow && !at(bow,23,{false,false,left}).loadBow,
              "early release does not fire a late bow cue");
        held.elapsedTicks=2;
        at(bow,24,held);
        held.elapsedTicks=27;
        check(at(bow,49,held).loadBow && !at(bow,49,held).loadBow,"low frame rate and repeated draw pass");
        held.elapsedTicks=0;
        at(bow,50,held);
        held.elapsedTicks=24;
        check(at(bow,74,held).loadBow,"elapsed-time restart rearms audio");
        state.cancel();
    }
    auto start=at(bow,0,use);
    check(start.name=="use_bow_right" && start.dual && start.supportItem=="minecraft:arrow","bow entrance");
    auto draw=at(bow,10,use);
    check(draw.meshStarted && draw.supportItem.empty() && close(draw.time,.5f) &&
          same(draw.hand.arm,Traversal::at(bank.clips.at("use_bow_right"),.5f,false).arm),
          "bow mesh cue and actual draw");
    check(close(at(bow,70,use).time,3.222f) && at(bow,71).action==Bow && !at(bow,76).active,
          "bow hold and default release without synthetic shot");
    state.cancel();
    check(at(bow,1,{true,true,true}).name=="use_bow_left","left draw");
    state.cancel();
    check(at(crossbow,0,use).name=="use_crossbow_right" &&
          !at(crossbow,15,use).meshStarted && at(crossbow,16,use).meshStarted,"crossbow mesh cue");
    auto done=use;
    done.elapsedTicks=25;
    check(at(crossbow,25,done).action==Load && at(crossbow,31,{.charged=true}).action==Load &&
          !at(crossbow,48,{.charged=true}).active,"loaded crossbow finishes existing cycle");
    auto shot=at(crossbow,49,{.triggerTick=49,.charged=true});
    check(shot.name=="use_crossbow_shot" && close(at(crossbow,50,{.charged=true}).time,.05f) &&
          close(at(crossbow,51).time,.10f),"predicted and observed shot once");
    state.cancel();
    at(crossbow,0,{.charged=true});
    check(at(crossbow,1).action==Shot,"observed shot only");
    state.cancel();
    S::Input quick{true,true,true};
    quick.chargeTicks=10;
    check(at(crossbow,0,quick).name=="use_crossbow_left" && at(crossbow,4,quick).meshStarted &&
          close(at(crossbow,4,quick).time,.5f),"left quick charge");
    check(at(crossbow,5,{.left=true}).active && !at(crossbow,10,{.left=true}).active,
          "aborted crossbow charge");
    state.cancel();
    check(at(shield,0,{.blocking=true}).name=="use_shield" &&
          close(at(shield,20,{.held=true}).time,.625f) && !at(shield,21,{.blocked=true}).active,
          "shield native blocking, residual hold and owner cancellation");
    state.cancel();
    auto aim=use;
    aim.elapsedTicks=10;
    check(at(trident,0,aim).name=="use_trident" && at(trident,1).action==Aim,"short trident does not throw");
    for (int variant=0;variant<3;++variant) {
        state.cancel();
        aim.elapsedTicks=11;
        aim.loyalty=variant>=1;
        aim.riptide=variant==2;
        at(trident,0,aim);
        auto p=at("",1,{},{1,0,2,-1});
        Name expected=variant==0?"use_trident_throw":variant==1?"use_trident_throw_loyalty":
            "use_trident_throw_riptide";
        check(p.name==expected && p.action==Throw && !at("",2,{},{1,0,3,-1}).active,expected.data());
    }
    state.cancel();
    at(trident,0,aim);
    check(!at(trident,1,{},{1,0,3,400}).active,"no launch across slot change");
    state.cancel();
    auto charge=use;
    check(at(spear,0,charge).name=="use_spear_pose_1" && close(at(spear,10,charge).time,.85f),"first spear pose");
    charge.elapsedTicks=39;
    check(at(spear,39,charge).name=="use_spear_pose_2","second spear pose");
    charge.elapsedTicks=124;
    auto late=at(spear,124,charge);
    check(late.dual && late.hideItem && late.name=="use_spear_pose_3_right","final spear pose");
    charge.elapsedTicks=215;
    at(spear,215,charge);
    charge.elapsedTicks=0;
    check(!at(spear,220,charge).active && !at(spear,221).active &&
          at(spear,222,charge).stage==1,"exhausted charge latches until released");
    check(S::spearStage("minecraft:wooden_spear",86)==2 && S::spearStage("minecraft:stone_spear",166)==2 &&
          S::spearStage("minecraft:copper_spear",153)==3 && S::spearStage("minecraft:golden_spear",263)==0 &&
          S::spearStage("minecraft:diamond_spear",51)==2 && S::spearStage("minecraft:netherite_spear",103)==3,
          "stock tier boundaries");
    state.cancel();
    check(at(rod,0,{.triggerTick=0}).name=="throw_fishing_rod","rod cast");
    auto cast=at(rod,10,{.triggerTick=0});
    auto direct=clips::rebase(bank.sample(bank.clips.at("throw_fishing_rod"),1.6f,false),bank.rig.sides[0],false);
    check(close(cast.time,1.6f) && same(cast.hand.arm,direct.arm) && same(cast.hand.item,direct.item),
          "rod v2 bind");
    check(at(rod,11,{.triggerTick=11,.cast=true}).name=="pull_fishing_rod" &&
          !at(rod,48,{.triggerTick=11,.cast=true}).active,"reel and release");
    check(!at("minecraft:filled_map",49).active && S::mapProfile(true).offset.x==.26f &&
          S::mapProfile(false).rotation.z==-12.f,"static map profile, keep native raster");
    check(at("minecraft:spyglass",50,use).hideHands && !at("minecraft:spyglass",51).hideHands,
          "spyglass visibility");
    StrikeSelection strikes;
    check(strikes.select(bank,trident,1,false).name=="attack_3" &&
          strikes.select(bank,rod,2,false).name=="attack_1" &&
          strikes.select(bank,spear,3,false).name=="attack_spear_v2" &&
          strikes.select(bank,shield,4,false).name=="new_punch_attack","attack mappings");
    bool valid=true;
    for (bool left:{false,true}) for (auto id : {rod,bow,crossbow,shield,trident,spear}) {
        state.cancel();
        for (int i=0;i<320;++i) {
            S::Input q{i<225,i<225,left,false,i,0};
            if (id==crossbow) q.charged=i>=25 && i<=50;
            if (id==trident) q.loyalty=true;
            auto p=state.update(&bank,player,id,i,.5f,1,q);
            if (p.active) valid &= good(p.hand) && good(p.support) && p.time>=0 &&
                                   p.time<=bank.clips.at(std::string(p.name)).length;
        }
    }
    check(valid,"3840 sampled frames with rigid hands");
    state.cancel();
    bank.clips.erase("use_shield");
    check(!at(shield,0,use).active && !at(bow,1,{.blocked=true}).active,"missing clip and owner fallback");
}
}
int main(int argc,char** argv) {
    if (argc!=2) return 2;
    auto bank=punchy::clips::Bank::read(argv[1]);
    run(bank);
}
