#pragma once
#include "Equip.h"
#include "Ownership.h"
#include "Traversal.h"
#include "SpecialPlayback.h"
#include <array>

namespace punchy {
// Track real hand changes. The renderer may continue to present the old
// stack while the user scrolls through several slots. Never write a stack.
class Change {
public:
    enum class Kind { Ordinary,Sword,Axe,Pick,Hoe,Shovel,Spear,Trident,Mace,Bow,Crossbow,Shield,Rod };
    static constexpr Kind kind(std::string_view id) {
        if(!id.starts_with("minecraft:"))return Kind::Ordinary;
        id.remove_prefix(10);
        if(id=="trident")return Kind::Trident;
        if(id=="mace")return Kind::Mace;
        if(id=="bow")return Kind::Bow;
        if(id=="crossbow")return Kind::Crossbow;
        if(id=="shield")return Kind::Shield;
        if(id=="fishing_rod")return Kind::Rod;
        auto cut=id.find('_');
        if(cut==id.npos)return Kind::Ordinary;
        auto tier=id.substr(0,cut);
        if(tier!="wooden" && tier!="stone" && tier!="copper" && tier!="iron" &&
           tier!="golden" && tier!="diamond" && tier!="netherite")return Kind::Ordinary;
        id.remove_prefix(cut+1);
        if(id=="sword")return Kind::Sword;
        if(id=="axe")return Kind::Axe;
        if(id=="pickaxe")return Kind::Pick;
        if(id=="hoe")return Kind::Hoe;
        if(id=="shovel")return Kind::Shovel;
        return id=="spear"?Kind::Spear:Kind::Ordinary;
    }
    // 3.2d's default_animations assigns hand_in/out. Only SPEAR has a
    // custom hand_in entry. The inventory also contains unassigned clips.
    static constexpr std::string_view raiseName(Kind weapon) {
        return weapon==Kind::Spear?"hand_in_spear":"hand_in";
    }
    bool playing() const {
        return !active.empty() || equip[0].phase!=Equip::Idle || equip[1].phase!=Equip::Idle;
    }
    enum class Hold { Free,Use,ConsumeMain,ConsumeOff,Throw,GuardMain,GuardOff,Ranged };
    static Hold occupation(SpecialPlayback::Pose const& action,bool nativeUse,bool consume,
                           bool acceptedUse,bool useLeft) {
        using A=SpecialPlayback::Action;
        if(consume || acceptedUse)return useLeft?Hold::ConsumeOff:Hold::ConsumeMain;
        if(action.active && action.action==A::Guard)return action.left?Hold::GuardOff:Hold::GuardMain;
        if(action.active && action.action==A::Throw)return Hold::Throw;
        // Only a draw or recoil on the confirmed main stack takes over a
        // pending equip. A displaced timer alone still defers the change.
        if(action.active && !action.left && (action.action==A::Bow || action.action==A::Load ||
                                             action.action==A::Shot))return Hold::Ranged;
        return nativeUse || action.active?Hold::Use:Hold::Free;
    }
    struct Hands {
        Equip::Token main{-1},off{-1};
        bool operator==(Hands const&) const = default;
        bool single() const {return (main==-1)!=(off==-1);}
        bool reversed(Hands old) const {return single() && old.main==off && old.off==main;}
    };
    bool wantsPass(Hands held) const {
        return !active.empty() || (last>=0 && held.reversed(previous));
    }
    // Item-specific arm tuning passes between hands around the swap cue.
    // The ordinary clip draws one stack. During a toss both arms reach for it.
    struct PassProfile {
        float share[2]{},meeting{};
        static PassProfile at(bool toLeft,float t,float exchange,float length,float incoming) {
            PassProfile out;
            out.share[toLeft]=incoming+(1.f-incoming)*smooth(t/std::max(.001f,exchange));
            out.share[!toLeft]=1.f-smooth((t-exchange)/std::max(.001f,.6f*(length-exchange)));
            float distance=t<exchange?(exchange-t)/std::max(.001f,exchange):(t-exchange)/.25f;
            out.meeting=.85f*(1.f-smooth(distance));
            return out;
        }
        void blendFrom(PassProfile const& from,float fraction) {
            float u=smooth(fraction);
            for(int i=0;i<2;++i) share[i]=from.share[i]+u*(share[i]-from.share[i]);
            meeting=from.meeting+u*(meeting-from.meeting);
        }
    };
    struct Pose {
        clips::Hand main{},off{};
        bool mainActive{},offActive{},transfer{},left{};
        bool raising{};
        float flight{-1},flightTicks{};
        PassProfile profile{};
        std::string_view name{};
    };
    static glm::vec3 palm(bool left) {
        return glm::vec3(armFrame(left)*glm::vec4{left?1.f:-1.f,8,0,1});
    }
    static void pin(glm::mat4 const& arm,glm::mat4& item,glm::vec3 pivot) {
        auto contact=glm::vec4(pivot,1.f);
        item[3]+=arm*contact-item*contact;
    }
    static glm::vec3 arc(glm::vec3 a, glm::vec3 b, float fraction, float ticks) {
        auto t=std::clamp(fraction,0.f,1.f);
        // Normalised ballistic path. At either cue the item touches its hand.
        auto p=glm::mix(a,b,t);
        p.y+=.02f*ticks*ticks*t*(1.f-t);
        return p;
    }
private:
    using Clip=clips::Clip;
    Equip equip[2]{};
    EquipBlend blend[2]{};
    Selection owner{};
    Owner provider{};
    void const* world{};
    Hands previous{};
    int last{-1},swapped{-1},turn{-1};
    double start{};
    float offset{};
    int thrown{-1};
    bool throwing{};
    bool toLeft{},delivered{};
    bool lantern[2]{};
    std::string_view active{};
    float exchange{},incoming{};
    PassProfile profile{},origin{};
    double easeStart{-1};
    std::array<float,3> launch{},catchAt{};
    static Clip const* find(clips::Bank const& bank,std::string_view name,bool left=false) {
        auto selected=bank.pick(name,name=="hand_out"?"handout":"handin",left);
        if (!selected) return nullptr;
        auto const& c=*selected;
        return !c.v2 && c.renderable && c.length>0 && c.speed>0 &&
            std::isfinite(c.length) && std::isfinite(c.speed)?&c:nullptr;
    }
    bool pass(clips::Bank const& bank,double now,bool left,bool resume=false) {
        auto name=left?"swap_item_right":"swap_item_back_right";
        auto clip=find(bank,name);
        if(!clip)return false;
        for(auto const& cue:clip->cues) {
            if(cue.kind!=clips::Cue::Timeline || !(cue.time>0 && cue.time<clip->length))continue;
            if(cue.value!="swap_items;" && cue.value!="swap_item;" && cue.value!="swap_end;")continue;
            exchange=cue.time;
            incoming=active.empty()?0.f:profile.share[left];
            if(active.empty())easeStart=-1;
            else if(turn>=0){origin=profile;easeStart=now;}
            active=name;turn=-1;start=now;delivered=resume;toLeft=left;
            offset=resume?exchange+.1f:0.f;
            return true;
        }
        return false;
    }
    bool toss(clips::Bank const& bank,double now,bool left) {
        auto clip=find(bank,"swap_item_toss_right");
        if(!clip)return false;
        unsigned pairs=0;
        bool pending=false;
        for(auto const& cue:clip->cues) {
            if(cue.kind!=clips::Cue::Timeline || !(cue.time>=0 && cue.time<=clip->length))continue;
            if(cue.value=="swap_throw;") {
                if(pending || pairs>=3 || (pairs && cue.time<=catchAt[pairs-1]))return false;
                launch[pairs]=cue.time;
                pending=true;
            } else if(cue.value=="swap_item;" || cue.value=="swap_items;" || cue.value=="swap_end;") {
                if(!pending || cue.time<=launch[pairs])return false;
                catchAt[pairs++]=cue.time;
                pending=false;
            }
        }
        if(pairs!=3 || pending)return false;
        origin=profile;easeStart=now;
        turn=left?1:0;
        offset=left?catchAt[0]:0.f;
        start=now;
        active="swap_item_toss_right";
        return true;
    }
    static clips::Hand at(Clip const& clip,float t,bool left) {
        auto pose=Traversal::at(clip,t,left);
        auto const& scale=clip.tracks[left?clips::LeftGrip:clips::RightGrip].scale;
        if(!scale.empty()) {
            auto const& bind=Traversal::gripFrame(left);
            auto size=curve::sampleValidated(scale,t,glm::vec3{1});
            pose.item=pose.item*glm::scale(bind,size)*glm::inverse(bind);
        }
        return pose;
    }
    float time(Clip const& clip,double now) const {
        // 3.2d cancels the global rate when resolving equip and pass clips.
        return offset+float((now-start)*.05)*clip.speed;
    }
    Pose sample(clips::Bank const& bank,double now,int tick,bool targetLeft) {
        for(int attempt=0; attempt<3 && !active.empty(); ++attempt) {
            auto clip=find(bank,active);
            if(!clip)break;
            auto t=time(*clip,now);
            Pose out;
            if(turn<0) {
                if(t>=exchange)delivered=true;
                out.left=delivered?toLeft:!toLeft;
            } else {
                while(turn<3 && t>=catchAt[turn]) {
                    ++turn;
                    if(bool(turn%2)==targetLeft && tick-swapped>4) {
                        if(!pass(bank,now,targetLeft,true))active={};
                        break;
                    }
                }
                if(turn<0 || active.empty())continue;
                if(turn==3) {
                    turn=1;
                    offset-=catchAt[2]-catchAt[0];
                    continue;
                }
                out.left=turn%2==1;
                if(t>=launch[turn]) {
                    float duration=catchAt[turn]-launch[turn];
                    out.flight=(t-launch[turn])/duration;
                    out.flightTicks=20.f*duration;
                }
            }
            if(!(t>=0 && t<clip->length))break;
            profile=turn<0?PassProfile::at(toLeft,t,exchange,clip->length,incoming):PassProfile{{1,1},0};
            if(easeStart>=0)profile.blendFrom(origin,float((now-easeStart)/3.));
            out.profile=profile;
            out.main=at(*clip,t,false);
            out.off=at(*clip,t,true);
            out.transfer=out.mainActive=out.offActive=true;
            out.name=active;
            return out;
        }
        active={};
        return {};
    }
public:
    // An accepted attack cancels an equip. A switch during an older
    // attack instead carries its last visible transform into hand_out.
    void rememberAction(clips::Hand const& pose) {blend[0].remember(pose);}
    bool mainChanged(Selection key,Equip::Token token) const {
        auto const& e=equip[0];
        if(e.slot<0 || key.actor!=owner.actor || key.dimension!=owner.dimension)return false;
        if(token==-1 && e.target==-1)return false;
        return key.slot!=e.slot || token!=e.target;
    }
    bool mainPlaying() const {return !active.empty() || equip[0].phase!=Equip::Idle;}
    Pose update(clips::Bank const* bank,Selection key,void const* level,Owner who,int tick,
                float partial,float rate,Hands held,Hands drawn,bool allowed,bool allowPass,
                bool mainLantern=false,bool offLantern=false,
                Kind mainKind=Kind::Ordinary,Kind offKind=Kind::Ordinary,Hold hold=Hold::Free,
                bool forcedVisible=false) {
        if(!allowed || !bank || !key.actor || !level || tick<0 || !(partial>=0 && partial<=1) ||
           !std::isfinite(rate) || rate<=0 || !(who==Owner::Standalone || who==Owner::Build || who==Owner::Idle)) {
            *this={};
            return {};
        }
        if(tick<last || tick-std::int64_t(last)>4 || key.actor!=owner.actor || key.dimension!=owner.dimension ||
           !sameEquipProvider(provider,who) || level!=world)*this={};
        bool sameSlot=key.slot==owner.slot;
        if(!sameSlot)thrown=-1;
        if(hold==Hold::Throw && !throwing)thrown=tick;
        throwing=hold==Hold::Throw;
        // A trident can leave the slot before the native use timer ends.
        // Suppress its empty result, but allow a new slot immediately.
        bool recent=thrown>=0 && tick-thrown<=12;
        if(recent && hold==Hold::Free)hold=Hold::Use;
        allowPass=allowPass && hold==Hold::Free;
        bool reverse=last>=0 && allowPass && sameSlot && held.reversed(previous);
        bool exchanging=last>=0 && sameSlot && held!=previous &&
            held.main==previous.off && held.off==previous.main;
        bool interrupted=!allowPass || !sameSlot || (!reverse && previous!=held);
        owner=key;last=tick;provider=who;world=level;previous=held;
        // The hook, arm profile and pendulum are shared across all lanterns.
        // Keep an in-progress raise intact when only the finish changes.
        for(int i=0;i<2;++i) {
            bool family=i?offLantern:mainLantern;
            auto& e=equip[i];
            if(family && lantern[i] && e.slot>=0) {
                e.slot=i?0:key.slot;
                e.target=i?held.off:held.main;
                e.previous=i?drawn.off:drawn.main;
            }
            lantern[i]=family;
        }
        double now=double(tick)+partial;
        if(interrupted)active={};
        if(reverse) {
            if(active.empty())pass(*bank,now,held.off!=-1);
            else if(turn<0) {
                // The last frame may be before the exchange cue, even if
                // this reversal is after it. Resolve possession at now.
                auto clip=find(*bank,active);
                bool caught=delivered || (clip && time(*clip,now)>=exchange);
                bool left=caught?toLeft:!toLeft;
                if(tick-swapped>7 || !toss(*bank,now,left)) {
                    if(!pass(*bank,now,held.off!=-1))active={};
                }
            }
            swapped=tick;
        }
        if(!active.empty()){
            blend[0]=blend[1]={};
            equip[0].observe(key.slot,drawn.main,held.main);
            equip[1].observe(0,drawn.off,held.off);
            return sample(*bank,now,tick,held.off!=-1);
        }
        Pose out;
        for(int i=0;i<2;++i) {
            auto& e=equip[i];
            auto desired=i?held.off:held.main;
            auto shown=i?drawn.off:drawn.main;
            int slot=i?0:key.slot;
            bool guard=hold==Hold::GuardMain || hold==Hold::GuardOff;
            bool occupied=guard ? (i!=0)==(hold==Hold::GuardOff) : hold!=Hold::Free;
            if(occupied) {
                blend[i]={};
                bool result=guard || hold==(i?Hold::ConsumeOff:Hold::ConsumeMain) ||
                    (!i && hold==Hold::Ranged) ||
                    (!i && (throwing || recent) && desired==-1);
                if(e.slot<0 || result)e.observe(slot,shown,desired);
                else e.phase=Equip::Idle;
                continue;
            }
            auto name=raiseName(i?offKind:mainKind);
            auto lower=find(*bank,"hand_out",i!=0),ordinary=find(*bank,"hand_in",i!=0);
            auto raise=name=="hand_in"?ordinary:find(*bank,name,i!=0);
            if(!raise){raise=ordinary;name="hand_in";}
            if(!lower && !raise) {
                blend[i]={};
                e.observe(slot,shown,desired);
                continue;
            }
            // A third scroll may force another displayed stack while
            // the previous hand_in is still active. Do not briefly
            // lower that incoming model before starting its own raise.
            bool forced=!i && forcedVisible && (slot!=e.slot || desired!=e.target);
            auto previousPhase=e.phase;
            float t=e.update(tick,partial,slot,shown,desired,1.f,true,
                             lower?lower->speed:1.f,raise?raise->speed:1.f,
                             lower?lower->length:1.f,raise?raise->length:1.f,exchanging,!lower || forced);
            if(e.phase==Equip::Raise && (!raise || (i && desired==-1)))e.phase=Equip::Idle;
            if(e.phase==Equip::Idle || (e.phase==Equip::Lower && !lower)) {
                blend[i]={};
                continue;
            }
            auto const& clip=e.phase==Equip::Lower?*lower:*raise;
            bool left=i!=0;
            auto pose=equipFrame(bank->sample(clip,t,left),palm(left));
            pose=blend[i].sample(pose,clip,t,e.phase!=previousPhase || forced,
                                 glm::vec3(armFrame(left)[3]),palm(left));
            if(i){out.off=pose;out.offActive=true;}
            else {
                out.main=pose;out.mainActive=true;
                out.raising=e.phase==Equip::Raise;
                out.name=out.raising?name:"hand_out";
            }
        }
        return out;
    }
};
} // namespace punchy
