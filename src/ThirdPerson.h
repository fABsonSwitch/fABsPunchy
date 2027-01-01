#pragma once
#include <cmath>
#include <glm/gtc/matrix_transform.hpp>
#include <optional>
#include <string_view>
#include "Ownership.h"

namespace punchy::third {
struct Scope {
    unsigned& depth;
    bool outer;
    explicit Scope(unsigned& n, bool active = true) : depth(n), outer(!n) { if (active) ++depth; else active_ = false; }
    ~Scope() { if (active_) --depth; }
    Scope(Scope const&) = delete;
private:
    bool active_{true};
};
inline thread_local unsigned first{}, ui{}, item{};

enum class Hand { None, Main, Off };

constexpr bool toolAttachment(std::string_view id) {
    if(!id.starts_with("minecraft:"))return false;
    id.remove_prefix(10);
    auto split=id.find('_');
    if(split==id.npos)return false;
    auto tier=id.substr(0,split), kind=id.substr(split+1);
    return (tier=="wooden" || tier=="stone" || tier=="copper" || tier=="iron" ||
            tier=="golden" || tier=="diamond" || tier=="netherite") &&
           (kind=="sword" || kind=="pickaxe" || kind=="axe" || kind=="shovel" || kind=="hoe");
}
constexpr bool directOffhand(bool plainInHand,bool changing,bool distinct,std::string_view id) {
    return plainInHand && !changing && distinct &&
        (id=="minecraft:firework_rocket" || id=="minecraft:fireworks");
}

constexpr bool holsterRocket(std::string_view held, std::string_view off) noexcept {
    return held=="tacz:modern_kinetic_gun" &&
           (off=="minecraft:firework_rocket" || off=="minecraft:fireworks");
}

constexpr Hand select(bool main, bool matchesMain, bool matchesOff) noexcept {
    return main ? (matchesMain ? Hand::Main : Hand::None)
                : (matchesOff ? Hand::Off : Hand::None);
}

// The renderer can still submit the previous stack after a slot update.
// An ID and aux match alone misses different contents, charge or enchants.
template<class Stack> bool equipped(Stack const& actual,Stack const& submitted) {
    return !actual.isNull() && !submitted.isNull() && actual.getId()==submitted.getId() &&
           actual.getAuxValue()==submitted.getAuxValue() && actual.sameItemAndAuxAndBlockData(submitted) &&
           actual.hasSameUserData(submitted);
}

constexpr int handUse(bool main,bool usingOff,int remaining) {
    return main!=usingOff && remaining>0 ? remaining : 0;
}

template<class Model> bool opaque(Model const& model) {
    if (model.empty()) return false;
    for (auto const& batch:model) if (batch.flags) return false;
    return true;
}

template<class Screen> bool worldScreen(Screen const& s) {
    return !s.isCapturingPanorama && !s.isDrawingUI && !s.isDrawingPersistentUIElement &&
           !s.isDrawingFirstPersonObjects && !s.isDrawingEditorSelectionHighlight;
}

// These values are checked against the linked client headers in Client.cpp.
// Some world callers supply InHand before WorldPass is added by the renderer.
constexpr bool worldPass(unsigned flags, bool firstPass, bool uiPass, bool nested) noexcept {
    return !firstPass && !uiPass && !nested && (flags & (2u | 32u)) && !(flags & (1u | 4u | 64u));
}

constexpr bool lantern(std::string_view id) noexcept {
    if (!id.ends_with("lantern") || !id.starts_with("minecraft:")) return false;
    id.remove_prefix(10);
    if (id=="lantern" || id=="soul_lantern") return true;
    if (id.starts_with("waxed_")) id.remove_prefix(6);
    return id=="copper_lantern" || id=="exposed_copper_lantern" ||
           id=="weathered_copper_lantern" || id=="oxidized_copper_lantern";
}

constexpr bool spear(std::string_view id) noexcept {
    return id=="minecraft:wooden_spear" || id=="minecraft:stone_spear" || id=="minecraft:copper_spear" ||
           id=="minecraft:iron_spear" || id=="minecraft:golden_spear" || id=="minecraft:diamond_spear" ||
           id=="minecraft:netherite_spear";
}

constexpr bool supportsItem(std::string_view id, bool usingItem) noexcept {
    if (!id.starts_with("minecraft:")) return false;
    auto grip = gripFor(id);
    if (grip != Grip::Reserved) return grip != Grip::Fist;
    // Static third-person models only. Zoom, attacks and map drawing remain native.
    if (usingItem) return false;
    return id=="minecraft:empty_map" || id=="minecraft:spyglass" || id=="minecraft:fishing_rod" ||
           spear(id);
}
constexpr bool allowed(bool enabled, bool items3D, Owner owner, bool blocked,
                       bool provider, std::string_view id, bool usingItem = false) noexcept {
    return enabled && items3D && !blocked && !provider &&
           (owner == Owner::Standalone || owner == Owner::Build || owner == Owner::Idle) &&
           supportsItem(id,usingItem);
}

inline bool finite(glm::mat4 const& m) {
    for (int col=0; col!=4; ++col) for (int row=0; row!=4; ++row)
        if (!std::isfinite(m[col][row])) return false;
    return true;
}

// Better Lanterns 1.4.1 places the centre of the upper chain at
// (8,10.5,8) before its handed third-person display transform.
inline glm::vec3 lanternLoop(bool left) {
    return {left?-.024543f:.024543f,-1.124182f,.517307f};
}

inline glm::mat4 hangingLantern(glm::mat4 const& socket,glm::mat4 const& root,bool left,bool swing) {
    auto loop=lanternLoop(left);
    auto rest=glm::vec3{left?.01309f:-.01309f,-.33377f,-.94256f};
    auto down=glm::vec3(root[1]);
    auto axis=glm::mat3(socket)*rest;
    auto right=glm::vec3(root[0]);
    if (!(glm::dot(down,down)>1.e-8f && glm::dot(axis,axis)>1.e-8f)) return socket;
    // Follow the character's swing without letting an upraised wrist
    // turn the hanging lamp sideways. Keep the loop at the fist even
    // when an item clip for a flat sprite moves its origin.
    down=glm::normalize(down);
    if (swing) down=glm::normalize(down+.18f*glm::normalize(axis));
    auto depth=glm::cross(right,down);
    if (!(glm::dot(depth,depth)>1.e-8f)) return socket;
    depth=glm::normalize(depth);
    right=glm::cross(down,depth);
    auto x=glm::normalize(glm::cross(rest,glm::vec3{0,1,0}));
    auto y=glm::normalize(rest);
    auto rot=glm::mat3{-right,down,-depth}*glm::transpose(glm::mat3{x,y,glm::cross(x,y)});
    auto result=glm::mat4(rot*glm::length(glm::vec3(socket[0])));
    result[3]=socket*glm::vec4{0,-2,2,1}-result*glm::vec4(loop,0);
    return finite(result)?result:socket;
}

inline bool applyDelta(glm::mat4& pose,float const* data,bool left,bool rod) {
    glm::mat4 delta{1.f};
    for (int col=0;col<4;++col) for (int row=0;row<4;++row)
        delta[col][row]=data[4*col+row];
    if (!finite(delta) || delta[3].w!=1.f || !(glm::determinant(glm::mat3(delta))>0.f))return false;
    for (int i=0;i<3;++i) if (delta[i].w!=0.f || std::abs(delta[3][i])>128.f ||
                                glm::length(glm::vec3(delta[i]))>16.001f)return false;
    if (rod) {
        // Both J3DS rod variants use the same 2.7 x 4.5 x 2.7 grip.
        // Its centre already includes the pack's per-hand display transform.
        // Fluid & Foolish offsets the flat sprite instead. Turn the 3D
        // rod about that grip and keep it at the centre of the fist.
        auto centre=left ? glm::vec3{1.88013f,-.19220f,1.28986f}
                         : glm::vec3{-1.92820f,-.19209f,1.28776f};
        delta[3]=glm::vec4(glm::vec3{0,-2,2}-glm::mat3(delta)*centre,1.f);
    }
    auto result=pose*delta;
    if (!finite(result))return false;
    pose=result;
    return true;
}

// The remote mesh is already posed by Moves. Read the arm before the
// vanilla item node, which can include the very item animation we apply.
inline std::optional<glm::mat4> remoteSocket(glm::mat4 const& root,glm::mat4 arm,glm::mat4 const& body,
                                              bool left,glm::vec3 rest,unsigned count) {
    // Moves may evaluate the cached Epic rig after the visible stock
    // player. Its identity arm has no shoulder translation and places
    // the item at the waist. Let the verified native socket take over.
    if (arm==glm::mat4{1.f} || !finite(root) || !finite(arm) || !finite(body) ||
        std::abs(glm::determinant(glm::mat3(root)))<1.e-7f ||
        std::abs(glm::determinant(glm::mat3(arm)))<1.e-7f) return {};
    auto close=[&](glm::vec3 expected) {
        return glm::all(glm::lessThan(glm::abs(expected-rest),glm::vec3(.001f)));
    };
    float side=left?1.f:-1.f;
    bool jointed=count==75;
    if (!jointed && count!=17 && count!=22 && count!=26) return {};
    bool slim=!jointed && close({side*5.f,-2.5f,0});
    if (jointed ? !close({side*6.f,-1.70317f,-.01514f}) : !slim && !close({side*5.f,-2.f,0}))
        return {};
    // In the articulated rig each pivot is centered on the arm. Its fist
    // ends at model Y 12, just as the wider stock arm does.
    auto grip=jointed ? glm::vec3{0.f,12.f+rest.y,-2.f} : glm::vec3{side,10.f,-2.f};
    for (int i=0;i<3;++i) arm[3][i]/=16.f;
    auto out=glm::translate(root*arm,grip/16.f);
    if (slim) out[3]+=root*(body[0]*(-side*.5f/16.f));
    out=glm::rotate(out,glm::radians(-90.f),{1,0,0});
    out=glm::rotate(out,glm::radians(180.f),{0,1,0});
    if (!finite(out)) return {};
    return glm::scale(out,glm::vec3{1.f/16.f});
}


// Apply the held item's local animation once, after validating the stock
// hand. The caller keeps the exporting module loaded for this call.
inline bool applyItem(glm::mat4& pose,PunchyMovesItemFn query,unsigned slot,std::uint64_t actor,
                      int tick,int dimension,int itemToken,bool left,float partial,bool rod=false) {
    if (!query || slot>=4 || !actor || itemToken<0 || !(partial>=0.f && partial<=1.f))return false;
    float data[16]{};
    if (query(slot,actor,tick,dimension,itemToken,unsigned(left),partial,data)!=1)return false;
    return applyDelta(pose,data,left,rod);
}

// A stack can refer to a block even when Bedrock displays its inventory
// sprite in the hand. Validate the sprite offset and uniform 3/8 scale
// before discarding that display transform. A cube still uses its own bind.
inline bool blockSprite(glm::mat4 const& display, bool left) {
    // Stock 26.60.5 uses the same basis in both hands, with a shorter
    // X offset on the left. A different basis may belong to a custom rig.
    glm::mat4 expected{{.176192f,.305174f,-.128258f,0},
                       {-.0641287f,-.111074f,-.352385f,0},
                       {-.32476f,.1875f,0,0},{left ? 3.f/16 : 5.f/16,3.f/16,-3.f/16,1}};
    for (int i=0;i<4;++i)
        if (!glm::all(glm::lessThan(glm::abs(display[i]-expected[i]),glm::vec4{.001f}))) return false;
    return true;
}

// Client 26.60.5 supplies a player root in blocks and item-bone translations
// in model pixels. Accept the known stock sprite and cube offsets only.
// A different root, owner-adjusted frame, or a custom socket stays native.
inline std::optional<glm::mat4> socketFrame(glm::mat4 const& root, glm::mat4 const& top,
                                            glm::mat4 bone, Hand hand, bool block,
                                            glm::mat4 const& arm, glm::mat4 const& body,
                                            glm::vec3 rest, size_t size, std::string_view id = {}) {
    if (hand == Hand::None || !finite(root) || !finite(top) || !finite(bone) ||
        !finite(arm) || !finite(body) || (size!=17 && size!=22 && size!=26)) return {};
    float side = hand == Hand::Main ? -1.f : 1.f;
    float z = size==17 ? 1.f : 0.f;
    auto close = [](glm::vec3 a, glm::vec3 b) {
        return glm::all(glm::lessThan(glm::abs(a-b),glm::vec3(.001f)));
    };
    bool slim = close(rest,{side*5.f,-2.5f,0});
    if (!slim && !close(rest,{side*5.f,-2.f,0})) return {};
    if (hand==Hand::Main && !block && spear(id)) {
        // The vanilla spear channel slides rightItem by (0,d,-d) and
        // pitches it about local X. Never apply that second grip to J3DS.
        if (std::abs(glm::determinant(arm))<1.e-7f) return {};
        auto local = glm::inverse(arm)*bone;
        float d=local[3].y-7.f;
        auto y=glm::vec3(local[1]);
        if (!finite(local) || d<-.001f || d>1.501f ||
            !close(glm::vec3(local[3]),{side,7.f+d,z-d}) ||
            !close(glm::vec3(local[0]),{1,0,0}) || std::abs(y.x)>.001f ||
            std::abs(glm::dot(y,y)-1.f)>.001f ||
            !close(glm::vec3(local[2]),{0,-y.z,y.y})) return {};
    } else {
        for (int i=0;i<3;++i)
            if (!close(glm::vec3(bone[i]),glm::vec3(arm[i]))) return {};
        if (!close(glm::vec3(bone[3]),glm::vec3(arm * glm::vec4{side,7,z,1}))) return {};
    }
    for (int i=0; i<3; ++i) bone[3][i] *= 1.f / 16.f;
    auto socket = root * bone;
    auto det = glm::determinant(glm::mat3(socket));
    if (!std::isfinite(det) || std::abs(det) < 1.e-7f) return {};
    auto display = glm::inverse(socket) * top;
    if (!finite(display) || !(std::abs(glm::determinant(glm::mat3(display)))>1.e-7f)) return {};
    glm::vec3 expected = block ? glm::vec3{0,3,-5}
        : hand == Hand::Main ? glm::vec3{5,3,-3} : glm::vec3{3.5f,2,-4};
    // Native right-hand tools and the fishing rod have separate binds.
    // Discard that bind after verifying it, just like ordinary sprites.
    auto translation = glm::vec3(display[3]);
    bool tool = hand == Hand::Main && !block &&
                close(translation,glm::vec3{-1.6f,4.24f,0.f}/16.f);
    bool rod = hand == Hand::Main && !block && id=="minecraft:fishing_rod" &&
               close(translation,glm::vec3{1.6f,-.745744f,1.23509f}/16.f);
    // An offhand horn also uses the stock sprite basis (3, 3, -3)
    // even though its stack has no block. Check the whole matrix here.
    if (!tool && !rod && !close(translation,expected/16.f) &&
        !((block || hand==Hand::Off) && blockSprite(display,hand==Hand::Off))) return {};
    // ItemInHandLayer uses the arm itself, before the native item animation.
    auto shoulder=arm;
    for (int i=0;i<3;++i) shoulder[3][i]/=16.f;
    socket = glm::translate(root*shoulder,glm::vec3{side,10,-2}/16.f);
    // PlayerModel.translateToHand adjusts slim shoulder X before arm rotation.
    if (slim) socket[3] += root * (body[0] * (-side*.5f/16.f));
    auto orient = glm::rotate(socket, glm::radians(-90.f), {1,0,0});
    orient = glm::rotate(orient, glm::radians(180.f), {0,1,0});
    return glm::scale(orient, glm::vec3{1.f / 16.f});
}
} // namespace punchy::third

