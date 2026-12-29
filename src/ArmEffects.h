#pragma once
#include "Ownership.h"
#include "ArmFrame.h"
#include <algorithm>
#include <cmath>
#include <string_view>
#include <glm/gtc/matrix_transform.hpp>

namespace punchy {
struct ArmEffectOptions {
    bool shake{true},frost{true},mud{true},burn{true};
};
struct ArmEffects {
    enum class Skin { Unsupported,Wide,Slim,Legacy };
    enum class Equip { None,In,Out };
    struct Input {
        Skin skin{};
        bool wet{},mud{},cold[2]{};
        float freeze{};
    };
    struct Hand {
        int mud{},frost{};
        float alpha{},burn{};
        bool visible() const { return mud || (frost && alpha>.001f) || burn>.001f; }
    };
    static glm::mat4 frame(bool left,glm::vec3 turn,glm::vec3 shift,float scale=1.f) {
        if (!left) return armFrame();
        // Undo travelSleeve using the exact final support pose, including
        // any hand editor adjustment. Only called for fully visible arms.
        auto angles=glm::radians(turn+glm::vec3{95,48,-115});
        auto m=glm::translate(armModelFrame(),glm::vec3{5,2,0}+shift*glm::vec3{1,-1,1});
        m=glm::rotate(m,angles.z,{0,0,1});
        m=glm::rotate(m,angles.y,{0,1,0});
        m=glm::rotate(m,angles.x,{1,0,0});
        // The support sleeve inherits the main arm's transform. Match the
        // relative bone scale used by the pack after the Hand Editor.
        return scale==1.f ? m : glm::scale(m,glm::vec3{scale});
    }
    struct Pose {
        Skin skin{};
        Hand hands[2]{};
        float freeze{},time{};
        glm::mat4 shake() const {
            float d=.000765f*freeze;
            float angle=glm::radians(.1275f*freeze);
            // Cross from Java eye space to the local first-person basis.
            auto m=glm::translate(glm::mat4{1},glm::vec3{-std::sin(time*3.2f)*d,
                std::sin(time*4.6f+1.7f)*d*.6f,-std::sin(time*2.4f+2.1f)*d});
            m=glm::rotate(m,-std::sin(time*5.1f)*angle,{1,0,0});
            return glm::rotate(m,-std::sin(time*4.3f+.5f)*angle,{0,0,1});
        }
    };
    static bool muddy(std::string_view id) {
        return id=="minecraft:mud" || id=="minecraft:packed_mud" ||
               id=="minecraft:mud_bricks" || id=="minecraft:muddy_mangrove_roots";
    }
    static bool hot(std::string_view id) {
        if (!id.starts_with("minecraft:")) return false;
        id.remove_prefix(10);
        return id=="lava_bucket" || id=="magma" || id=="magma_block" || id=="magma_cream" ||
               id=="blaze_rod" || id=="blaze_powder" || id=="fire_charge" ||
               id=="campfire" || id=="soul_campfire";
    }
    static bool icy(std::string_view id) {
        if (!id.starts_with("minecraft:")) return false;
        id.remove_prefix(10);
        return id=="brittle_ice" || id=="chiseled_packed_ice" || id=="packed_ice_bricks" ||
               id=="packed_ice_brick_stairs" || id=="packed_ice_brick_slab" ||
               id=="packed_ice_brick_wall" || id=="snow_bricks" || id=="snow_brick_stairs" ||
               id=="snow_brick_slab" || id=="snow_brick_wall" || id=="icicle" || id=="ice_crystal";
    }
    struct Heat {
        double last{-1};
        float amount{};
        float sample(double time,bool hot,Equip phase) {
            double dt=time-last;
            bool reset=last<0 || dt<0 || (hot && phase==Equip::In);
            last=time;
            if (reset) amount=0;
            else if (hot || phase!=Equip::Out)
                amount=std::lerp(amount,hot?1.f:0.f,float(std::min(1.,dt/(hot?30.:60.))));
            return amount;
        }
    };
    Selection owner{};
    int last{-1},cold[2]{},previous[2]{};
    float mud{},freeze{};
    Skin skin{};
    Heat heat[2]{};
    bool matches(Selection key) const {
        return key.actor && key.actor==owner.actor && key.dimension==owner.dimension;
    }
    void tick(Selection key,int now,Input const& q,bool mudEnabled=true) {
        if (!matches(key) || now<last || now-last>4) *this={};
        if (!key.actor || now<0 || last==now) return;
        owner=key;
        last=now;
        skin=q.skin;
        if (mudEnabled) {
            if (q.mud) mud=std::min(1.f,mud+.02f);
            else if (q.wet) mud=0;
        }
        for (int i=0;i<2;++i) {
            previous[i]=cold[i];
            cold[i]=std::clamp(cold[i]+(q.cold[i]?1:-1),0,80);
        }
        freeze=std::isfinite(q.freeze) ? std::clamp(q.freeze,0.f,1.f) : 0.f;
    }
    Pose sample(Selection key,int now,float partial,bool hotMain,bool hotOff,Equip main,Equip off,
                ArmEffectOptions options={}) {
        Pose p;
        if (!matches(key) || now<last || now-last>1 || !(partial>=0 && partial<=1) ||
            skin==Skin::Unsupported) return p;
        p.skin=skin;
        p.time=float(now)+partial;
        // Translate Bedrock's fractional freeze strength to the 140-tick
        // Java threshold. Frost tips wait a further 24 ticks from onset.
        p.freeze=freeze>0 ? std::min(1.f,freeze+partial/140.f) : 0;
        float tip=p.freeze-24.f/140.f;
        int stage=tip<=0 ? 0 : tip<.33f ? 1 : tip<.66f ? 2 : 3;
        // Shivering and frost use the same temperature but separate controls.
        if (!options.shake) p.freeze=0;
        if (options.mud) p.hands[0].mud=mud<=0 ? 0 : mud<.34f ? 1 : mud<.67f ? 2 : 3;
        for (int i=0;i<2;++i) {
            auto& h=p.hands[i];
            int held=cold[i]>=60 ? 2 : cold[i] || previous[i] ? 1 : 0;
            if (options.frost) h.frost=std::max(stage,held);
            h.alpha=held>stage ? std::min(1.f,std::lerp(float(previous[i]),float(cold[i]),partial)/40) : 1.f;
            if (options.burn) h.burn=heat[i].sample(double(now)+partial,i?hotOff:hotMain,i?off:main);
        }
        return p;
    }
};
} // namespace punchy
