#pragma once
#include "Ownership.h"
#include "Traversal.h"
#include <array>

namespace punchy {
namespace motion_stream { struct Access; }
// Visual actions for stacks whose native item use owns the hand.
// Use one per player/hand. Ordinary attack animations stay in StrikePlayback.
class SpecialPlayback {
    friend struct motion_stream::Access;
    using Name=std::string_view;
public:
    enum class Action { Idle, Bow, Load, Shot, Guard, Aim, Throw, Spear, Rod };
    struct Input {
        bool usingItem{}, held{}, left{}, blocked{};
        int elapsedTicks{}, triggerTick{-1};
        bool blocking{}, charged{};
        int chargeTicks{25};
        bool cast{}, loyalty{}, riptide{};
    };
    struct Pose {
        clips::Hand hand{},support{};
        Name name{}, supportItem{};
        Action action{};
        float time{},weight{};
        bool active{}, dual{}, hideItem{}, hideHands{}, meshStarted{}, left{};
        int stage{};
        float rootImpulse{};
        bool loadBow{};
        int bowStart{-1};
        double bowEnd{};
    };
    struct Profile { float scale; glm::vec3 offset,rotation; };
    static constexpr Profile mapProfile(bool left) {
        float s=left ? -1.f : 1.f;
        return {1.23f,{-.26f*s,.08f,.24f},{-34.f,-23.f*s,-12.f*s}};
    }
    // Stock Java 26.4 KineticWeapon conditions minus delayTicks. Java
    // compares these to maxUseDuration - (remaining + 1).
    static constexpr int spearStage(Name id,int elapsedTicks) {
        struct Limits { Name id; int first, second, last; };
        constexpr Limits limits[]{
            {"minecraft:wooden_spear",85,185,285},{"minecraft:stone_spear",76,166,261},
            {"minecraft:copper_spear",67,152,237},{"minecraft:iron_spear",38,123,213},
            {"minecraft:golden_spear",56,156,261},{"minecraft:diamond_spear",50,120,190},
            {"minecraft:netherite_spear",42,102,167}
        };
        auto ticks=std::max(0,elapsedTicks)-1;
        for (auto const& q:limits)
            if (id==q.id) return ticks<q.first ? 1 : ticks<q.second ? 2 : ticks<=q.last ? 3 : 0;
        return 0;
    }
private:
    using A=Action;
    struct Track {
        Name name{};
        A action{};
        int stage{};
        double start{};
        float speed{},entry{};
        bool dual{}, sustain{};
        clips::Hand from{}, other{};
        float loadCue{-1};
    } track{};
    Selection owner{};
    bool left{}, loaded{}, predicted{}, completed{}, loyalty{}, riptide{}, maxed{};
    int last{-1}, seen{-1}, acceptFrom{}, lastDraw{}, rangedElapsed{-1};
    double fading{-1};
    Pose release{};

