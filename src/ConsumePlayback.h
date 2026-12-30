#pragma once
#include "Ownership.h"
#include "Timeline.h"
#include "Traversal.h"
#include "PotionClips.h"

namespace punchy {
// Visual consumption only. Pass the current selection even on the first
// non-use tick so an empty stack, bottle or bowl can be distinguished
// from a slot switch. The caller retains any display copy of the stack.
class ConsumePlayback {
    using Name = std::string_view;
public:
    enum class Phase { None, Start, Loop, End };
    struct Input {
        Use use{};
        bool usingItem{}, held{}, left{}, swapped{}, blocked{};
        std::uint64_t components{}; // Item metadata without stack count.
        int potionTicks{-1};        // Active use with a matching 3D hand bank
    };
    struct Pose {
        clips::Hand hand{};
        Name name{};
        float time{}, weight{};
        Phase phase{};
        bool active{}, forceOriginal{}, sync{}, suppressUse{}, left{};
        clips::Hand support{};
        glm::vec3 scale{1};
        bool dual{};
    };

    static constexpr bool throwable(Name id) {
        return id == "minecraft:splash_potion" || id == "minecraft:lingering_potion" ||
            id == "minecraft:experience_bottle" || id == "minecraft:egg" ||
            id == "minecraft:snowball" || id == "minecraft:ender_pearl" ||
            id == "minecraft:ender_eye" || id == "minecraft:wind_charge";
    }
private:
    struct Set { Name start, loop, end; };
    struct Tracks { clips::Clip const *start{}, *loop{}, *end{}, *potion{}; };
    static constexpr Set names(Use kind) {
        return kind == Use::Eat ? Set{"eat_start","eat_loop","eat_end"} :
                                 Set{"drink_start","drink_loop","drink_end"};
    }
    Tracks tracks(clips::Bank const& bank, Set group) const {
        auto get = [&](Name name) -> clips::Clip const* {
            auto selected=bank.pick(name,name.starts_with("eat_")?"eating":"drinking",left);
            if (!selected) return nullptr;
            auto const& clip=*selected;
            return clip.renderable && !clip.v2 && clip.length > 0 && std::isfinite(clip.length) &&
                clip.speed > 0 && std::isfinite(clip.speed) ? &clip : nullptr;
        };
        return {get(group.start),get(group.loop),get(group.end)};
    }
    static clips::Hand blend(clips::Hand const& a, clips::Hand const& b, bool left, float u) {
        if (u <= 0) return a;
        if (u >= 1) return b;
        auto const& arm=armFrame(left);
        auto const& grip=Traversal::gripFrame(left);
        auto ai=glm::inverse(arm), gi=glm::inverse(grip);
        auto main=arm * Traversal::blend(ai*a.arm*arm,ai*b.arm*arm,u) * ai;
        auto local=[&](clips::Hand const& h) { return gi * glm::inverse(h.arm) * h.item * grip; };
        return {main,main * grip * Traversal::blend(local(a),local(b),u) * gi};
    }

