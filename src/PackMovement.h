#pragma once

#include "ClipBank.h"
#include <algorithm>
#include <array>
#include <cmath>

namespace punchy {
// Optional first-person pack locomotion. The bundled 3.2d pack enables
// three sprint directions, jump and land. Disabled clip names must never
// displace the procedural idle, walk or unavailable directional animation.
class PackMovement {
public:
    struct Input {
        float side{}, forward{}, speed{}, height{}, vy{};
        bool sprint{}, ground{}, flying{}, launch{}, overWater{};
    };
    struct Sample {
        float procedural{1};
        glm::vec3 position{}, degrees{};
        glm::mat4 transform(bool left) const {
            if (glm::dot(position,position)<1.e-7f && glm::dot(degrees,degrees)<1.e-7f)
                return glm::mat4{1};
            // Java applies the keyframe in the parent axes around the
            // shoulder, before the arm's own rest rotation and item pose.
            auto parent=glm::scale(glm::mat4{1},glm::vec3{1,-1,-1}/16.f);
            auto pivot=glm::translate(parent,{left ? 11.f : -11.f,11.4f,-7.f});
            auto m=glm::translate(pivot,position);
            auto r=glm::radians(degrees);
            m=glm::rotate(m,r.z,{0,0,1});
            m=glm::rotate(m,r.y,{0,1,0});
            m=glm::rotate(m,r.x,{1,0,0});
            return m*glm::inverse(pivot);
        }
    };
private:
    enum Air { None, Jump, Fall, Land };
    struct Layer {
        Air from{}, to{};
        float duration{}, prevAge{}, age{}, prevWeight{}, weight{};
        bool full() const { return weight>=1 && prevWeight>=1; }
    };
    struct Ground {
        float phase{}, moving{}, sprint{}, visible{1};
        std::array<float,3> direction{};
    } previous, current;
    // The longest fade is 0.45 seconds. At most one state can enter per tick.
    std::array<Layer,12> layers{};
    unsigned count{}, airborne{};
    bool enabled{}, grounded{}, flying{}, jumped{}, fromFlight{};
    float peak{};
    static constexpr std::array<std::string_view,3> run{
        "punchy_moves_sprint","punchy_moves_sprint_left","punchy_moves_sprint_right"};
    static constexpr std::array<std::string_view,4> air{"","punchy_moves_jump","punchy_moves_fall","punchy_moves_land"};
    static clips::Clip const* find(clips::Bank const& bank,std::string_view name) {
        auto it=bank.clips.find(name);
        return it!=bank.clips.end() && it->second.renderable && it->second.length>0 ? &it->second : nullptr;
    }
    static float smooth(float x) {
        x=std::clamp(x,0.f,1.f);
        return x*x*(3.f-2.f*x);
    }
    static float mix(float a,float b,float t) { return a+t*(b-a); }
    static Sample blend(Sample a,Sample b,float t) {
        t=std::clamp(t,0.f,1.f);
        a.position+=(b.position-a.position)*t;
        for (int i=0;i<3;++i) {
            float delta=std::fmod(b.degrees[i]-a.degrees[i],360.f);
            if (delta>180) delta-=360.f;
            if (delta<-180) delta+=360.f;
            a.degrees[i]+=delta*t;
        }
        return a;
    }
    static Sample pose(clips::Clip const& clip,bool left,float time) {
        auto const& c=clip.tracks[left ? clips::LeftArm : clips::RightArm];
        return {1,curve::sampleValidated(c.position,time,{})*glm::vec3{1,-1,1},
                  curve::sampleValidated(c.rotation,time,{})};
    }
    Air state() const { return count ? layers[count-1].to : None; }
    void transition(Air next,float duration) {
        if (state()==next) return;
        float initial=duration>0 ? 0.f : 1.f;
        auto last=state();
        layers[count++]={last,next,duration,0,0,initial,initial};
    }
    void advance(float landLength) {
        unsigned discard{};
        for (unsigned i=0;i<count;++i) {
            auto& a=layers[i];
            a.prevAge=a.age;
            a.age+=.05f;
            a.prevWeight=a.weight;
            a.weight=a.duration>0 ? std::min(1.f,a.weight+.05f/a.duration) : 1.f;
            // Anything under a fully opaque layer is permanently hidden.
            if (a.full()) discard=i;
        }
        if (discard) {
            count-=discard;
            for (unsigned i=0;i<count;++i) layers[i]=layers[i+discard];
        }
        if (count && state()==None && layers[count-1].full()) count=0;
        current.visible=1;
        if (!count) return;
        auto const& top=layers[count-1];
        if (top.to==Land) {
            float reveal=landLength>0 ? smooth((top.age/landLength-.55f)/.45f) : 1.f;
            current.visible=top.from==None ? mix(1,reveal,top.weight) : reveal;
        } else if (top.to==None) current.visible=smooth(top.weight);
        else current.visible=top.from==None ? 1-smooth(top.weight) : 0;
    }
public:
    bool active() const { return enabled; }
    void reset() { if (enabled) *this={}; }
    void step(clips::Bank const& bank,Input q) {
        if (!std::isfinite(q.side) || !std::isfinite(q.forward) || !std::isfinite(q.speed) ||
            !std::isfinite(q.height) || !std::isfinite(q.vy) || q.speed<0) { reset(); return; }
        auto land=find(bank,air[Land]);
        auto length=land ? land->length : 0.f;
        if (!land && !find(bank,air[Jump]) && !find(bank,air[Fall]) &&
            !find(bank,run[0]) && !find(bank,run[1]) && !find(bank,run[2])) { reset(); return; }
        q.side=std::clamp(q.side,-1.f,1.f);
        q.forward=std::clamp(q.forward,-1.f,1.f);
        bool moving=q.speed>.02f || std::abs(q.side)>.01f || std::abs(q.forward)>.01f;
        float sprint=q.sprint && moving ? 1.f : 0.f;
        std::array<float,3> target{};
        if (q.side>.01f) target[1]=q.side*sprint;
        else if (q.side<-.01f) target[2]=-q.side*sprint;
        else target[0]=std::max(0.f,q.forward)*sprint;
        previous=current;
        if (!enabled) {
            enabled=true;
            grounded=q.ground;
            flying=q.flying;
            airborne=q.ground ? 0 : 1;
            peak=q.height;
            current.direction=target;
            current.sprint=sprint;
            current.moving=moving ? 1.f : 0.f;
            previous=current;
        } else {
            static float const direction=1-std::exp(-.05f/.18f);
            static float const motion=1-std::exp(-.05f/.2f);
            for (unsigned i=0;i<3;++i)
                current.direction[i]=mix(current.direction[i],target[i],direction);
            current.sprint=mix(current.sprint,sprint,motion);
            current.moving=mix(current.moving,moving ? 1.f : 0.f,motion);
        }
        current.phase+=.05f*mix(std::clamp(.65f+3.6f*q.speed,.75f,1.45f),
                               std::clamp(.95f+3.8f*q.speed,1.1f,1.9f),current.sprint);
        bool start=!q.flying && !q.ground && (grounded || flying);
        bool landing=!q.flying && !flying && !grounded && q.ground && airborne>=2;
        if (start) { jumped=!flying && q.vy>.08f; fromFlight=flying; }
        peak=(q.ground || q.flying || start) ? q.height : std::max(peak,q.height);
        bool fall=!q.flying && !q.ground && !q.overWater &&
                  (peak-q.height>3 || q.launch || (fromFlight && q.vy<-.15f));
        auto old=state();
        float age=count ? layers[count-1].age : 0.f;
        Air next=old;
        if (q.flying) next=None;
        else if (q.ground) {
            next=landing || old==Jump || old==Fall || (old==Land && age<length) ? Land : None;
        } else if (fall) next=Fall;
        else if (!(old==Land && age<.12f) && jumped) next=Jump;
        float duration=next==Jump ? .18f : next==Land ? (old==None ? .18f : .05f) :
                       next==Fall ? (fromFlight && old==None ? .45f : .24f) : q.flying ? .24f : 0.f;
        transition(next,duration);
        advance(length);
        grounded=q.ground;
        flying=q.flying;
        airborne=q.ground || q.flying ? 0 : airborne+1;
        if (!airborne) jumped=fromFlight=false;
    }
    Sample sample(clips::Bank const& bank,float alpha,bool left,float influence=1) const {
        if (!enabled || !(alpha>=0 && alpha<=1)) return {};
        float seconds=mix(previous.phase,current.phase,alpha);
        float moving=mix(previous.moving,current.moving,alpha);
        float sprint=mix(previous.sprint,current.sprint,alpha);
        float visible=mix(previous.visible,current.visible,alpha);
        float total=0,covered=0,poseTotal=0;
        Sample ground;
        for (unsigned i=0;i<3;++i) {
            float w=mix(previous.direction[i],current.direction[i],alpha);
            total+=w;
            auto* clip=find(bank,run[i]);
            if (!clip) continue;
            if (w>.0001f) {
                auto v=pose(*clip,left,std::fmod(seconds*std::clamp(clip->speed,.25f,5.5f),clip->length));
                ground=poseTotal==0 ? v : blend(ground,v,w/(poseTotal+w));
                poseTotal+=w;
            }
            covered+=w;
        }
        float coverage=total>.0001f ? std::clamp(moving*sprint*covered/total,0.f,1.f) : 0.f;
        ground=blend({},blend({},blend({},ground,sprint),moving),coverage*visible*influence);
        Sample airbornePose;
        for (unsigned i=0;i<count;++i) {
            auto const& a=layers[i];
            auto* clip=a.to==None ? nullptr : find(bank,air[a.to]);
            float age=mix(a.prevAge,a.age,alpha);
            auto p=clip ? pose(*clip,left,std::min(age,clip->length)) : Sample{};
            airbornePose=blend(airbornePose,p,smooth(mix(a.prevWeight,a.weight,alpha)));
        }
        auto delta=blend({},airbornePose,influence);
        return {(1-coverage)*visible,ground.position+delta.position,ground.degrees+delta.degrees};
    }
};
} // namespace punchy
