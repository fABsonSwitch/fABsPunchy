#pragma once
#include "SpecialPlayback.h"

namespace punchy {
// A first-person visual route. Never begins native use, changes a charge,
// mutates the held stacks, emits a swing or consumes an input event.
class SpecialRoute {
    friend struct motion_stream::Access;
    using S=SpecialPlayback;
    using Name=std::string_view;
    S right{},left{};
    Selection previous{};
    bool wasCast{};
    int crossbowStack{};
    int last{-1};
    struct Impact {
        Selection owner{};
        int start{-1},simulated{-1};
        float previous{},value{},velocity{};
        bool left{},latched{},spear{};
        // MovementStateMachine updates the root independently of the
        // five-tick item animation. Integrate once per simulation tick.
        void advance(int tick) {
            while (simulated<tick) {
                previous=value;
                velocity+=(-60.f*value-15.5f*velocity)*.05f;
                value+=velocity*.05f;
                if (std::abs(value)<.0001f && std::abs(velocity)<.0001f)
                    value=velocity=0;
                ++simulated;
            }
        }
        S::Pose apply(S::Pose p,Selection key,bool confirmed,bool hit,int tick,float partial) {
            bool charging=p.action==S::Action::Spear;
            if (charging!=spear) {
                *this={};
                spear=charging;
            }
            bool edge=hit && !latched;
            latched=hit;
            bool supported=spear || p.action==S::Action::Guard;
            if (!supported || owner!=key || left!=p.left || tick<simulated) {
                start=simulated=-1;
                previous=value=velocity=0;
            }
            if (!supported) return p;
            if (edge && confirmed) {
                owner=key;
                left=p.left;
                start=tick;
                if (simulated<0) simulated=tick-1;
                advance(tick-1);
                velocity+=spear?20.f:10.f;
            }
            if (start<0) return p;
            advance(tick);
            p.rootImpulse=std::lerp(previous,value,partial);
            if (spear || tick-start>=5) {
                if (previous==0 && value==0) start=simulated=-1;
                return p;
            }
            // ShieldImpactPhysics applies after translateToHand, before
            // the item rotations. Use a repeatable per-hit jitter phase.
            float u=(tick-start+partial)/5.f;
            auto seed=(key.actor+std::uint64_t(start)*137u)%360u;
            float phase=glm::radians(float(seed))+u*6.283185307f;
            float amplitude=smooth(u<.4f?u/.4f:(1.f-u)/.6f)*(1.f+.05f*std::sin(phase));
            auto frame=p.hand.arm*armFrame(left);
            auto delta=glm::translate(frame,glm::vec3{0,-.02f,-.12f}*(16.f*amplitude));
            delta=glm::rotate(delta,glm::radians(-18.f*amplitude),{1,0,0});
            delta=glm::rotate(delta,glm::radians((left?-4.f:4.f)*amplitude),{0,0,1});
            p.hand.item=delta*glm::inverse(frame)*p.hand.item;
            return p;
        }
    } impact;
public:
    struct Input {
        Selection key{};
        Name id{},off{};
        int offId{-1};
        bool blocked{},usingItem{},offUse{},blocking{},sneaking{};
        bool cast{},charged{},loyalty{},riptide{};
        int elapsed{},quickCharge{},crossbowStack{};
        bool useHeld{},shieldHit{},spearHit{};
        bool shieldPhysics{true};
    };
    static constexpr bool spearContact(bool entity,bool tile,float distanceSquared) {
        return entity || (tile && distanceSquared>=0 && distanceSquared<9);
    }
    static constexpr bool nativeZoom(bool scoping,Name active) {
        return scoping || active=="minecraft:spyglass";
    }
    static constexpr bool liveMap(Name id) {
        return id=="minecraft:filled_map" || id=="minecraft:map";
    }
    // Treat distinct server stack IDs as a replacement signal.
    // Temporary client request IDs cannot identify a stack.
    static constexpr bool replaced(int oldId,int newId) {
        return oldId>0 && newId>0 && oldId!=newId;
    }
    static constexpr bool sameRangedUse(int selected,int active,int liveStack,int activeStack,bool sameType) {
        return sameType && selected==active && !replaced(liveStack,activeStack);
    }
    static constexpr bool supports(Name id) {
        return id=="minecraft:bow" || id=="minecraft:crossbow" || id=="minecraft:shield" ||
            id=="minecraft:trident" || id=="minecraft:fishing_rod" || S::spearStage(id,0)!=0;
    }
    // The draw and equip tracks fade to an identity wrist. Preserve that
    // wrist on the first idle frame, including a loaded crossbow.
    static constexpr bool steadyGrip(Name id,bool left) {
        return id=="minecraft:shield" || (!left && (id=="minecraft:bow" || id=="minecraft:crossbow"));
    }
    static float guardWeight(S::Pose const& p,bool left) {
        return p.action==S::Action::Guard && p.left==left ?
            smooth(p.time/.2f)*p.weight : 0.f;
    }
    static glm::mat4 impactRoot(S::Pose const& p,bool left) {
        if (p.action==S::Action::Spear) {
            if (p.left!=left && !p.dual) return glm::mat4{1};
            float v=p.rootImpulse*(p.dual?.75f:1.f);
            auto m=glm::translate(glm::mat4{1},glm::vec3{0,-.5f,2.5f}*(v/16.f));
            return glm::rotate(m,-.6f*v,{1,0,0});
        }
        // In player model space the camera-forward offset is in pixels.
        // The other arm receives 60 percent of the default guard impulse.
        float v=p.rootImpulse*(p.left==left ? 1.f : .6f);
        auto m=glm::translate(glm::mat4{1},{0,0,-5.f*v/16.f});
        return glm::rotate(m,-.5f*v,{1,0,0});
    }
    void cancel() { *this={}; }
    S::Pose update(clips::Bank const* bank,Input const& in,int tick,float partial,float rate) {
        if (!bank || in.blocked || !in.key.actor || liveMap(in.id) || liveMap(in.off)) {
            cancel();
            return {};
        }
        if (tick<last || (last>=0 && tick-last>4)) cancel();
        bool observed=last>=0 && in.key==previous;
        if (observed && replaced(crossbowStack,in.crossbowStack)) right.cancel();
        // Keep a known loaded stack through a pending client request.
        // Once fired, a later ID refresh must not cut recoil short.
        if (!observed || !in.charged || in.crossbowStack>0)
            crossbowStack=(in.charged || in.usingItem) ? in.crossbowStack : 0;
        bool rod=in.id=="minecraft:fishing_rod";
        bool castChanged=rod && observed && wasCast!=in.cast;
        previous=in.key;
        last=tick;
        wasCast=rod && in.cast;
        // The native shield owner is the active hand when using an item.
        // Crouch shielding can set isBlocking() without an item-use timer.
        bool mainShield=in.id=="minecraft:shield";
        bool offShield=in.off=="minecraft:shield";
        bool mainUse=in.usingItem && !in.offUse;
        bool offUse=in.usingItem && in.offUse;
        bool offGuard=offShield && (offUse || (!mainUse && in.blocking && !mainShield));
        bool mainGuard=mainShield && (mainUse || (!offUse && in.blocking));
        // A settings change can arrive during the five-tick shield recoil.
        // Keep the guard pose and discard the old impulse immediately.
        if (!in.shieldPhysics && !impact.spear) impact={};
        bool shieldHit=in.shieldPhysics && in.shieldHit;
        S::Input q;
        q.usingItem=mainUse;
        // Only native use can start a charge. A timer ending while use
        // is still held is not a trident release or a fresh spear press.
        q.held=mainUse || in.useHeld || (mainShield && in.sneaking);
        q.blocked=offUse || offGuard;
        q.elapsedTicks=in.elapsed;
        q.triggerTick=castChanged ? tick : -1;
        q.blocking=mainGuard;
        q.charged=in.charged;
        q.chargeTicks=25-5*std::clamp(in.quickCharge,0,4);
        q.cast=!in.cast;
        q.loyalty=in.loyalty;
        q.riptide=in.riptide;
        auto main=right.update(bank,in.key,in.id,tick,partial,rate,q);
        if (!offShield || main.active || main.hideHands || mainUse) {
            left.cancel();
            if (main.action==S::Action::Spear)
                return impact.apply(main,in.key,mainUse,in.spearHit,tick,partial);
            return impact.apply(main,in.key,mainGuard,shieldHit,tick,partial);
        }
        auto other=in.key;
        // The support hand has one slot. Scrolling the main hotbar must
        // not restart an offhand shield's blocking animation.
        other.slot=0;
        other.item=in.offId;
        S::Input guard;
        guard.left=true;
        guard.blocking=offGuard;
        guard.usingItem=offUse;
        guard.held=in.sneaking || offUse || in.useHeld;
        auto support=left.update(bank,other,in.off,tick,partial,rate,guard);
        return impact.apply(support,other,offGuard,shieldHit,tick,partial);
    }
    static glm::mat4 itemFrame(S::Pose const& p,Name id,bool mesh) {
        if (id=="minecraft:bow")
            return Traversal::pivotGrip(p.hand,{-.049999997f,.049999997f,-.01f},p.left);
        if (id=="minecraft:crossbow")
            return Traversal::pivotGrip(p.hand,{0,.049999997f,0},p.left);
        return Traversal::strikeGrip(p.hand,id,mesh,p.left);
    }
};
} // namespace punchy
