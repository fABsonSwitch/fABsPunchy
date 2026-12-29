#pragma once
#include "Ownership.h"
#include "Traversal.h"
#include <limits>

namespace punchy {
// Tick the vehicle state once, then interpolate both local arms for each
// render. Positive forward/side means forward/left in player controls.
class RidePlayback {
public:
    enum class Kind { None, Horse, Boat };
    struct Input {
        Kind kind{};
        std::uint64_t vehicle{};
        float speed{}, forward{}, side{}; // Horizontal blocks per tick.
        bool mainBusy{},offBusy{},mainItem{},offItem{},leftMain{};
        bool hasPaddles{},paddleLeft{},paddleRight{};
        float phaseLeft{-1},phaseRight{-1}; // Optional fractional paddle cycles.
    };
    struct Pose {
        clips::Hand main{},off{};
        bool animateMain{},animateOff{},oars{},stowOff{},mounting{};
        float phase{},motion{},leftReach{},rightReach{},reverse{};
    };
private:
    using Clip=clips::Clip;
    struct Spring {
        float value{},velocity{};
        void step(float wanted,float omega) {
            float x=value-wanted, b=velocity+omega*x, e=std::exp(-.05f*omega);
            value=std::clamp(wanted+(x+.05f*b)*e,0.f,1.f);
            velocity=value>0 && value<1 ? (velocity-.05f*b*omega)*e : 0.f;
            if (std::abs(value-wanted)<.0001f && std::abs(velocity)<.001f) {
                value=wanted;
                velocity=0;
            }
        }
    };
    struct Frame {
        double phase{};
        float motion{},pace{},drive[2]{};
        Spring reach[2]{},reverse{},twist{};
    } before{}, now{};
    Selection owner{};
    Kind kind{};
    std::uint64_t vehicle{};
    int last{-1},started{},settled{};
    bool stowed{};
    static Clip const* find(clips::Bank const& bank,std::string_view id) {
        auto it=bank.clips.find(id);
        if (it==bank.clips.end()) return nullptr;
        auto const& c=it->second;
        return c.renderable && c.length>0 && c.speed>0 && std::isfinite(c.length) &&
            std::isfinite(c.speed) ? &c : nullptr;
    }
    static float follow(float x,float goal,float seconds) {
        float y=x+(goal-x)*(1.f-std::exp(-.05f/seconds));
        return std::abs(y-goal)<.0001f ? goal : y;
    }
    static glm::mat4 mix(glm::mat4 const& a,glm::mat4 const& b,float u,bool left) {
        if (u<=0) return a;
        if (u>=1) return b;
        // Keep the shoulder fixed while mixing turns across directions.
        auto const& bind=armFrame(left);
        auto inv=glm::inverse(bind);
        return bind*Traversal::blend(inv*a*bind,inv*b*bind,u)*inv;
    }
    void step(Input const& q) {
        before=now;
        if (kind==Kind::Horse) {
            bool moving=q.speed*q.speed>.0004f || q.forward!=0 || q.side!=0;
            now.motion=follow(now.motion,moving?1.f:0.f,moving?.16f:.22f);
            now.phase+=.05;
            return;
        }
        bool back=q.forward<0;
        bool drive[2]{q.paddleLeft,q.paddleRight};
        if (back) {
            drive[0]=q.side>=0;
            drive[1]=q.side<=0;
        } else if (!q.hasPaddles) {
            drive[0]=q.forward>0 || q.side<0;
            drive[1]=q.forward>0 || q.side>0;
        }
        bool moving=drive[0] || drive[1];
        float target=moving ? (back?-.55f:1.25f) : 0.f;
        now.pace=follow(now.pace,target,target*now.pace>=0 && std::abs(target)>std::abs(now.pace)?.06f:.30f);
        now.phase+=.05*now.pace;
        float marker=std::max(q.phaseLeft,q.phaseRight);
        if (moving && !back && std::isfinite(marker) && marker>=0) {
            double diff=marker-now.phase;
            diff-=std::floor(diff+.5);
            if (std::max(now.reach[0].value,now.reach[1].value)<.03f) {
                now.phase+=diff;
                before.phase+=diff;
            } else now.phase+=std::clamp(diff*.1,-.01875,.01875);
        }
        if (moving) now.reverse.step(back?1.f:0.f,10);
        else now.reverse.velocity=0;
        for (int i=0;i<2;++i) {
            auto& f=now.drive[i];
            float wanted=drive[i] ? (back?-.35f:1.f) : 0.f;
            f=follow(f,wanted,f*wanted<0?.12f:std::abs(wanted)>std::abs(f)?.08f:.26f);
        }
        float effort=std::max(std::abs(now.drive[0]),std::abs(now.drive[1]));
        if (!q.mainItem || !q.offItem || q.offBusy) stowed=false;
        else if (!stowed && effort>.3f) { stowed=true; settled=0; }
        else if (stowed && effort<.06f) {
            if (++settled>=14) stowed=false;
        } else settled=0;
        bool freeMain=!q.mainBusy && !q.mainItem;
        bool freeOff=!q.offBusy && (!q.offItem || stowed);
        bool free[2]{q.leftMain?freeMain:freeOff,q.leftMain?freeOff:freeMain};
        for (int i=0;i<2;++i) {
            bool pulls=free[i] && (drive[i] || (moving && !free[1-i]));
            float goal=pulls ? (back?.35f:1.f) : 0.f;
            now.reach[i].step(goal,goal>now.reach[i].value?13.f:8.f);
        }
        now.twist.step(freeMain && freeOff ? 1.f : 0.f,10);
    }
    Pose horse(clips::Bank const& bank,Input const& q,float elapsed,float alpha) const {
        auto idle=find(bank,"newhorse_riding_idle"),loop=find(bank,"newhorse_riding_loop");
        auto mount=find(bank,"newhorse_riding_mount");
        if (!idle && !loop) return {};
        Pose p;
        p.motion=smooth(std::lerp(before.motion,now.motion,alpha));
        p.phase=elapsed;
        p.mounting=mount && elapsed<mount->length+.18f;
        auto arm=[&](bool left) {
            auto sample=[&](Clip const& clip,float t) {
                auto raw=bank.sample(clip,t,left);
                return clips::rebase(raw,bank.rig.sides[left],left).arm;
            };
            auto base=idle?sample(*idle,idle->time(elapsed)):glm::mat4{1};
            if (loop) base=mix(base,sample(*loop,loop->time(elapsed)),p.motion,left);
            if (p.mounting) {
                auto pose=sample(*mount,std::min(elapsed,mount->length));
                if (elapsed<mount->length) base=mix(glm::mat4{1},pose,smooth(elapsed/.14f),left);
                else base=mix(pose,base,smooth((elapsed-mount->length)/.18f),left);
            }
            return clips::Hand{base,base};
        };
        p.animateMain=!q.mainBusy;
        p.animateOff=!q.offBusy;
        if (p.animateMain) p.main=arm(q.leftMain);
        if (p.animateOff) p.off=arm(!q.leftMain);
        return p;
    }
    Pose boat(clips::Bank const& bank,Input const& q,float elapsed,float alpha) const {
        auto row=find(bank,"oar_row"), back=find(bank,"oar_row_back"), rest=find(bank,"oar_rest");
        auto oneLeft=find(bank,"oar_row_left"),oneRight=find(bank,"oar_row_right");
        if (!row || !back || !rest) return {};
        auto value=[&](Spring const& a,Spring const& b) {return std::lerp(a.value,b.value,alpha);};
        Pose p;
        double t=std::lerp(before.phase,now.phase,double(alpha));
        p.phase=float(t-std::floor(t));
        p.reverse=value(before.reverse,now.reverse);
        p.leftReach=value(before.reach[0],now.reach[0]);
        p.rightReach=value(before.reach[1],now.reach[1]);
        p.stowOff=stowed;
        p.animateMain=!q.mainBusy && !q.mainItem;
        p.animateOff=!q.offBusy && (!q.offItem || stowed);
        p.oars=p.animateMain || p.animateOff;
        auto arm=[&](bool left) {
            auto sample=[&](Clip const& clip,float phase) {
                return Traversal::at(clip,phase*clip.length,left).arm;
            };
            auto idle=Traversal::at(*rest,rest->time(elapsed),left).arm;
            auto stroke=mix(sample(*row,p.phase),sample(*back,1-p.phase),p.reverse,left);
            auto result=mix(idle,stroke,left?p.leftReach:p.rightReach,left);
            if (oneLeft && oneRight) {
                auto lower=mix(idle,sample(*oneRight,p.phase),p.rightReach,left);
                auto upper=mix(sample(*oneLeft,p.phase),stroke,p.rightReach,left);
                auto both=mix(lower,upper,p.leftReach,left);
                result=mix(result,both,value(before.twist,now.twist),left);
            }
            return clips::Hand{result,result};
        };
        if (p.animateMain) p.main=arm(q.leftMain);
        if (p.animateOff) p.off=arm(!q.leftMain);
        return p;
    }
public:
    void cancel() { *this={}; }
    Pose update(clips::Bank const* bank,Selection key,int tick,float partial,Input q) {
        if (!bank || !key.actor || !q.vehicle || q.kind==Kind::None || tick<0 ||
            !(partial>=0 && partial<=1) || !std::isfinite(q.speed) ||
            !std::isfinite(q.forward) || !std::isfinite(q.side)) {
            cancel();
            return {};
        }
        if (owner.actor!=key.actor || owner.dimension!=key.dimension || q.vehicle!=vehicle ||
            q.kind!=kind || tick<last || tick-last>40) {
            cancel();
            owner=key;
            vehicle=q.vehicle;
            kind=q.kind;
            started=tick;
            last=tick-1;
        }
        while (last<tick) { step(q); ++last; }
        float elapsed=(float(tick-started)+partial)*.05f;
        return kind==Kind::Horse ? horse(*bank,q,elapsed,partial) : boat(*bank,q,elapsed,partial);
    }
};
} // namespace punchy
