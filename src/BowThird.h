#pragma once
#include "ThirdPerson.h"
#include "AttachableMesh.h"
#include <vector>

namespace punchy::third::bow {
inline glm::mat4 root(glm::mat4 const& model) { return glm::scale(model,glm::vec3{16.f}); }
// Both views share mesh names, but first-person animation cues must
// not delay an observed archer's draw.
template<class Banks> bool complete(Banks const& banks,bool crossbow) {
    for (int i=crossbow?4:0;i<(crossbow?10:4);++i) {
        auto id=attachable::rangedFrames[i].key;
        if (!banks.right.contains(id) || !banks.left.contains(id)) return false;
    }
    return true;
}
constexpr bool enabled(Owner owner,bool blocked,bool provider) {
    return !blocked && !provider &&
           (owner==Owner::Standalone || owner==Owner::Idle || owner==Owner::Build);
}
// Epic Fight keeps its articulated player in the same map after returning
// to Build. The local mode handoff only describes the viewing player.
// Require the known tool bones so unrelated custom rigs still veto a draw.
template<class Range,class Name>
bool cachedEpic(Owner owner,Range const& joints,Name name) {
    if(owner!=Owner::Build || joints.size()!=75)return false;
    unsigned mask{};
    for(auto const& joint:joints) {
        std::string_view key=name(joint);
        if(key=="rightforearm" || key=="rightForearm")mask|=1;
        else if(key=="leftforearm" || key=="leftForearm")mask|=2;
        else if(key=="efbow" || key=="efBow")mask|=4;
        else if(key=="efcrossbow" || key=="efCrossbow")mask|=8;
    }
    return mask==15;
}
// The Epic Fight player controller requires q.is_local_player. A remote
// hierarchy can retain a pose even though only the stock player is drawn.
// Require the back equipment signature for that case. Local or unidentified
// players still require the untouched cache. Callers require one stock socket.
template<class Range,class Name,class Matrix>
bool dormantEpic(Range const& joints,Name name,Matrix matrix,bool remoteEpic=false) {
    if (joints.size()!=75) return false;
    unsigned seen{};
    bool posed=false;
    for (auto const& joint:joints) {
        std::string_view key=name(joint);
        unsigned bit{};
        if (key=="root") bit=1;
        else if (key=="body") bit=2;
        else if (key=="rightarm" || key=="rightArm") bit=4;
        else if (key=="leftarm" || key=="leftArm") bit=8;
        else if (key=="rightitem" || key=="rightItem") bit=16;
        else if (key=="leftitem" || key=="leftItem") bit=32;
        else if (key=="rightforearm" || key=="rightForearm") bit=64;
        else if (key=="leftforearm" || key=="leftForearm") bit=128;
        else if (key=="efbow" || key=="efBow") bit=256;
        else if (key=="efcrossbow" || key=="efCrossbow") bit=512;
        else if (remoteEpic && (key=="efbowback" || key=="efBowBack")) bit=1024;
        else if (remoteEpic && (key=="efcrossbowback" || key=="efCrossbowBack")) bit=2048;
        else if (remoteEpic && (key=="efblade_swordback" || key=="efBlade_swordBack")) bit=4096;
        else if (remoteEpic && (key=="efsheathback" || key=="efSheathBack")) bit=8192;
        else continue;
        if (seen&bit) return false;
        if (bit<=32 && matrix(joint)!=glm::mat4{1.f}) {
            if (!remoteEpic || !finite(matrix(joint))) return false;
            posed=true;
        }
        seen|=bit;
    }
    return posed ? seen==16383u : (seen&1023u)==1023u;
}
// A world attachment may be followed by an ordinary item and glint
// pass. The direct renderer wraps one actor. V2 batches several actors
// in a single view. Scope claims to the call, never to a game tick.
class GlintScope {
    struct Draw {
        void const* actor;
        void const* view;
        bool left;
        int item,aux,charge;
        bool operator==(Draw const&) const = default;
    };
    inline static thread_local GlintScope* current{};
    inline static thread_local std::vector<Draw> submitted{};
    GlintScope* previous{current};
    size_t begin{submitted.size()};
    void const* actor;
    void const* frame;
public:
    static bool accepts(void const* who,void const* view) {
        return who && view && current &&
               (current->actor ? current->actor==who : current->frame==view);
    }
    explicit GlintScope(void const* who,void const* context=nullptr):actor(who),frame(context) {current=this;}
    ~GlintScope(){submitted.resize(begin);current=previous;}
    GlintScope(GlintScope const&)=delete;
    static bool inFrame() {return current && current->frame;}
    static bool claimed(void const* who,void const* view,bool left,int token,int aux=0,int charge=0) {
        if (!accepts(who,view)) return false;
        for (auto i=submitted.size(); i>current->begin; --i)
            if (submitted[i-1]==Draw{who,view,left,token,aux,charge})return true;
        return false;
    }
    static void claim(void const* who,void const* view,bool left,int token,int aux=0,int charge=0) {
        if (accepts(who,view)) submitted.push_back({who,view,left,token,aux,charge});
    }
};
inline int pull(int used,float partial) {
    if (used<0 || !(partial>=0 && partial<=1)) return -1;
    // 0.65 and 0.9 of the 20-tick draw. Keep the partial tick for
    // callers that interpolate all the way to the next simulation tick.
    double t=double(used)+partial;
    return t>=18 ? 3 : t>=13 ? 2 : 1;
}
constexpr int ammo(std::string_view loaded) {
    if (loaded.empty() || loaded=="minecraft:air")return 0;
    if (loaded=="minecraft:arrow" || loaded=="minecraft:tipped_arrow")return 8;
    if (loaded=="minecraft:fireworks" || loaded=="minecraft:firework_rocket")return 9;
    return -1;
}
// A queued render copy and a live crossbow can share the same ID, aux
// and user tag while carrying different nested ItemInstances. Compare
// visual frames so equivalent arrow and firework aliases still match.
template<class Stack> int chargedFrame(Stack const& held,Stack const& submitted) {
    auto frame=[](Stack const& stack) {
        if (!stack.mChargedItem || stack.mChargedItem->isNull()) return 0;
        auto id=ammo(stack.mChargedItem->getTypeName());
        return id>0?id:-1;
    };
    auto loaded=frame(held);
    return loaded==frame(submitted)?loaded:-1;
}
constexpr int replicated(int frame,bool secondBow,bool crossbow) {
    // Stock controllers index the item frame directly. Usingitem and
    // Charging describe the actor, including actions in the other hand.
    // Frame zero always has an unambiguous resting model. A nonzero draw
    // shared by two identical weapons still needs per-hand use data.
    if (frame<0 || frame>(crossbow?5:3) || (frame && secondBow))return -1;
    return frame+(crossbow?4:0);
}

// An attachable receives the actor root before the native item transform.
// Validate its physical parent and grip instead of treating the actor
// root as an ItemInHandRenderer sprite matrix.
inline std::optional<glm::mat4> pose(bool player,mob::Layout layout,size_t count,bool left,
        glm::mat4 const& root,glm::mat4 const& body,glm::mat4 arm,glm::mat4 const& jointMatrix,
        glm::vec3 rest) {
    using mob::Rig;
    if (!finite(root) || !finite(arm) || !finite(body) || !finite(jointMatrix) ||
        !(std::abs(glm::determinant(glm::mat3(root)))>1.e-7f) ||
        !(std::abs(glm::determinant(glm::mat3(arm)))>1.e-7f))return {};
    auto samePoint=[](glm::vec3 a,glm::vec3 b){
        return glm::all(glm::lessThan(glm::abs(a-b),glm::vec3{.001f}));
    };
    float side=left?1.f:-1.f;
    bool slim=false;
    glm::vec3 grip{side,7,1};
    auto kind=layout.rig;
    if (player) {
        if (count!=17 && count!=22 && count!=26)return {};
        slim=samePoint(rest,{side*5,-2.5f,0});
        if(!slim && !samePoint(rest,{side*5,-2,0}))return {};
        if(count!=17)grip.z=0;
    } else {
        if (kind==Rig::Ground || kind==Rig::Native || !layout.matches(count) || (left && layout.single))return {};
        if(kind==Rig::Vex) {
            if (!samePoint(rest,{side*1.75f,3.75f,0}))return {};
            grip={side*.25f,2.75f,0};
        } else {
            if (!samePoint(rest,{side*(kind==Rig::Parched?5.5f:5.f),-2,0}) &&
                !samePoint(rest,{side*5,22,0})) return {};
            if(!left && kind==Rig::Illager)grip={-.5f,6,.5f};
            if(!left && kind==Rig::WitherSkeleton)grip.x=0;
        }
    }
    // animation.player.bow_equipped rotates rightitem by -10 degrees
    // around Y. Its shoulder already includes the aiming animation.
    auto local=glm::inverse(arm)*jointMatrix;
    glm::vec3 x=local[0];
    if (!finite(local) || !samePoint(local[3],grip) || !samePoint(local[1],{0,1,0}) ||
        !samePoint(local[2],{-x.z,0,x.x}) || std::abs(x.y)>.001f ||
        std::abs(glm::dot(x,x)-1.f)>.001f || x.x<.984f ||
        ((!player || left) && !samePoint(x,{1,0,0})))return {};
    for (int i=0;i<3;++i)arm[3][i]/=16.f;
    auto out=root*arm;
    if(slim)out[3]+=root*(body[0]*(-side*.5f/16));
    if(!player && (kind==Rig::Skeleton || kind==Rig::WitherSkeleton || kind==Rig::Parched))
        out[3]+=root*(body[0]*(-side/16));
    if(!player && kind==Rig::Vex) {
        out=glm::scale(out,glm::vec3{.55f});
        out=glm::translate(out,glm::vec3{-side*.75f,-2.5f,1.25f}/16.f);
    }
    out=glm::translate(out,glm::vec3{side,10,-2}/16.f);
    out=glm::rotate(out,glm::radians(-90.f),{1,0,0});
    out=glm::rotate(out,glm::radians(180.f),{0,1,0});
    if(!finite(out))return {};
    return glm::scale(out,glm::vec3{1.f/16});
}
} // namespace punchy::third::bow
