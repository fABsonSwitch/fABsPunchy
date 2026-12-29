#pragma once
#include "Change.h"
#include "Transform.h"

namespace punchy::transfer {
// A recent ordinary native item call confirms that this local renderer can
// draw the stack without an attachable, component transform or custom model.
// Keep just a token. The actual stack always comes from the current frame.
struct NativeReady {
    Selection owner{};
    void const* level{};
    Equip::Token token{-1};
    int tick{-1};

    bool accepts(Selection next,void const* world,Change::Hands hands,int now) const {
        return owner.actor && owner.actor==next.actor && owner.dimension==next.dimension &&
            owner.slot==next.slot && level && level==world && tick>=0 && now>=tick && now-tick<=4 &&
            token!=-1 && hands.single() && (hands.main==token || hands.off==token);
    }
};
constexpr Mount mount(Grip grip,bool equipped,bool block) {
    if (grip==Grip::Reserved || grip==Grip::Fist) return Mount::Native;
    if (grip==Grip::Blade) return Mount::Sword;
    if (equipped || grip==Grip::Hammer || grip==Grip::Pick || grip==Grip::Shovel) return Mount::Handle;
    return block?Mount::Block:Mount::Flat;
}

// Retain the calibrated native right-hand bind on both sides. Moving its
// palm into the opposite arm frame keeps the texture and winding intact.
inline glm::mat4 bind(Mount kind,bool left,std::string_view id) {
    auto pose=kind==Mount::Flat ? legacySpriteFrame() :
        heldFrame(glm::mat4{1},Change::palm(false),kind,kind==Mount::Handle && reverseToolFace(id));
    if (!left) return pose;
    static auto const swap=glm::translate(armFrame(true),{2,0,0})*glm::inverse(armFrame(false));
    return swap*pose;
}

template<class Stack,class Draw>
bool submit(Stack& stack,glm::mat4 const& frame,bool& applied,bool& attempted,bool& submitted,Draw draw) {
    if (attempted) return submitted;
    attempted=true;
    if (stack.stack->empty()) return false;
    for(int c=0;c<4;++c)for(int r=0;r<4;++r)
        if(!std::isfinite(frame[c][r]))return false;
    if(!(std::abs(glm::determinant(glm::mat3(frame)))>1.e-9f))return false;
    auto scope=stack.push(false);
    *stack.getTop()._m=frame;
    struct Reset {bool& applied;bool previous;~Reset(){applied=previous;}} reset{applied,applied};
    applied=true;
    draw();
    submitted=true;
    return true;
}
} // namespace punchy::transfer
