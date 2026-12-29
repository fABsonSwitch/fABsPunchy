#pragma once
#include "RidePlayback.h"
#include "FlightMotion.h"
#include "WaterPlayback.h"
#include "LanternMotion.h"
#include "ReactionPlayback.h"

namespace punchy {
struct Mobility {
    struct Input {
        WaterPlayback::Input water{};
        RidePlayback::Input ride{};
        FlightMotion::Input flight{};
        LanternMotion::Input motion{};
        bool swimEnabled{},dive{},lanternMain{},lanternOff{},disablePhysics{};
        float dt{};
    };
    struct Pose {
        LanternMotion::Pose lantern[2]{};
        float tuning[2]{1,1};
        bool hideMain{},hideOff{};
        float offDrop{};
    };
    WaterPlayback water{};
    RidePlayback ride{};
    FlightMotion flight{};
    LanternMotion lantern[2]{};
    float tuning[2]{1,1};
    int last{-1},offId{-1};
    float lastPartial{-1};
    Selection previous{};
    static void layer(Traversal::Layer& base,clips::Hand const& hand,float weight) {
        if (!(weight>0)) return;
        if (weight>=1 || !(base.weight>0)) { base={hand,weight}; return; }
        float total=weight+(1-weight)*base.weight;
        float t=weight/total;
        base.hand.arm=Traversal::blend(base.hand.arm,hand.arm,t);
        base.hand.item=Traversal::blend(base.hand.item,hand.item,t);
        base.weight=total;
    }
    Pose update(clips::Bank const* bank,Selection key,int other,int tick,float partial,
                Input const& q,Traversal::Layer (&arms)[2],ReactionPlayback::Pose const& reaction) {
        Pose p;
        if (!bank || !key.actor || !(partial>=0 && partial<=1)) { *this={}; return p; }
        if (previous.actor!=key.actor || previous.dimension!=key.dimension ||
            tick<last || tick-last>4) *this={};
        // The pendulum belongs to a physical hand. The per-hand glow
        // gate below resets it on removal, preserving momentum if only the
        // hotbar slot, wax finish or oxidation stage changes.
        bool advance=tick!=last || partial!=lastPartial;
        previous=key;
        offId=other;
        last=tick;
        lastPartial=partial;
        auto surface=water.update(q.swimEnabled ? bank : nullptr,key,tick,partial,q.water);
        auto mount=ride.update(bank,key,tick,partial,q.ride);
        if (advance) flight.step(std::clamp(q.dt,0.f,1.f/30.f),q.flight);
        auto bare=flight.emptyArm(*bank,tick,partial,q.flight,q.water.offItem || q.ride.vehicle,
                                  q.water.offBusy || reaction.active);
        for (int i=0;i<2;++i) {
            bool left=i!=0;
            bool busy=left?q.water.offBusy:q.water.mainBusy;
            bool glow=left?q.lanternOff:q.lanternMain;
            bool walking=left?surface.animateOff:surface.animateMain;
            bool riding=left?mount.animateOff:mount.animateMain;
            auto& arm=arms[i];
            float target=q.dive ? 1-arm.weight : 1;
            if (walking) target=std::min(surface.tuning,target);
            if (advance) {
                float speed=target<1 ? .5f+.3f*partial : .35f+.25f*partial;
                tuning[i]=std::lerp(tuning[i],target,speed);
                if (std::abs(tuning[i]-target)<.001f) tuning[i]=target;
            }
            p.tuning[i]=tuning[i]*(1.f-flight.blend);
            if (glow && !q.disablePhysics)
                p.lantern[i]=lantern[i].sample(tick,partial,q.dt,q.motion);
            else lantern[i]={};
            if (busy) { arm={}; continue; }
            if (walking) layer(arm,left?surface.off:surface.main,surface.weight);
            if (flight.blend>.001f && !q.ride.vehicle && (!left || q.water.offItem)) {
                auto delta=flight.travel(tick,q.flight,left);
                layer(arm,{delta,delta},1);
            }
            if (left && bare) layer(arm,*bare,1);
            if (riding) layer(arm,left?mount.off:mount.main,1);
            if (reaction.active) {
                auto const& pose=left?reaction.off:reaction.main;
                layer(arm,pose,1);
                (left?p.hideOff:p.hideMain)=!pose.itemVisible;
            }
        }
        if (!reaction.active && !q.water.offBusy) {
            p.hideOff|=mount.animateOff && mount.stowOff;
            p.offDrop=mount.offDrop;
        }
        return p;
    }
};
} // namespace punchy
