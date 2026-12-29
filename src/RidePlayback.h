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

        float pitch{},headYaw{}; // Degrees relative to the controlled boat.
        float ridingBase[2]{1,1};
        bool horseKey{};
        int mountedAt{-1}; // Shared with camera setup, including skipped first-person frames.

        // Keep the vehicle ID for water and flight suppression. Only the
        // first-person paddle pose and its boarding transition are optional.
        void disableRowing() {
            if (kind==Kind::Boat) kind=Kind::None;
        }

        // Vanilla Bedrock hulls point east at zero yaw. Java's rowing
        // reference and player view both measure from south (+Z).
        static float boatLook(float viewYaw,float hullYaw) {
            return std::remainder(viewYaw-(hullYaw-90.f),360.f);
        }

        // The active hand owns its foreground pose. A two-handed clip
        // owns both, while the other hand can otherwise continue rowing.
        void claim(bool off,bool dual=false,float base=1.f) {
            mainBusy|=!off || dual;
            offBusy|=off || dual;
            ridingBase[off]=std::min(ridingBase[off],std::clamp(base,0.f,1.f));
        }

        // BoatPaddles.onForearm leaves the paddle grip free for a worn
        // shield. Active guarding still belongs to the action controller.
        static bool occupiesGrip(std::string_view id) {
            return !id.empty() && id!="minecraft:shield";
        }
        // MovementIntent resolves each axis separately, falling back to
        // the processed button state when the vehicle consumes an axis.
        void steer(bool up,bool down,bool left,bool right) {
            // HorseRidingStateMachine uses MovementIntent.any(). Opposite
            // buttons can both be down even if an axis was consumed.
            if (kind==Kind::Horse && vehicle) {
                horseKey=up || down || left || right;
                return;
            }
            if (kind!=Kind::Boat || !vehicle) return;
            if (std::abs(forward)<=.001f) forward=up ? 1.f : down ? -1.f : 0.f;
            if (std::abs(side)<=.001f) side=float(left)-float(right);
        }
        void paddles(bool left,bool right) {
            hasPaddles=left || right;
            paddleLeft=left;
            paddleRight=right;
        }
    };
    struct Boarding {
        std::uint64_t boat{};
        int first{-1};
        // Allow the accepted click to play on foot, then retire only
        // the boarding interaction when the controlling seat arrives.
        bool retire(Input const& ride,int tick,int trigger) {
            if (ride.kind!=Kind::Boat || !ride.vehicle) { *this={}; return false; }
            if (ride.vehicle!=boat || tick<first) {
                boat=ride.vehicle;
                first=tick;
            }
            return tick-first<6 && trigger>=0 && trigger<=first;
        }
    };
    struct Pose {
        clips::Hand main{},off{};
        bool animateMain{},animateOff{},oars{},stowOff{},mounting{};
        float phase{},motion{},leftReach{},rightReach{},reverse{},offDrop{};
    };