    clips::Clip const* find(clips::Bank const& bank,Name name) const {
        auto selected=bank.pick(name,{},left);
        if (!selected) return nullptr;
        auto const& c=*selected;
        return c.renderable && c.length>0 && c.speed>0 && std::isfinite(c.length) &&
            std::isfinite(c.speed) ? &c : nullptr;
    }
    static clips::Hand mix(clips::Hand const& a,clips::Hand const& b,bool side,float u) {
        if (u<=0) return a;
        if (u>=1) return b;
        auto const& arm=armFrame(side);
        auto const& grip=Traversal::gripFrame(side);
        auto ai=glm::inverse(arm), gi=glm::inverse(grip);
        auto main=arm*Traversal::blend(ai*a.arm*arm,ai*b.arm*arm,u)*ai;
        auto local=[&](clips::Hand const& h) {return gi*glm::inverse(h.arm)*h.item*grip;};
        return {main,main*grip*Traversal::blend(local(a),local(b),u)*gi};
    }
    static Pose fade(Pose p,float elapsed) {
        p.weight*=1-smooth(elapsed/.25f);
        if (!(p.weight>0)) return {};
        p.hand=mix({},p.hand,p.left,p.weight);
        if (p.dual) p.support=mix({},p.support,!p.left,p.weight);
        return p;
    }
    Pose sample(clips::Bank const& bank,double now) const {
        if (track.action==A::Idle) return {};
        if (fading>=0) return fade(release,float((now-fading)*.05));
        auto clip=find(bank,track.name);
        if (!clip) return {};
        float dt=std::max(0.f,float((now-track.start)*.05));
        float raw=dt*track.speed;
        float t=std::min(raw,clip->length);
        if (track.action==A::Load && track.sustain) t=std::fmod(raw,clip->length);
        float u=track.entry>0 ? smooth(dt/track.entry) : 1.f;
        auto hand=[&](bool side,clips::Hand const& origin) {
            auto motion=clip->v2 ?
                clips::rebase(bank.sample(*clip,t,side),bank.rig.sides[side],side) :
                Traversal::at(*clip,t,side);
            return mix(origin,motion,side,u);
        };
        Pose p;
        p.action=track.action;
        p.name=track.name;
        p.time=t;
        p.weight=1;
        p.stage=track.stage;
        p.active=true;
        p.dual=track.dual;
        p.left=left;
        p.hand=hand(left,track.from);
        if (p.dual) p.support=hand(!left,track.other);
        if (p.action==A::Bow && t<.5f) p.supportItem="minecraft:arrow";
        p.meshStarted=(p.action==A::Bow && t>=.5f) ||
            (p.action==A::Load && t>=(left?.5f:.7917f));
        p.hideItem=p.action==A::Spear && p.stage==3 && p.dual;
        if (!track.sustain && raw>=clip->length)
            return fade(p,dt-clip->length/track.speed);
        return p;
    }
    void stop(clips::Bank const& bank,double now) {
        if (fading>=0 || track.action==A::Idle) return;
        release=sample(bank,now);
        fading=now;
    }
    void begin(clips::Bank const& bank,Name name,A action,double now,float speed,
               bool dual,bool sustain,float entry,int stage=0) {
        auto old=sample(bank,now);
        if (!find(bank,name) || !(speed>0 && std::isfinite(speed))) {
            track={};
        } else {
            track={name,action,stage,now,speed,entry,dual,sustain,old.hand,old.support};
            if (action==A::Bow) {
                for (auto const& cue:find(bank,name)->cues)
                    if (cue.kind==clips::Cue::Sound && cue.value=="load_bow") {
                        track.loadCue=cue.time;
                        break;
                    }
            }
        }
        fading=-1;
    }
public:
    void cancel() { *this={}; }
    bool playing() const { return track.action!=A::Idle; }
    Pose update(clips::Bank const* bank,Selection key,Name id,int tick,float partial,
                float rate,Input q) {
        if (!bank || !key.actor || tick<0 || !(partial>=0 && partial<=1) ||
            !(rate>0 && std::isfinite(rate)) || q.blocked) {
            cancel();
            return {};
        }
        if (id=="minecraft:spyglass") {
            cancel();
            Pose p{};
            p.hideHands=q.usingItem;
            return p;
        }
        bool empty=id.empty() || id=="minecraft:air";
        bool sameSlot=owner.actor==key.actor && owner.slot==key.slot && owner.dimension==key.dimension;
        bool throwing=empty && sameSlot && (track.action==A::Aim || track.action==A::Throw);
        if (last>=0 && (tick<last || !sameSlot || (owner.item!=key.item && !throwing) ||
                         left!=q.left)) {
            cancel();
            acceptFrom=tick;
        }
        left=q.left;
        owner=key;
        last=tick;
        bool click=q.triggerTick>=acceptFrom && q.triggerTick>seen && q.triggerTick<=tick &&
                   tick-q.triggerTick<=25;
        if (click) seen=q.triggerTick;
        bool usingNow=q.usingItem && q.held;
        // A release followed by another press can occur between renders.
        // The use counter then rewinds without an intervening idle pose.
        bool drawing=usingNow && !q.charged && (id=="minecraft:bow" || id=="minecraft:crossbow");
        bool restarted=drawing && q.elapsedTicks>=0 && q.elapsedTicks<rangedElapsed;
        rangedElapsed=drawing?q.elapsedTicks:-1;
        auto held=[&](A a) {return track.action==a && fading<0;};
        if (id=="minecraft:bow") {
            if (usingNow) {
                if (restarted || !held(A::Bow))
                    begin(*bank,left?"use_bow_left":"use_bow_right",A::Bow,tick,1,true,true,.25f);
            } else if (held(A::Bow)) {
                // Stock tuning has no use_bow_shot entry.
                stop(*bank,tick);
            }
        } else if (id=="minecraft:crossbow") {
            bool shot=!predicted && ((q.charged && click) || (loaded && !q.charged));
            if (q.charged && click) predicted=true;
            if (!q.charged) predicted=false;
            loaded=q.charged;
            if (!usingNow || restarted) completed=false;
            if (shot) {
                begin(*bank,"use_crossbow_shot",A::Shot,tick,1,false,false,.05f);
            } else if (q.charged || (usingNow && q.chargeTicks>0 && q.elapsedTicks>=q.chargeTicks)) {
                completed=true;
                if (held(A::Load) && track.sustain) {
                    if (auto clip=find(*bank,track.name)) {
                        double period=20.*clip->length/track.speed;
                        track.start+=std::floor((tick-track.start)/period)*period;
                    }
                    track.sustain=false;
                }
            } else if (usingNow && !completed) {
                if (restarted || !held(A::Load) || !track.sustain) {
                    float fit=q.chargeTicks>0 ? std::clamp(25.f/q.chargeTicks,1.f,5.f) : 1.f;
                    begin(*bank,left?"use_crossbow_left":"use_crossbow_right",A::Load,tick,fit,true,true,.25f);
                }
            } else if (held(A::Load) && track.sustain) stop(*bank,tick);
        } else if (id=="minecraft:shield") {
            if (q.blocking || q.usingItem) {
                if (!held(A::Guard)) begin(*bank,"use_shield",A::Guard,tick,1,false,true,.2f);
            } else if (!q.held && held(A::Guard)) stop(*bank,tick);
        } else if (id=="minecraft:trident" || throwing) {
            if (usingNow && !empty) {
                loyalty=q.loyalty;
                riptide=q.riptide;
                lastDraw=std::max(0,q.elapsedTicks)-1;
                if (!held(A::Aim)) begin(*bank,"use_trident",A::Aim,tick,1,false,true,.2f);
            } else if (held(A::Aim)) {
                if (!q.held && lastDraw>=10) {
                    Name name=riptide?"use_trident_throw_riptide":
                              loyalty?"use_trident_throw_loyalty":"use_trident_throw";
                    if (!find(*bank,name)) name="use_trident_throw";
                    begin(*bank,name,A::Throw,tick,1,false,false,.2f);
                } else stop(*bank,tick);
            }
        } else if (id.starts_with("minecraft:") && id.ends_with("_spear")) {
            if (!q.held) maxed=false;
            int stage=usingNow && !maxed ? spearStage(id,q.elapsedTicks) : 0;
            if (!stage) {
                if (usingNow) maxed=true;
                if (held(A::Spear)) stop(*bank,tick);
            } else if (!held(A::Spear) || stage!=track.stage) {
                Name name=stage==1?"use_spear_pose_1":stage==2?"use_spear_pose_2":
                          left?"use_spear_pose_3_left":"use_spear_pose_3_right";
                bool dual=stage==3 && find(*bank,name);
                if (stage==3 && !dual) name="use_spear_pose_3";
                begin(*bank,name,A::Spear,tick,stage==1?1.7f*rate:1.f,dual,true,
                      held(A::Spear)?.18f:.2f,stage);
            }
        } else if (id=="minecraft:fishing_rod") {
            if (click) begin(*bank,q.cast?"pull_fishing_rod":"throw_fishing_rod",A::Rod,
                             q.triggerTick,3.2f*rate,false,false,held(A::Rod)?.15f:.2f/(3.2f*rate));
        } else {
            cancel();
            return {};
        }
        auto p=sample(*bank,double(tick)+partial);
        // Only the current draw can cross its cue. Sampling old poses for
        // a blend, or rendering the same tick twice, must stay silent.
        if (p.active && p.action==A::Bow && usingNow && fading<0) {
            p.bowStart=int(track.start);
            p.bowEnd=track.start+20.*find(*bank,track.name)->length;
            if (track.loadCue>=0 && p.time>=track.loadCue) {
                p.loadBow=true;
                track.loadCue=-1;
            }
        }
        if (!p.active && !sample(*bank,tick).active) {
            track={};
            fading=-1;
        }
        return p;
    }
};
} // namespace punchy