namespace punchy::third::mob {
enum class Rig { Native, Ground, Humanoid, Skeleton, WitherSkeleton, Parched, Illager, Vex };
struct Layout {
    Rig rig{Rig::Native};
    size_t bones{}, alternate{};
    bool single{};
    constexpr bool matches(size_t size) const {
        return size && (bones==size || alternate==size);
    }
};

// Counts and bind offsets from the stock 26.60.5 entity geometry. Restrict
// each species to its own body so an armour layer cannot stand in for it.
constexpr Layout layout(std::string_view entity) {
    if (!entity.starts_with("minecraft:")) return {};
    entity.remove_prefix(10);
    // HoldingEntityRenderState uses GROUND. Neither arm bank has that transform.
    if (entity=="witch" || entity=="villager" || entity=="villager_v2" ||
        entity=="wandering_trader" || entity=="fox" || entity=="panda" || entity=="dolphin")
        return {Rig::Ground};
    if (entity=="skeleton" || entity=="stray") return {Rig::Skeleton,10};
    if (entity=="bogged") return {Rig::Skeleton,11};
    if (entity=="wither_skeleton") return {Rig::WitherSkeleton,10};
    if (entity=="parched") return {Rig::Parched,9};
    if (entity=="vindicator") return {Rig::Illager,10};
    if (entity=="evocation_illager") return {Rig::Illager,9,0,true};
    if (entity=="vex") return {Rig::Vex,8};
    if (entity=="zombie" || entity=="husk" || entity=="pillager") return {Rig::Humanoid,10};
    if (entity=="zombie_villager") return {Rig::Humanoid,10,11};
    if (entity=="drowned") return {Rig::Humanoid,15,16};
    if (entity=="zombie_pigman") return {Rig::Humanoid,9,0,true};
    if (entity=="zombie_villager_v2" || entity=="piglin" || entity=="piglin_brute" ||
        entity=="armor_stand") return {Rig::Humanoid,11};
    return {};
}

constexpr bool supports(Rig kind, std::string_view id) {
    // Keep attachables and frame selection that requires a Player native.
    return kind!=Rig::Native && kind!=Rig::Ground && id.starts_with("minecraft:") &&
           gripFor(id)!=Grip::Reserved && gripFor(id)!=Grip::Fist &&
           id!="minecraft:compass" && id!="minecraft:lodestone_compass" &&
           id!="minecraft:recovery_compass";
}

struct Display {
    glm::mat4 pose;
    bool left;
};

inline std::optional<Display> socket(Rig kind, bool left, bool block,
        glm::mat4 const& root,glm::mat4 const& top,glm::mat4 bone,
        glm::mat4 arm,glm::mat4 const& body,glm::vec3 rest) {
    if (kind==Rig::Native || kind==Rig::Ground || !finite(root) || !finite(top) ||
        !finite(bone) || !finite(body) || !finite(arm)) return {};
    float side=left ? 1.f : -1.f;
    auto close=[](glm::vec3 a,glm::vec3 b){
        return glm::all(glm::lessThan(glm::abs(a-b),glm::vec3{.001f}));
    };
    glm::vec3 expected{side,7,1};
    if (kind==Rig::Illager && !left) expected={-.5f,6,.5f};
    if (kind==Rig::WitherSkeleton && !left) expected.x=0;
    if (kind==Rig::Vex) expected={side*.25f,2.75f,0};
    if (kind==Rig::Vex) {
        if (!close(rest,{side*1.75f,3.75f,0})) return {};
    } else if (!close(rest,{side*(kind==Rig::Parched ? 5.5f : 5.f),-2,0}) &&
               !close(rest,{side*5.f,22,0})) return {};
    for (int i=0;i<3;++i)
        if (!close(glm::vec3(bone[i]),glm::vec3(arm[i]))) return {};
    if (!close(glm::vec3(bone[3]),glm::vec3(arm*glm::vec4{expected,1}))) return {};
    for (int i=0;i<3;++i) {
        bone[3][i]/=16.f;
        arm[3][i]/=16.f;
    }

    // Use the physical arm that produced this pass, including left-handed
    // main slots. Only the native sprite, tool and block binds are known.
    auto anchor=root*bone;
    auto det=glm::determinant(glm::mat3(anchor));
    if (!std::isfinite(det) || std::abs(det)<1.e-7f) return {};
    auto display=glm::inverse(anchor)*top;
    if (!finite(display) || std::abs(glm::determinant(glm::mat3(display)))<1.e-7f) return {};
    auto local=glm::vec3(display[3]);
    bool tool=!block && !left && close(local,glm::vec3{-1.6f,4.24f,0}/16.f);
    glm::vec3 offset=block ? glm::vec3{0,3,-5} : left ? glm::vec3{3.5f,2,-4} : glm::vec3{5,3,-3};
    // Non-block offhand sprites (for example a goat horn) can use the
    // same complete 3/8 basis as a block sprite on this arm.
    if (!tool && !close(local,offset/16.f) && !((block || left) && blockSprite(display,left))) return {};

    // SkeletonModel moves the shoulder before rotation. VexModel applies
    // its own scale and offset before the shared ItemInHandLayer transform.
    auto pose=root*arm;
    if (kind==Rig::Skeleton || kind==Rig::WitherSkeleton || kind==Rig::Parched)
        pose[3]+=root*(body[0]*(-side/16.f));
    if (kind==Rig::Vex) {
        pose=glm::scale(pose,glm::vec3{.55f});
        pose=glm::translate(pose,glm::vec3{-side*.75f,-2.5f,1.25f}/16.f);
    }
    pose=glm::translate(pose,glm::vec3{side,10,-2}/16.f);
    pose=glm::rotate(pose,glm::radians(-90.f),{1,0,0});
    pose=glm::rotate(pose,glm::radians(180.f),{0,1,0});
    if (!finite(pose)) return {};
    return Display{glm::scale(pose,glm::vec3{1.f/16}),left};
}
} // namespace punchy::third::mob
