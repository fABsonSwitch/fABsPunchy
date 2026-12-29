#pragma once
#include "Ownership.h"
#include "Traversal.h"

namespace punchy {
// Feed sleeping/fire state from the local player tick, including frames
// for which the item renderer is skipped. Rendering is deliberately separate.
class ReactionPlayback {
public:
    struct Input {
        bool sleeping{}, onFire{}, equip{}, primaryBusy{}, offItem{}, leftMain{};
        float animationSpeed{5.5f};
    };
    struct Pose {
        clips::Hand main{},off{};
        std::string_view name{};
        float time{};
        bool active{};
    };
private:
    Selection owner{};
    int last{-1};
    double elapsed{};
    float rate{1};
    bool wasSleeping{},wasOnFire{};
    std::string_view playing{};
    float offset{};
    static clips::Clip const* find(clips::Bank const& bank,std::string_view name) {
        auto it=bank.clips.find(name);
        if (it==bank.clips.end()) return nullptr;
        auto const& c=it->second;
        return c.renderable && c.length>0 && c.speed>0 &&
            std::isfinite(c.length) && std::isfinite(c.speed) ? &c : nullptr;
    }
public:
    void cancel() { *this={}; }
    void tick(Selection key,int tick,Input const& in) {
        if (!key.actor || tick<0) { cancel(); return; }
        if (key.actor!=owner.actor || key.dimension!=owner.dimension || tick<last) cancel();
        if (last==tick) return;
        if (key.slot!=owner.slot || key.item!=owner.item || in.primaryBusy || in.equip || in.sleeping)
            playing={};
        // PoseHandler.resolveTimelineSpeed scales these two anim_speed_1
        // tracks by the configured speed. Preserve elapsed time if the
        // slider changes while a reaction is playing.
        if (!playing.empty()) elapsed+=(tick-last)*double(rate);
        rate=std::isfinite(in.animationSpeed) ? std::clamp(in.animationSpeed,.5f,7.f)/5.5f : 1.f;
        owner=key;
        last=tick;
        bool wake=wasSleeping && !in.sleeping;
        bool extinguished=wasOnFire && !in.onFire;
        wasSleeping=in.sleeping;
        if (!in.equip) wasOnFire=in.onFire;
        if (in.primaryBusy || in.equip || in.sleeping) return;
        if (wake && playing.empty()) {
            playing="wake_up";
            elapsed=0;
            offset=in.offItem?.1667f:0.f;
        } else if (extinguished && playing!="put_out_fire") {
            playing="put_out_fire";
            elapsed=0;
            offset=in.offItem?.2083f:0.f;
        }
    }
    Pose sample(clips::Bank const* bank,int tick,float partial,Input const& q) {
        if (playing.empty()) return {};
        if (!bank || tick<last || q.sleeping || q.primaryBusy || q.equip || !(partial>=0 && partial<=1)) {
            playing={};
            return {};
        }
        auto clip=find(*bank,playing);
        if (!clip) { playing={}; return {}; }
        auto stop=q.offItem ? (playing=="wake_up"?1.9167f:3.1667f) : clip->length;
        auto t=offset+float(elapsed+(double(tick-last)+partial)*rate)*.05f*clip->speed;
        if (t>=std::min(stop,clip->length)) { playing={}; return {}; }
        auto hand=[&](bool left) {
            auto h=Traversal::at(*clip,t,left);
            auto const& g=clip->tracks[left ? clips::LeftGrip : clips::RightGrip];
            auto scale=curve::sampleValidated(g.scale,t,glm::vec3{1});
            h.itemVisible=std::abs(scale.x*scale.y*scale.z)>1.e-7f;
            return h;
        };
        return {hand(q.leftMain),hand(!q.leftMain),playing,t,true};
    }
};
} // namespace punchy
