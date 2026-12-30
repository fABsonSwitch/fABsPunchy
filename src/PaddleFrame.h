#pragma once
#include "PaddlePose.h"
#include "RidePlayback.h"

namespace punchy::paddles {
// The hull renders before the first person pass. Keep a value snapshot of
// the last completed grip, never a player, model, renderer or texture pointer.
// Preview the current hand from the same tick input on a copy of the clock.
struct Frame {
    Identity last{};
    Selection selected{};
    int other{-1};
    Owner provider{};
    RidePlayback clock{};
    RidePlayback::Input mount{};
    glm::mat4 lens{1};
    glm::mat4 prefix[2]{glm::mat4{1},glm::mat4{1}};
    bool allowed[2]{};
    static bool owns(Owner owner) {
        return owner==Owner::Standalone || owner==Owner::Build || owner==Owner::Idle;
    }
    static bool rowing(RidePlayback::Pose const& p,bool off) {
        return p.oars && (off?p.animateOff:p.animateMain);
    }
    // The supplied player's main hand is on the right. A redirected wrist,
    // unsupported left-primary rig or partially blended support stays native.
    bool remember(clips::Bank const& bank, Selection key,int offId,Owner owner,Arms const& arms,
                  RidePlayback const& state,RidePlayback::Input const& input) {
        *this={};
        auto const& id=arms.source;
        if(!owns(owner) || !id.samePass(id) || id.rider!=key.actor || id.dimension!=key.dimension ||
           input.kind!=RidePlayback::Kind::Boat || input.vehicle!=id.vehicle || input.leftMain ||
           !finite(arms.lens))return false;
        clock=state;
        auto pose=clock.update(&bank,key,id.tick,id.alpha,input);
        for(bool left:{false,true}){
            if(!rowing(pose,left) || !arms.local(left))continue;
            auto original=(left?pose.off.arm:pose.main.arm)*armFrame(left);
            auto adjust=arms.eye[left]*glm::inverse(original);
            if(!finite(adjust) || glm::length(glm::vec3{adjust[3]})>1.f)continue;
            prefix[left]=adjust;
            allowed[left]=true;
        }
        if(!allowed[0] && !allowed[1])return false;
        last=id;selected=key;other=offId;provider=owner;mount=input;lens=arms.lens;
        return true;
    }
    Arms predict(clips::Bank const& bank,Selection key,int offId,Owner owner,
                 Identity const& now,RidePlayback::Input const& input)const {
        if(!now.samePass(now) || now.rider!=last.rider || now.vehicle!=last.vehicle ||
           now.dimension!=last.dimension || now.tick<last.tick || now.tick-last.tick>1 ||
           (now.tick==last.tick && now.alpha<last.alpha) || selected!=key || offId!=other ||
           provider!=owner || !owns(owner) || input.kind!=RidePlayback::Kind::Boat ||
           input.vehicle!=now.vehicle || input.leftMain)return {};
        RidePlayback preview=clock;
        auto p=preview.update(&bank,key,now.tick,now.alpha,input);
        Arms arms;
        arms.source=now;arms.lens=lens;
        for(bool left:{false,true}){
            if(!allowed[left] || !rowing(p,left))continue;
            // A partially lowered item has a moving grip offset of its own.
            if(left && p.offDrop>0)continue;
            auto original=(left?p.off.arm:p.main.arm)*armFrame(left);
            arms.eye[left]=prefix[left]*original;
            arms.visible[left]=true;
        }
        return arms;
    }
};
} // namespace punchy::paddles
