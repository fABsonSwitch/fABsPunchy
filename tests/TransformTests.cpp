#include "Transform.h"
#include "ArmFrame.h"
#include "GroundMotion.h"
#include "Equip.h"
#include "ClipView.h"
#include "SupportCheck.h"

#include <cstdio>
#include <cstdlib>
#include <vector>

namespace {
struct TestStack {
    std::vector<glm::mat4> frames;
    std::vector<glm::mat4>* stack = &frames;
    struct Scope {
        TestStack& owner;
        ~Scope() { owner.frames.pop_back(); }
    };
    Scope push(bool) {
        frames.push_back(frames.back());
        return {*this};
    }
    struct Matrix { glm::mat4* _m; };
    Matrix getTop() { return {&frames.back()}; }
};

void check(bool ok, char const* name) {
    if (!ok) {
        std::fprintf(stderr, "FAIL %s\n", name);
        std::exit(1);
    }
    std::printf("PASS %s\n", name);
}
}

int main() {
    using namespace punchy;
    Equip swap;
    auto update = [&](int tick, int slot, int shown, int selected, bool active = true) {
        return swap.update(tick,0.f,slot,shown,selected,1.f,active,2.f,2.f,.375f,2.f);
    };
    check(update(0,0,5,5)==0 && swap.phase==Equip::Idle,"no artificial switch on first render");
    check(update(1,1,5,6)==.0417f && swap.phase==Equip::Lower,"lower the rendered stack first");
    check(update(2,1,5,6)>.14f && update(3,2,5,7)>.24f &&
          update(4,2,5,7)==.375f && swap.phase==Equip::Lower,"rapid scroll keeps lowering and waits for latest stack");
    check(update(5,2,7,7)==0 && swap.phase==Equip::Raise &&
          update(15,2,7,7)==1 && update(25,2,7,7)==0 && swap.phase==Equip::Idle,
          "incoming clip runs at twice normal speed");
    check(update(26,3,7,7)==.0417f && update(28,3,7,7)>.24f &&
          update(29,3,7,7)==0 && swap.phase==Equip::Raise,"identical stacks hand over at the timeline threshold");
    check(update(30,3,7,7,false)==0 && update(31,3,7,7)==0 && swap.phase==Equip::Idle,
          "ownership change cancels an unfinished raise");
    auto playerModel = glm::translate(glm::mat4{1},{0,-.206f,0});
    auto palmAnchor = palmPosition(glm::scale(playerModel,{-.05859375f,-.05859375f,.05859375f}));
    check(glm::length(palmAnchor-glm::vec3{-.69213f,-.58958f,.99189f})<.0001f,"palm follows the first-person player model");
    bool attached=true;
    auto native = glm::translate(glm::mat4{1},{-.56f,-.525f,.717f});
    native = glm::scale(glm::rotate(native,glm::radians(-135.f),{0,1,0}),glm::vec3{.4f});
    for (auto mount : {Mount::Sword,Mount::Handle,Mount::Block,Mount::Flat}) {
        auto grip = glm::inverse(native) * glm::vec4(nativeContact(mount),1);
        for (int i=-180;i<=180;i+=3) {
            auto arm=wristMatrix({.03f,.12f,-.05f,15.f,float(i)*.7f,float(i)});
            auto held=heldFrame(arm,palmAnchor,mount);
            attached &= glm::length(held*grip - arm*glm::vec4(palmAnchor,1)) < .00001f;
        }
    }
    check(attached,"handle, block and flat item share palm contact through a full rotation");
    for (bool dragon : {false,true}) {
        for (int i=-180;i<=180;i+=3) {
            auto arm=wristMatrix({.03f,.12f,-.05f,15.f,float(i)*.7f,float(i)});
            auto local=glm::inverse(arm)*headFrame(arm,palmAnchor,dragon);
            auto offset=glm::vec3(local*glm::vec4(.5f,0,.5f,1))-palmAnchor;
            check(glm::length(offset-glm::vec3{0,dragon?.033f:.075f,dragon?.085f:.032f})<1.e-5f && local[2].z>0,
                  "head stays on the palm and faces the viewer through wrist motion");
        }
    }
    auto hand = palmPosition(armModelFrame());
    bool rotatingContact = true;
    for (int i=-180; i<=180; ++i) {
        auto arm = glm::rotate(glm::mat4{1},glm::radians(float(i)),{1,0,0});
        auto item = glm::rotate(glm::translate(arm,{0,-1,0}),glm::radians(float(i)),{0,0,1});
        auto pose = equipFrame({arm,item},hand);
        rotatingContact &= glm::length((pose.arm-pose.item)*glm::vec4(hand,1)) < 1.e-5f;
    }
    check(rotatingContact,"animated grip rotates around the skin contact throughout the switch");
    auto viewBasis = [&](Mount mount) {
        return glm::mat3(heldFrame(glm::mat4{1},hand,mount)*glm::inverse(native));
    };
    auto bladeUp = glm::normalize(viewBasis(Mount::Sword)[1]);
    {
        check(reverseToolFace("minecraft:diamond_hoe") && reverseToolFace("minecraft:copper_axe") &&
              !reverseToolFace("minecraft:iron_pickaxe") && !reverseToolFace("other:iron_axe"),
              "only flat vanilla hoes and axes turn around the handle");
        auto grip=glm::vec4(nativeContact(Mount::Handle),1);
        auto shaft=glm::vec4{0,.422618f+.906308f,.422618f-.906308f,0};
        auto edge=glm::vec4{0,.422618f-.906308f,-.906308f-.422618f,0};
        bool aligned=true;
        for(int i=-180;i<=180;i+=3) {
            auto arm=wristMatrix({.03f,.12f,-.05f,15.f,float(i)*.7f,float(i)});
            auto a=heldFrame(arm,palmAnchor,Mount::Handle)*glm::inverse(native);
            auto b=heldFrame(arm,palmAnchor,Mount::Handle,true)*glm::inverse(native);
            aligned &= glm::length(a*grip-b*grip)<.00001f && glm::length(a*shaft-b*shaft)<.00001f &&
                       glm::length(a*edge+b*edge)<.00001f && glm::determinant(a)*glm::determinant(b)>0;
        }
        check(aligned,"tool cutting edge reversed while preserving grip, shaft and winding");
    }
    auto blockUp = glm::normalize(viewBasis(Mount::Block)[1]);
    check(bladeUp.x > .22f && bladeUp.x < .25f && bladeUp.y > .96f,
          "sword is upright beside the cuff");
    check(blockUp.x < -.2f && blockUp.z < -.15f && blockUp.y > .95f,
          "held blocks show the top and tilt inward");
    bool stable = true;
    auto restView = glm::scale(glm::mat4{1},{-1,1,-1});
    for (int yaw=-180; yaw<=180; yaw+=10) for (int pitch=-90; pitch<=90; pitch+=5) {
        auto view = glm::rotate(restView,glm::radians(float(pitch)),{1,0,0});
        view = glm::rotate(view,glm::radians(float(yaw)),{0,1,0});
        auto delta = view * armToWorld(view) - restView * cameraOrigin();
        for (int i=0;i<4;++i) stable &= glm::length(delta[i]) < .00001f;
    }
    check(stable, "camera turns preserve the complete arm and grip frame");
    check(armToWorld(glm::mat4{0}) == cameraOrigin(), "invalid camera uses the local bind");
    GroundMotion cycle;
    bool visible = true;
    for (int i=0;i<160;++i) {
        cycle.step(0,1,.28f,i>=35,true,true,{});
        auto motion = cameraOrigin()*cycle.sample(.5f,false);
        auto item = heldFrame(motion,hand,Mount::Handle)*glm::inverse(native);
        auto normal = glm::normalize(glm::vec3(item[0]));
        // Check the broad end of the tool. The grip sits behind the palm.
        auto blade = nativeContact(Mount::Handle) + glm::vec3{0,.4485f,-.163f};
        auto sight = glm::normalize(glm::vec3(item*glm::vec4(blade,1)));
        visible &= glm::dot(normal,sight) > .5f;
    }
    check(visible, "tool face stays visible from walk to full sprint");
    glm::mat4 const component{{.0030017274f,.016059747f,.03430851f,0},
                              {-.0368592f,.000000118538736f,.0032248371f,0},
                              {.0013996218f,-.03443958f,.015998641f,0},
                              {.48f,-.128f,-.946f,1}};
    auto pose = componentFrame(glm::mat4{1},component,native)*component;
    auto center = glm::vec3(pose*glm::vec4{8,0,8,1});
    check(glm::length(center-glm::vec3{-.7077974f,-.3315527f,.9610322f})<.00001f,
          "component sprites share the Java display center");
    check(glm::length(glm::vec3(pose[0])*16.f-.55f*glm::vec3{-.9825699f,-.147955f,.1125421f})<.00001f &&
          glm::length(glm::vec3(pose[2])*16.f+.55f*glm::vec3{-.1660219f,.9707882f,-.1732252f})<.00001f,
          "component sprites use Java texture directions and display scale");
    check(componentFrame(glm::mat4{1},glm::mat4{0},native)==native,"skip singular item displays");
    bool shared = true;
    for (int i=0;i<=20;++i) {
        Frame f{};
        f.previousHeight = f.height = float(i)/20.f;
        auto motion = cameraOrigin()*wristMatrix(sample(f))*cycle.sample(float(i)/20.f,false);
        auto legacy = motion*legacySpriteFrame()*glm::vec4{-.46f,.54f,.215f,1};
        auto modern = componentFrame(motion,component,native)*component*glm::vec4{8,0,8,1};
        shared &= glm::length(legacy-modern)<.00001f;
    }
    check(shared,"legacy and component sprite centers coincide throughout equip");
    check(glm::length(hand - glm::vec3(armFrame()*glm::vec4{-1,8,0,1})) < .00001f,
          "native empty hand resolves to the Java palm");
    bool mirrored=true;
    for (int i=0;i<=20;++i) {
        auto weight=float(i)/20.f;
        auto reflect=glm::scale(glm::mat4{1},{-1,1,1});
        auto gait=armTravel({.22f,-.02f,.03f,.02f,-.09f,.04f},0,.25f,false);
        auto right=emptyArmTravel(gait,weight)*armFrame();
        auto left=emptyArmTravel(reflect*gait*reflect,weight,true)*armFrame(true);
        auto target=reflect*right*reflect;
        for (int j=0;j<4;++j) mirrored &= glm::length(target[j]-left[j])<.00001f;
    }
    check(mirrored,"left empty-hand tuning mirrors the main hand throughout the sprint blend");
    bool swapping = true;
    for (auto mount : {Mount::Sword,Mount::Handle,Mount::Block,Mount::Flat}) {
        auto grip = glm::inverse(native) * glm::vec4(nativeContact(mount),1);
        for (int i=0; i<=20; ++i) {
            Frame f{};
            f.previousHeight = f.height = float(i)/20.f;
            auto motion = cameraOrigin() * wristMatrix(sample(f)) *
                          armTravel({.3f,-.4f,.02f,.08f,-.25f,.02f},0,-1.6f,false);
            auto item = heldFrame(motion, hand, mount) * grip;
            auto anchor = palmPosition(motion * armModelFrame());
            swapping &= glm::length(glm::vec3(item) - anchor) < .00001f;
        }
    }
    check(swapping, "equip and gait share one arm transform across all four mounts");
    bool anchored = true;
    for (int angle = -360; angle <= 360; angle += 5) {
        glm::vec4 wrist{-.675f,-.55f,.96f,1.f};
        glm::vec4 elbow{-.90f,-.99f,.42f,1.f};
        auto arm = wristMatrix({-.25f,.17f,.05f,15.f,12.f,float(angle)});
        auto corrected = clips::anchorSleeve(arm);
        anchored &= glm::length(corrected * wrist - arm * wrist) < .00001f;
        auto sleeve = glm::normalize(glm::vec3(corrected * (elbow - wrist)));
        anchored &= glm::dot(sleeve, glm::normalize(glm::vec3(elbow - arm * wrist))) > .9999f;
    }
    check(anchored, "sleeve follows the shoulder without moving the grip through two turns");
    bool framed = true;
    for (float step : {-2.f, -.5f, 0.f, .5f, 2.f}) {
        auto arm = wristMatrix({step,step,step,40.f,30.f,15.f});
        auto grip = glm::translate(arm, {0,.02f,.03f});
        auto fit = clips::frameInspection({arm,grip});
        glm::vec4 w{-.675f,-.55f,.96f,1.f};
        auto target = fit.arm * w;
        framed &= target.x >= -.816f && target.x <= .066f && target.z >= .839f && target.z <= 1.271f;
        auto const hold=glm::vec4{palmPosition(armModelFrame()),1};
        framed &= glm::length((fit.item * hold - fit.arm * hold) - (grip * hold - arm * hold)) < .00001f;
        framed &= glm::mat3(fit.item) == glm::mat3(grip);
        auto baseBone = clips::firstPersonFrame() * glm::mat3(glm::scale(glm::mat4(1), {1,-1,1})) *
                        clips::boneBasis({95,-45,115});
        auto offset = clips::itemBonePose(fit).shift;
        auto moved = glm::mat3(fit.arm) * baseBone * offset * .05859375f;
        framed &= glm::length(moved - glm::vec3(fit.item * w - target)) < .00001f;
        auto support = clips::supportBonePose(arm, arm);
        framed &= glm::length(support.shift - glm::vec3{-13.5f,-10.f,12.f}) < .0001f;
        framed &= glm::length(support.turn) < .0001f;
        auto local = clips::itemBoneRotation(fit);
        auto tool = clips::mountedPose(fit, true);
        constexpr glm::vec3 palm{-.35f,-1.75f,1.45f};
        framed &= glm::length(tool.shift + clips::boneBasis(tool.turn)*palm - offset - palm) < .00001f;
        framed &= clips::mountedPose(fit, false).shift == offset;
        auto nested = glm::mat3(fit.arm) * baseBone * clips::boneBasis(local);
        auto desired = glm::mat3(fit.item) * baseBone;
        for (int i = 0; i < 3; ++i)
            framed &= glm::length(nested[i] - desired[i]) < .00001f;
    }
    check(framed, "projection preserves spin and hand contact across long reaches");
    bool independent = true;
    auto model = support_test::playerBone({14,-9,3}) * clips::firstPersonFrame();
    for (int i = -180; i <= 180; i += 5) {
        auto main = wristMatrix({-.2f,.14f,.01f,42.f,-22.f,float(i)});
        auto off = wristMatrix({.04f,-.01f,.12f,float(-i),float(i/2),18.f}, true);
        independent &= support_test::follows(main, off, model, {.02f,-.18f,.06f});
    }
    check(independent, "main arm rotation and view sway leave the supporting arm on its own track");
    check(glm::length(clips::itemBoneRotation({})) < .0001f, "resting grip leaves the attachment unchanged");
    TestStack stack;
    bool applied = false;
    int calls = 0;
    Pose p{.01f, -.07f, .02f, 3.f, 9.f, -11.f};
    drawWithMotion(stack, p, applied, [&] { ++calls; });
    check(calls == 1 && !applied && stack.frames.empty(), "empty stack draws once without a push");
    auto base = glm::scale(glm::mat4{1.f}, glm::vec3{.0625f});
    stack.frames.push_back(base);
    drawWithMotion(stack, {}, applied, [&] {
        check(!applied && stack.frames.size() == 1, "neutral pose bypasses transform");
    });
    glm::mat4 arm{1.f};
    drawWithMotion(stack, p, applied, [&] {
        arm = stack.frames.back();
        check(applied && stack.frames.size() == 2 && arm != base, "arm transform enters scope");
        drawWithMotion(stack, p, applied, [&] {
            check(stack.frames.size() == 2 && arm == stack.frames.back(), "nested item inherits one transform");
        });
    });
    check(!applied && stack.frames.size() == 1 && stack.frames.back() == base, "matrix restored");
    drawWithMotion(stack, p, applied, [&] {
        check(stack.frames.back() == arm, "separate item draw has identical grip");
        auto const wrist = glm::vec4{-.675f, -.55f, .96f, 1.f};
        auto const point = glm::inverse(base) * wrist;
        auto moved = arm * point;
        check(glm::length(moved - wrist - glm::vec4{-p.x, p.y, -p.z, 0.f}) < .00001f,
              "wrist pivot stays attached through scaled model rotation");
    });
    auto left = forSide(p, true);
    drawWithMotion(stack, left, applied, [&] {
        auto const wrist = glm::vec4{.675f, -.55f, .96f, 1.f};
        auto moved = stack.frames.back() * (glm::inverse(base) * wrist);
        check(glm::length(moved - wrist - glm::vec4{-left.x, left.y, -left.z, 0.f}) < .00001f,
              "offhand rotation uses the left wrist pivot");
        auto mirror = glm::scale(glm::mat4{1.f}, glm::vec3{-1.f, 1.f, 1.f});
        auto expected = mirror * arm * mirror;
        bool matches = true;
        for (int i = 0; i < 4; ++i)
            matches &= glm::length(stack.frames.back()[i] - expected[i]) < .00001f;
        check(matches, "mirrored rotations and translations preserve blade alignment");
    }, true);
    check(!applied && stack.frames.size() == 1 && stack.frames.back() == base, "offhand restores stack");
    for (float brace : {.01f, .5f, 1.f}) {
        auto local = supportOffset(p, brace);
        auto anchor = wristMatrix(p) * glm::vec4{-(5.f + local.x) * .05859375f,
            (local.y - 2.f) * .05859375f - .205f, local.z * .05859375f, 1.f};
        check(std::abs(anchor.y + 1.48f - .57f * brace) < .00001f &&
              std::abs(anchor.x - .38f + .2f * brace) < .00001f,
              "inspection keeps free shoulder below the frame");
    }
    bool threw = false;
    try {
        drawWithMotion(stack, p, applied, [] { throw 1; });
    } catch (int) {
        threw = true;
    }
    check(threw && !applied && stack.frames.size() == 1 && stack.frames.back() == base,
          "exception restores matrix and nesting flag");
}