    Selection owner{};
    std::uint64_t components{};
    Use kind{};
    bool left{}, pending{}, suppress{};
    int last{-1}, started{-1}, ending{-1};
    clips::Hand endFrom{};
    Name potionName{};
    clips::Hand endSupport{};
    glm::vec3 endScale{1};
    float endTime{}, endLimit{};
    Pose sample(Tracks const& c,double now,float rate) const {
        auto group=names(kind);
        Pose p{};
        p.active=p.forceOriginal=p.suppressUse=true;
        p.left=left;
        p.weight=1;
        rate=potions::speed(rate);
        if (c.potion) {
            // The item pack binds a single looping use_drink or drink_honey
            // clip. It has its own blend and never enters the flat drink_end.
            auto const& clip=*c.potion;
            float speed=rate*clip.speed;
            float elapsed=float((now-started)*.05);
            p.name=potionName;
            if (ending>=0) {
                float dt=float((now-ending)*.05);
                p.phase=Phase::End;
                p.time=std::min(endLimit,endTime+dt*speed);
                p.weight=1-smooth((dt-(endLimit-endTime)/speed)/.25f);
                p.forceOriginal=pending;
            } else {
                p.phase=Phase::Loop;
                p.time=std::max(0.f,elapsed*speed);
                if (p.time>clip.length)
                    p.time=clip.loop ? std::fmod(p.time,clip.length) : clip.length;
            }
            // A partial sip fades the exact pose interrupted by release,
            // even during the first quarter-second of the raise.
            bool frozen=ending>=0 && endTime==endLimit;
            auto u=frozen ? p.weight : smooth(elapsed/.25f)*p.weight;
            p.hand=blend({},frozen?endFrom:Traversal::at(clip,p.time,left),left,u);
            p.support=blend({},frozen?endSupport:Traversal::at(clip,p.time,!left),!left,u);
            p.scale=glm::mix(glm::vec3{1},frozen?endScale:potions::gripScale(clip,p.time,left),u);
            p.dual=p.weight>0;
            return p;
        }
        if (ending >= 0) {
            float dt=float((now-ending)*.05);
            float speed=rate*c.end->speed;
            p.phase=Phase::End;
            p.name=group.end;
            p.time=std::min(c.end->length,dt*speed);
            p.weight=1-smooth((dt-c.end->length/speed)/.25f);
            p.hand=blend(endFrom,Traversal::at(*c.end,p.time,left),left,smooth(dt/.1f));
            p.hand=blend({},p.hand,left,p.weight);
            return p;
        }
        float dt=float((now-started)*.05);
        float speed=rate*c.start->speed;
        float loop=dt-c.start->length/speed;
        if (loop < 0) {
            p.phase=Phase::Start;
            p.name=group.start;
            p.time=dt*speed;
            p.hand=Traversal::at(*c.start,p.time,left);
        } else {
            p.phase=Phase::Loop;
            p.name=group.loop;
            p.time=std::fmod(loop*rate*c.loop->speed,c.loop->length);
            p.hand=Traversal::at(*c.loop,p.time,left);
            if (loop < .1f)
                p.hand=blend(Traversal::at(*c.start,c.start->length,left),p.hand,left,smooth(loop/.1f));
        }
        return p;
    }
public:
    void cancel() { *this={}; }
    bool playing() const { return kind!=Use::None; }
    Pose update(clips::Bank const* bank, Selection key, Name id, int tick, float partial,
                float rate, Input input) {
        if (!bank || !key.actor || tick<0 || !(partial>=0 && partial<=1) ||
            !(rate>0 && std::isfinite(rate)) || input.blocked) {
            cancel();
            return {};
        }
        if (tick<last || owner.actor!=key.actor || owner.dimension!=key.dimension) cancel();
        last=tick;
        if (!input.held) suppress=false;
        bool active=input.use!=Use::None && input.usingItem && input.held && !throwable(id) &&
            !id.empty() && id!="minecraft:air";
        bool changed=owner!=key || components!=input.components;
        if (playing() && (owner.slot!=key.slot || input.swapped || (active && input.left!=left))) {
            cancel();
            Pose p{};
            p.sync=true;
            return p;
        }
        if (active && (kind!=input.use || changed || ending>=0)) {
            owner=key;
            components=input.components;
            kind=input.use;
            left=input.left;
            started=tick;
            ending=-1;
            pending=false;
            suppress=true;
            potionName={};
        }
        if (!playing()) {
            Pose p{};
            p.suppressUse=suppress;
            return p;
        }
        auto c=tracks(*bank,names(kind));
        if (active) {
            auto candidate=input.potionTicks>=0 ? potions::drink(id,left) : Name{};
            potionName=potions::find(*bank,candidate) ? candidate : Name{};
            if (!potionName.empty()) started=tick-input.potionTicks;
        }
        c.potion=potions::find(*bank,potionName);
        if (!c.potion && (!potionName.empty() || !c.start || !c.loop || !c.end)) {
            cancel();
            return {};
        }
        if (!active && ending<0) {
            pending=!input.usingItem && input.held;
            if (pending) {
                owner=key;
                components=input.components;
                changed=false;
            }
            auto before=sample(c,tick,rate);
            endFrom=before.hand;
            endSupport=before.support;
            endScale=before.scale;
            if (c.potion) {
                // Release drops the loop immediately. Completion finishes
                // its current cycle unless the clip has just wrapped.
                endTime=before.time;
                float edge=std::min(.25f,c.potion->length*.25f);
                endLimit=pending && endTime>=edge ? c.potion->length : endTime;
            }
            ending=tick;
        }
        if (!active && changed) {
            cancel();
            Pose p{};
            p.sync=true;
            return p;
        }
        auto p=sample(c,double(tick)+partial,rate);
        if (ending>=0 && p.time>=(c.potion?endLimit:c.end->length)-.0001f) {
            p.sync=pending;
            pending=false;
            p.forceOriginal=false;
        }
        if (p.weight<=0) {
            kind=Use::None;
            suppress=input.held;
            p.active=false;
            p.suppressUse=suppress;
        }
        return p;
    }
};
} // namespace punchy
