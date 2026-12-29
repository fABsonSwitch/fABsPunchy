#pragma once
#include "SpecialPlayback.h"

namespace punchy {
// A first-person visual route. Never begins native use, changes a charge,
// mutates the held stacks, emits a swing or consumes an input event.
class SpecialRoute {
    using S=SpecialPlayback;
    using Name=std::string_view;
    S right{},left{};
    Selection previous{};
    bool wasCast{};
    int crossbowStack{};
    int last{-1};
public:
    struct Input {
        Selection key{};
        Name id{},off{};
        int offId{-1};
        bool blocked{},usingItem{},offUse{},blocking{},sneaking{};
        bool cast{},charged{},loyalty{},riptide{};
        int elapsed{},quickCharge{},crossbowStack{};
    };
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
    void cancel() { *this={}; }
    S::Pose update(clips::Bank const* bank,Input const& in,int tick,float partial,float rate) {
        if (!bank || in.blocked || !in.key.actor) { cancel(); return {}; }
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
        S::Input q;
        q.usingItem=mainUse;
        q.held=mainUse || (mainShield && in.sneaking);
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
            return main;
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
        guard.held=in.sneaking || offUse;
        return left.update(bank,other,in.off,tick,partial,rate,guard);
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
