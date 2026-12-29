#pragma once
#include "Ownership.h"
#include "Traversal.h"
#include <limits>
#include "ThirdPerson.h"

namespace punchy {
// The supported shallow-water channel is distinct from the unsupported
// surface stroke and submerged stroke in Traversal. Call once per render.
// Supply wet and support independently, including when grounded.
class WaterPlayback {
public:
    enum class Phase { None, Start, Loop, End, Dry, Fall, ToSwim };
    struct Input {
        bool wet{}, shallow{}, support{}, immersed{}, swimming{}, moving{}, grounded{};
        bool flying{}, gliding{}, riding{}, drySupport{}, offItem{}, leftMain{};
        bool mainBusy{}, offBusy{};
        std::string_view mainId{}, offId{};
        float vertical{}, fallDistance{}, waterBelow{-1};
    };
    struct Pose {
        Phase phase{};
        clips::Hand main{},off{};
        bool animateMain{},animateOff{};
        float time{},weight{},tuning{1};
        std::string_view name{};
    };
    static bool suppressWalk(std::string_view id) {
        return id=="minecraft:fishing_rod" || third::lantern(id);
    }
    static bool suppressSwim(std::string_view id) { return id=="minecraft:fishing_rod"; }
    static bool falling(Input const& q) {
        return !q.grounded && !q.wet && !q.gliding && !q.flying && !q.riding && q.vertical<-.08f;
    }
    static bool canFall(Input const& q) {
        return falling(q) && q.fallDistance>.5f && q.waterBelow>=1.5f && q.waterBelow<=256.f &&
            q.waterBelow+q.fallDistance>=5.f;
    }
    static float fallBlend(Input const& q) {
        auto v=std::max(0.,-double(q.vertical)*20.);
        auto d=std::max(0.,double(q.waterBelow));
        return float(std::clamp(.8*(std::sqrt(v*v+64.*d)-v)/32.,.2,.64));
    }
    // Sample actual block water at the feet. A fluid column continuing
    // below the contact or above the contact is not a shallow cell.
    template<class Water,class Solid>
    static bool shallowFeet(float minX,float maxX,float minZ,float maxZ,float feet,
                            Water const& water,Solid const& solid) {
        auto dx=std::min(.2f,(maxX-minX)*.25f), dz=std::min(.2f,(maxZ-minZ)*.25f);
        int prev=std::numeric_limits<int>::min();
        for (auto offset:{.01f,.08f,.16f}) {
            int y=int(std::floor(feet+offset));
            if (prev==y) continue;
            prev=y;
            for (auto x:{(maxX+minX)*.5f,minX+dx,maxX-dx})
                for (auto z:{(maxZ+minZ)*.5f,minZ+dz,maxZ-dz}) {
                    int i=int(std::floor(x)),k=int(std::floor(z));
                    if (water(i,y,k) && !water(i,y+1,k) && !water(i,y-1,k) && solid(i,y-1,k))
                        return true;
                }
        }
        return false;
    }
private:
    using P=Phase;
    using Clip=clips::Clip;
    struct Cursor {
        P phase{};
        float time{};
    } current{},old{};
    Selection owner{};
    int last{-1}, wetTicks{},gap{},unsupported{};
    float age{},entry{};
    bool pending{},wasWet{};
    static bool walk(P p) { return p==P::Start || p==P::Loop || p==P::End; }
    static std::string_view name(P p,bool left) {
        switch (p) {
        case P::Start: return "new_walk_on_water_start";
        case P::Loop: return "new_walk_on_water_loop";
        case P::End: return "new_walk_on_water_end";
        case P::Dry: return left ? "dry_out_left" : "dry_out_right";
        case P::Fall: return "falling_in_water";
        default: return {};
        }
    }
    static Clip const* lookup(clips::Bank const& bank,P p,bool left) {
        auto it=bank.clips.find(name(p,left));
        if (it==bank.clips.end()) return nullptr;
        auto const& c=it->second;
        return c.renderable && c.length>0 && std::isfinite(c.length) &&
            c.speed>0 && std::isfinite(c.speed) ? &c : nullptr;
    }
    void begin(P phase,float time=0,float blend=0) {
        old=blend>0 && current.phase!=P::ToSwim ? current : Cursor{};
        current={phase,time};
        entry=blend;
        age=0;
    }
    bool trigger(Input const& q) {
        bool hit=!q.swimming && !q.riding && !q.flying && !q.gliding &&
            ((q.wet && q.immersed && q.support) || q.shallow);
        if (hit) {
            gap=unsupported=0;
            return true;
        }
        if (!walk(current.phase) || !q.wet || q.swimming || q.immersed || q.riding || q.flying || q.gliding) {
            gap=unsupported=0;
            return false;
        }
        if (gap<20) { ++gap; unsupported=0; return true; }
        if (!q.support && unsupported<20) { ++unsupported; return true; }
        return false;
    }
    void step(clips::Bank const& bank,Input const& q) {
        auto phase=current.phase;
        auto clip=lookup(bank,phase,q.leftMain);
        bool walkAllowed=!(suppressWalk(q.mainId) && suppressWalk(q.offId));
        bool dip=trigger(q) && walkAllowed;
        bool swim=q.wet && (q.swimming || !q.support);
        bool mainFree=!q.mainBusy && !suppressSwim(q.mainId);
        bool offFree=!q.offBusy && !suppressSwim(q.offId);
        if (!walkAllowed) {
            wasWet=pending=false;
            wetTicks=0;
        } else if (q.wet) {
            wasWet=true;
            pending=false;
            wetTicks=std::min(40,wetTicks+1);
        } else if (wasWet) {
            pending=wetTicks>=40;
            wetTicks=0;
            wasWet=false;
        }
        if (phase==P::Fall && !falling(q)) {
            begin(swim ? P::ToSwim : P::None,0,swim?.2f:0);
            return;
        }
        if (phase!=P::Fall && (mainFree || offFree) && canFall(q) && lookup(bank,P::Fall,q.leftMain)) {
            begin(P::Fall,0,fallBlend(q));
            return;
        }
        if (phase==P::Fall && clip) {
            age+=.05f;
            current.time=std::fmod(current.time+.05f,clip->length);
            return;
        }
        if (!walkAllowed) { begin(P::None); return; }
        if (pending && q.drySupport && !q.flying && !q.gliding && !q.riding && !q.mainBusy &&
            lookup(bank,P::Dry,q.leftMain)) {
            pending=false;
            begin(P::Dry,q.offItem?.25f:0,walk(phase)?.2f:0.f);
            return;
        }
        if (phase==P::Dry && !q.wet && clip) {
            age+=.05f;
            current.time+=.05f*clip->speed;
            if (current.time>=clip->length || (q.offItem && current.time>=2.4583f)) begin(P::None);
            return;
        }
        if (phase==P::ToSwim) {
            age+=.05f;
            if (age>=entry || !q.wet) begin(P::None);
            return;
        }
        if (!walk(phase)) {
            begin(dip?P::Start:P::None,0,.12f);
            return;
        }
        if (!clip) { begin(P::None); return; }
        if (!dip && swim) { begin(P::ToSwim,0,.2f); return; }
        if (!dip && phase!=P::End) { begin(P::End,0,.12f); return; }
        if (dip && phase==P::End) { begin(P::Start,0,.12f); return; }
        age+=.05f;
        // The 3.2d render locomotion driver advances one real tick. Unlike
        // PoseHandler playback, these three phases ignore anim_speed cues.
        if (phase!=P::Loop || q.moving) current.time+=.05f;
        if (current.time>=clip->length) {
            if (phase==P::Start) begin(P::Loop,current.time-clip->length,.12f);
            else if (phase==P::Loop) current.time=std::fmod(current.time,clip->length);
            else begin(P::None);
        }
    }
    Pose render(clips::Bank const& bank,Input const& q,float partial) const {
        auto p=current.phase;
        if (p==P::None) return {};
        bool handoff=p==P::ToSwim;
        auto clip=lookup(bank,handoff?old.phase:p,q.leftMain);
        if (!clip) return {};
        float u=entry>0 ? std::clamp((age+.05f*partial)/entry,0.f,1.f) : 1.f;
        float speed=p==P::Dry ? clip->speed : p==P::Loop && !q.moving ? 0.f : 1.f;
        float time=handoff ? old.time : current.time+.05f*partial*speed;
        if (p==P::Loop || p==P::Fall) time=std::fmod(time,clip->length);
        if (p==P::Dry && q.offItem && time>=2.4583f) return {};
        Pose pose;
        pose.phase=p;
        pose.time=std::min(time,clip->length);
        pose.name=name(handoff?old.phase:p,q.leftMain);
        auto previous=!handoff && u<1 ? lookup(bank,old.phase,q.leftMain) : nullptr;
        pose.weight=handoff ? 1-u : previous ? 1 : u;
        pose.tuning=std::lerp(old.phase==P::Loop?0.f:1.f,p==P::Loop?0.f:1.f,u);
        auto sample=[&](bool left) {
            auto arm=Traversal::at(*clip,pose.time,left).arm;
            if (previous) {
                auto from=Traversal::at(*previous,std::min(old.time,previous->length),left).arm;
                auto const& bind=armFrame(left);
                auto inv=glm::inverse(bind);
                arm=bind*Traversal::blend(inv*from*bind,inv*arm*bind,u)*inv;
            }
            return clips::Hand{arm,arm};
        };
        auto suppress=p==P::Fall || (handoff && old.phase==P::Fall) ? suppressSwim : suppressWalk;
        pose.animateMain=!q.mainBusy && !suppress(q.mainId);
        pose.animateOff=!q.offBusy && !suppress(q.offId) &&
            (q.offItem || !walk(handoff ? old.phase : p) || suppress(q.mainId));
        if (pose.animateMain) pose.main=sample(q.leftMain);
        if (pose.animateOff) pose.off=sample(!q.leftMain);
        return pose;
    }
public:
    void cancel() { *this={}; }
    Pose update(clips::Bank const* bank,Selection key,int tick,float partial,Input const& q) {
        if (!bank || !key.actor || tick<0 || !(partial>=0 && partial<=1) ||
            !std::isfinite(q.fallDistance) || !std::isfinite(q.vertical)) {
            cancel();
            return {};
        }
        if (key.actor!=owner.actor || key.dimension!=owner.dimension || tick<last || tick-last>4) {
            cancel();
            owner=key;
            last=tick-1;
        }
        while (last<tick) { step(*bank,q); ++last; }
        return render(*bank,q,partial);
    }
};
} // namespace punchy
