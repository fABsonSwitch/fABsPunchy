#pragma once
#include "ClipView.h"
#include "Equip.h"

namespace punchy {
// The source has a single overlay channel shared by ladders and water.
// Keep time in cycles so switching between surface and submerged strokes
// does not restart the animation or jump when clip lengths differ.
struct Traversal {
    enum Mode { None, Ladder, Down, Surface, Dive };
    struct Keys {
        bool up{},down{},left{},right{};
        bool any() const { return up || down || left || right; }
    };
    struct Input {
        float forward{}, side{}, vertical{};
        bool grounded{}, jump{}, ladder{}, wet{}, immersed{}, support{}, swimming{}, sprint{};
        bool mainBusy{}, offBusy{};
        Keys keys{};
        // MovementIntent.fromAxes resolves each axis before trying the
        // cooked buttons. Opposite lateral keys can request both arms.
        Keys waterIntent() const {
            auto k=keys;
            if (std::abs(forward)>.001f) { k.up=forward>0; k.down=forward<0; }
            if (std::abs(side)>.001f) { k.left=side>0; k.right=side<0; }
            return k;
        }
    };
    struct Layer {
        clips::Hand hand{};
        float weight{};
    };
    struct State {
        Mode mode{};
        double phase{};
        float weight[2]{};
    } previous{}, current{};

    static bool water(Mode mode) { return mode == Surface || mode == Dive; }
    static Mode select(Input const& q) {
        if (q.ladder) {
            if (q.vertical > .02f || q.forward > 0 || q.jump) return Ladder;
            if (!q.grounded && q.vertical < -.02f) return Down;
        }
        auto move=q.waterIntent();
        if (!(move.up || move.left || move.right)) return None;
        if (q.immersed && (q.swimming || !q.support)) return Dive;
        if (q.wet && !q.support) return Surface;
        return None;
    }
    static clips::Clip const* find(clips::Bank const& bank, Mode mode) {
        if (mode == None) return nullptr;
        auto it = bank.clips.find(mode == Ladder ? "climb" : mode == Down ? "climb_down" :
                                  mode == Surface ? "swiming_above" : "swiming");
        if (it == bank.clips.end() || !it->second.renderable || it->second.length <= 0) return nullptr;
        return &it->second;
    }
    void step(clips::Bank const& bank, Input const& q, float rate) {
        previous = current;
        Mode mode = select(q);
        auto clip = find(bank,mode);
        bool reverse = mode == Down && !clip;
        if (reverse) clip = find(bank,mode = Ladder);
        bool active = clip && !(q.mainBusy && q.offBusy);
        if (active) {
            if (current.mode != mode && !(water(current.mode) && water(mode))) {
                previous.phase = current.phase = 0;
                previous.mode = mode;
            }
            current.mode = mode;
            float speed = water(mode) ? (q.sprint ? 1.f : .6f) : clip->speed * rate;
            current.phase += (reverse ? -.05 : .05) * speed / clip->length;
            double integral = std::floor(current.phase);
            previous.phase -= integral;
            current.phase -= integral;
        }
        auto move=q.waterIntent();
        bool lateral = water(mode) && !move.up && !q.mainBusy && !q.offBusy;
        for (int i=0; i!=2; ++i) {
            bool blocked = i ? q.offBusy : q.mainBusy;
            bool wanted = active && !blocked && (!lateral || (i ? move.right : move.left));
            // Five ticks for the quarter-second entrance and return.
            current.weight[i] = blocked ? 0.f : std::clamp(current.weight[i]+(wanted ? .2f : -.2f),0.f,1.f);
            if (blocked) previous.weight[i] = 0;
        }
        if (!current.weight[0] && !current.weight[1]) current.mode = None;
    }
    static glm::mat4 const& gripFrame(bool left) {
        static auto const bind = [](bool off) {
            float side = off ? -1.f : 1.f;
            auto m = glm::translate(armFrame(off),{-side,10,-2});
            m = glm::rotate(m,glm::radians(-90.f),{1,0,0});
            m = glm::rotate(m,glm::radians(180.f),{0,1,0});
            return glm::translate(m,glm::vec3{-.04f*side,-.14f,.11f}*16.f);
        };
        static auto const right = bind(false), other = bind(true);
        return left ? other : right;
    }

    // PunchyArmRenderer adds the active tool profile's pivot to its
    // default grip. Move the rotation centre, keeping the clip's translation
    // and the static first-person item transform intact.
    static glm::mat4 pivotGrip(clips::Hand const& pose, glm::vec3 offset, bool left) {
        if (left) offset.x = -offset.x;
        auto delta = gripFrame(left) * glm::vec4(offset * 16.f,0.f);
        auto item = pose.item;
        item[3] += pose.arm * delta - pose.item * delta;
        return item;
    }

    static glm::mat4 toolGrip(clips::Hand const& pose, std::string_view id, bool left = false) {
        if (id.starts_with("minecraft:") && id.ends_with("_sword"))
            return pivotGrip(pose,{0.f,.03891051f,.019455194f},left);
        if (id.starts_with("minecraft:") && id.ends_with("_shovel"))
            return pivotGrip(pose,{.03f,.05f,-.02f},left);
        return pose.item;
    }

    // Stock 3.2d and Punched J3DS have different grip profiles. The mesh
    // already includes the static item offset. Only shift the rotation axis.
    static glm::mat4 strikeGrip(clips::Hand const& pose, std::string_view id, bool mesh, bool left = false) {
        if (id == "minecraft:trident" || (mesh && id == "minecraft:stick"))
            return pivotGrip(pose,{-.0019454956f,.095330715f,-.036964953f},left);
        if (id == "minecraft:fishing_rod")
            return pivotGrip(pose,{0.f,mesh ? .11f : .10999997f,-.04f},left);
        return mesh ? pose.item : toolGrip(pose,id,left);
    }