private:
    using Clip=clips::Clip;
    struct Spring {
        float value{},velocity{};
        void step(float wanted,float omega,bool settle=false) {
            float x=value-wanted, b=velocity+omega*x, e=std::exp(-.05f*omega);
            value=std::clamp(wanted+(x+.05f*b)*e,0.f,1.f);
            velocity=value>0 && value<1 ? (velocity-.05f*b*omega)*e : 0.f;
            if (settle && std::abs(value-wanted)<.0001f && std::abs(velocity)<.001f) {
                value=wanted;
                velocity=0;
            }
        }
    };
    struct Frame {
        double phase{};
        float motion{},pace{},drive[2]{},pitch{},headYaw{};
        float ridingBase[2]{1,1};
        Spring reach[2]{},reverse{},twist{};
    } before{}, now{};
    Selection owner{};
    Kind kind{};
    std::uint64_t vehicle{};
    float paddleAngle[2]{};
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
    // BoatDriver swaps item and oar at the bottom of ArmHandoff's
    // three-tick dip. Raising the new grip takes another four ticks.
    int dip{7};
    bool offOar{};
    void stow(Input const& q,float effort) {
        bool previous=stowed;
        if (!q.mainItem || !q.offItem || q.offBusy) {
            stowed=false;
            settled=0;
        } else if (!stowed && effort>.3f) {
            stowed=true;
            settled=0;
        } else if (stowed && effort<.06f) {
            if (++settled>=14) stowed=false;
        } else settled=0;
        if (q.offBusy || !q.offItem) dip=7;
        else if (previous!=stowed) {
            // Catch a reversal before the swap without hiding a visible
            // stack. A hand already on the oar needs no second handoff.
            dip=offOar==stowed ? 7 : last<started ? 3 : 0;
        } else if (dip<7) ++dip;
        offOar=!q.offBusy && (!q.offItem || (dip<3 ? !stowed : stowed));
    }
    float drop(float partial) const {
        if (dip>=7) return 0;
        float t=float(dip)+partial;
        if (t<3) return .85f*(t/3)*(t/3);
        float remaining=(7-t)/4;
        return .85f*remaining*remaining*remaining;
    }

    void step(Input const& q) {
        before=now;
        if (kind==Kind::Horse) {
            bool moving=q.speed*q.speed>.0004f || q.horseKey ||
                        std::abs(q.forward)>.001f || std::abs(q.side)>.001f;
            now.motion=follow(now.motion,moving?1.f:0.f,moving?.16f:.22f);
            for (int i=0;i<2;++i)
                now.ridingBase[i]=follow(now.ridingBase[i],q.ridingBase[i],.12f);
            now.phase+=.05;
            return;
        }
        now.pitch=std::isfinite(q.pitch) ? std::clamp(q.pitch,-90.f,90.f) : 0.f;
        now.headYaw=std::isfinite(q.headYaw) ? std::remainder(q.headYaw,360.f) : 0.f;
        if (last<started) before=now;
        bool back=q.forward<0;
        bool drive[2]{q.paddleLeft,q.paddleRight};
        if (!q.hasPaddles) {
            drive[0]=q.forward>0 || q.side<0;
            drive[1]=q.forward>0 || q.side>0;
        }
        // AbstractBoat advances each active paddle by pi/8 per 20 Hz tick.
        // A stopped paddle resets even while the other keeps turning.
        for (int i=0;i<2;++i)
            paddleAngle[i]=drive[i] ? paddleAngle[i]+.3926991f : 0.f;
        if (back) {
            drive[0]=q.side>=0;
            drive[1]=q.side<=0;
        }
        bool moving=drive[0] || drive[1];
        float target=moving ? (back?-.55f:1.25f) : 0.f;
        now.pace=follow(now.pace,target,target*now.pace>=0 && std::abs(target)>std::abs(now.pace)?.06f:.30f);
        now.phase+=.05f*now.pace;
        float marker=std::fmax(q.phaseLeft,q.phaseRight);
        if (!(marker>=0) || !std::isfinite(marker))
            marker=std::max(paddleAngle[0],paddleAngle[1])/6.2831855f;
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
        stow(q,effort);
        bool freeMain=!q.mainBusy && !q.mainItem;
        bool freeOff=offOar;
        bool free[2]{q.leftMain?freeMain:freeOff,q.leftMain?freeOff:freeMain};
        for (int i=0;i<2;++i) {
            bool pulls=free[i] && (drive[i] || (moving && !free[1-i]));
            float goal=pulls ? (back?.35f:1.f) : 0.f;
            now.reach[i].step(goal,goal>now.reach[i].value?13.f:8.f,true);
        }
        now.twist.step(freeMain && freeOff ? 1.f : 0.f,10);
    }
    // HorseRidingStateMachine blends raw v2 channels. The rotations
    // pivot about each shoulder before its rest rotation is applied.
    struct RidingKey {
        glm::vec3 position{0},angles{0},scale{1};
        static RidingKey at(clips::Channels const& c,float t) {
            return {curve::sampleValidated(c.position,t,glm::vec3{0}),
                    curve::sampleValidated(c.rotation,t,glm::vec3{0}),
                    curve::sampleValidated(c.scale,t,glm::vec3{1})};
        }
        static RidingKey blend(RidingKey const& a,RidingKey const& b,float w) {
            auto turn=b.angles-a.angles;
            for (int i=0;i<3;++i) {
                turn[i]=std::fmod(turn[i],360.f);
                if (std::abs(turn[i])>180) turn[i]-=std::copysign(360.f,turn[i]);
            }
            return {glm::mix(a.position,b.position,w),a.angles+turn*w,glm::mix(a.scale,b.scale,w)};
        }
        glm::mat4 frame(glm::vec3 pivot) const {
            // The v2 loader negates position Y. Bedrock camera space
            // then flips model Y and Z and converts pixels to blocks.
            auto p=position*glm::vec3{1,1,-1}/16.f;
            auto r=glm::radians(angles);
            auto m=glm::translate(glm::mat4{1},pivot+p);
            m=glm::rotate(m,-r.z,{0,0,1});
            m=glm::rotate(m,-r.y,{0,1,0});
            m=glm::rotate(m, r.x,{1,0,0});
            return glm::translate(glm::scale(m,scale),-pivot);
        }
    };
    static RidingKey mountCamera(Clip const& clip,float elapsed) {
        float weight=smooth(elapsed/.14f)*(1-smooth((elapsed-clip.length)/.18f));
        auto root=RidingKey::at(clip.tracks[clips::Camera],std::min(elapsed,clip.length));
        return RidingKey::blend({},root,weight);
    }
    Pose horse(clips::Bank const& bank,Input const& q,float elapsed,float alpha) const {
        auto idle=find(bank,"newhorse_riding_idle"),loop=find(bank,"newhorse_riding_loop");
        auto mount=find(bank,"newhorse_riding_mount");
        if (!idle && !loop) return {};
        Pose p;
        p.motion=smooth(std::lerp(before.motion,now.motion,alpha));
        p.phase=elapsed;
        p.mounting=mount && elapsed<mount->length+.18f;
        glm::mat4 camera{1};
        float time{},entry{},release{};
        if (p.mounting) {
            // The mount uses raw seconds. Only idle and loop use speed.
            time=std::min(elapsed,mount->length);
            entry=smooth(elapsed/.14f);
            release=smooth((elapsed-mount->length)/.18f);
            camera=mountCamera(*mount,elapsed).frame(glm::vec3{0});
        }
        auto arm=[&](bool left) {
            auto side=left ? clips::LeftArm : clips::RightArm;
            auto sample=[&](Clip const* c) {
                return c ? RidingKey::at(c->tracks[side],c->time(elapsed)) : RidingKey{};
            };
            auto pose=RidingKey::blend(sample(idle),sample(loop),p.motion);
            if (p.mounting) {
                auto const& c=mount->tracks[side];
                // The stock mount only keys the left arm. The right arm
                // keeps following the running idle/loop underneath.
                bool keyed=!c.position.empty() || !c.rotation.empty() || !c.scale.empty();
                if (keyed) pose=RidingKey::blend(RidingKey::at(c,time),pose,release);
                if (entry<1) pose=RidingKey::blend({},pose,entry);
            }
            // HorseRidingStateMachine applies the hand-specific riding
            // weight to the authored channels after the mount transition.
            bool off=left!=q.leftMain;
            float weight=std::lerp(before.ridingBase[off],now.ridingBase[off],alpha);
            if (weight<1) pose=RidingKey::blend({},pose,weight);
            auto base=camera*pose.frame(glm::vec3(armFrame(left)[3]));
            return clips::Hand{base,base};
        };
        p.animateMain=!q.mainBusy;
        p.animateOff=!q.offBusy;
        if (p.animateMain) p.main=arm(q.leftMain);
        if (p.animateOff) p.off=arm(!q.leftMain);
        return p;
    }
    // RowingRig.turnWithPitch softens the pitch around a point in eye
    // space, then follows the player's yaw relative to the boat. Java eye
    // space has the opposite X and Z axes from this renderer.
    static glm::mat4 eye(float pitch,float yaw) {
        constexpr glm::vec3 pivot{0,-.188f,.01f},x{1,0,0},y{0,1,0};
        float a=std::abs(pitch);
        float soft=a<=24 ? pitch : std::copysign(24.f+12.f*std::tanh((a-24.f)/12.f),pitch);
        glm::mat4 result{1};
        if (std::abs(yaw)>=.001f) {
            result=glm::rotate(result,-glm::radians(pitch),x);
            result=glm::rotate(result,glm::radians(yaw),y);
            result=glm::rotate(result,glm::radians(pitch),x);
        }
        if (std::abs(1.88f*soft)>=.001f) {
            result=glm::translate(result,pivot);
            result=glm::rotate(result,-glm::radians(1.88f*soft),x);
            result=glm::translate(result,-pivot);
        }
        return result;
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
        p.stowOff=q.offItem && !q.offBusy && (dip<3 ? !stowed : stowed);
        if (q.offItem && !q.offBusy) p.offDrop=drop(alpha);
        p.animateMain=!q.mainBusy && !q.mainItem;
        p.animateOff=!q.offBusy && (!q.offItem || p.stowOff);
        p.oars=p.animateMain || p.animateOff;
        auto view=eye(std::lerp(before.pitch,now.pitch,alpha),
                      before.headYaw+alpha*std::remainder(now.headYaw-before.headYaw,360.f));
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
            result=view*result;
            return clips::Hand{result,result};
        };
        if (p.animateMain) p.main=arm(q.leftMain);
        if (p.animateOff) p.off=arm(!q.leftMain);
        return p;
    }
public:
    static Clip const* mountTrack(clips::Bank const& bank) {
        if (!find(bank,"newhorse_riding_idle") && !find(bank,"newhorse_riding_loop")) return nullptr;
        return find(bank,"newhorse_riding_mount");
    }
    static glm::vec3 mountAngles(clips::Clip const& clip,float elapsed) {
        return mountCamera(clip,elapsed).angles;
    }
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
        int start=kind==Kind::Horse && q.mountedAt>=0 && q.mountedAt<=tick ? q.mountedAt : started;
        float elapsed=(float(tick-start)+partial)*.05f;
        return kind==Kind::Horse ? horse(*bank,q,elapsed,partial) : boat(*bank,q,elapsed,partial);
    }
};
} // namespace punchy