    // Legacy traversal keys are in the local axes of the bound shoulder.
    // The held model receives the inverse of the grip rotation.
    static glm::quat legacyTurn(clips::Channels const& channel, float t, bool xyz) {
        auto r = glm::radians(curve::sampleValidated(channel.rotation,t,glm::vec3{0},true));
        if (!xyz) return glm::quat(glm::vec3{r.x,-r.z,r.y});
        return glm::angleAxis(r.x,glm::vec3{1,0,0}) * glm::angleAxis(-r.z,glm::vec3{0,1,0})
             * glm::angleAxis(r.y,glm::vec3{0,0,1});
    }
    static clips::Hand at(clips::Clip const& clip,float t,bool left,bool inspect=false) {
        auto const& track = clip.tracks[left ? clips::LeftArm : clips::RightArm];
        auto p = curve::sampleValidated(track.position,t,glm::vec3{0});
        auto turn = [&](clips::Channels const& c) {
            return glm::mat4_cast(legacyTurn(c,t,clip.legacyXYZ));
        };
        auto const& frame = armFrame(left);
        auto local = glm::translate(frame,{p.x,-p.z,-p.y}) * turn(track);
        // Classic sword inspection scales the shoulder after rotation. The
        // grip inherits the same scale, including during the blade spin.
        if (inspect && !track.scale.empty())
            local = glm::scale(local,curve::sampleValidated(track.scale,t,glm::vec3{1}));
        auto arm = local * glm::inverse(frame);
        auto const& grip = clip.tracks[left ? clips::LeftGrip : clips::RightGrip];
        if (grip.rotation.empty() && grip.position.empty()) return {arm,arm};
        auto const& bind = gripFrame(left);
        auto g = curve::sampleValidated(grip.position,t,glm::vec3{0});
        return {arm,arm * glm::translate(bind,{-g.x,-g.z,g.y}) * glm::transpose(turn(grip)) * glm::inverse(bind)};
    }
    Layer sample(clips::Bank const& bank, float alpha, bool left) const {
        float weight = smooth(std::lerp(previous.weight[left],current.weight[left],alpha));
        if (!(weight > 0)) return {};
        auto mode = current.mode == None ? previous.mode : current.mode;
        auto clip = find(bank,mode);
        if (!clip) return {};
        double phase = std::lerp(previous.phase,current.phase,double(alpha));
        float t = float(phase-std::floor(phase));
        auto pose = at(*clip,t*clip->length,left);
        if (previous.mode != mode && water(previous.mode)) {
            if (auto old = find(bank,previous.mode)) {
                auto before = at(*old,t*old->length,left);
                pose.arm = blend(before.arm,pose.arm,alpha);
                pose.item = blend(before.item,pose.item,alpha);
            }
        }
        return {pose,weight};
    }
    static glm::mat4 blend(glm::mat4 const& a, glm::mat4 const& b, float t) {
        if (t <= 0) return a;
        if (t >= 1) return b;
        auto rotation = glm::slerp(glm::quat_cast(a),glm::quat_cast(b),t);
        auto result = glm::mat4_cast(glm::normalize(rotation));
        result[3] = glm::mix(a[3],b[3],t);
        return result;
    }
};

// Both sleeves share one Bedrock player draw. Express the left shoulder
// relative to the moving right arm, then undo the pack's rest rotation.
inline clips::ItemBonePose sleeveFromLocal(glm::mat4 const& local) {
    auto angles = clips::boneAngles(glm::mat3(local)) * glm::vec3{-1,1,-1};
    auto shift = (glm::vec3(local[3])-glm::vec3{5,2,0}) * glm::vec3{1,-1,1};
    // The support sleeve is a bone on the main-hand model. Compensate
    // for that parent's size so each editor arm scale stays independent.
    auto scale = glm::length(glm::vec3(local[0]));
    if (std::abs(scale-1.f)<1.e-5f) scale=1.f;
    return {angles-glm::vec3{95,48,-115},shift,scale};
}
inline clips::ItemBonePose travelSleeve(glm::mat4 const& main, glm::mat4 const& support) {
    return sleeveFromLocal(glm::inverse(main * armModelFrame()) * support * armFrame(true));
}
// Both arms are on one actor. When the main arm stays native, solve only
// the left sleeve from Bedrock's actual draw matrix, without moving the actor.
inline bool nativeSleeve(glm::mat4 const& actor,glm::mat4 const& camera,glm::mat4 const& support,
                         clips::ItemBonePose& sleeve) {
    auto det=glm::determinant(glm::mat3(actor));
    if (!(det>1.e-8f) || !std::isfinite(det)) return false;
    auto local=glm::inverse(actor)*camera*support*armFrame(true);
    for (int i=0;i<4;++i)
        if (!std::isfinite(glm::dot(local[i],local[i]))) return false;
    auto length=glm::length(glm::vec3(local[0]));
    if (!(length>.0001f)) return false;
    auto basis=glm::mat3(local)/length;
    auto identity=glm::transpose(basis)*basis;
    for (int i=0;i<3;++i)
        if (!(glm::length(identity[i]-glm::mat3{1}[i])<.001f)) return false;
    sleeve=sleeveFromLocal(local);
    return true;
}
} // namespace punchy
