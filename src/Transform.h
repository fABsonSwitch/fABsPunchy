#pragma once

#include "Motion.h"
#include "ArmFrame.h"
#include <glm/gtc/matrix_transform.hpp>
#include <string_view>

namespace punchy {

enum class Mount { Native, Handle, Sword, Flat, Block };

// Bedrock's flat tool texture has the cutting edge on the opposite
// diagonal to Java's handheld display. Do not turn baked 3D geometry.
constexpr bool reverseToolFace(std::string_view id) {
    return id.starts_with("minecraft:") && (id.ends_with("_axe") || id.ends_with("_hoe"));
}

// Generated items in Punchy use the third-person item display in the
// first-person arm. Model units are sixteenths of a block.
inline glm::mat4 const& spriteFrame() {
    static auto const frame = [] {
        auto m = glm::translate(armFrame(),{-.36f,9.32f,-4.52f});
        m = glm::scale(m,glm::vec3{-.55f,-.55f,.55f});
        return glm::translate(m,{-8,0,-8});
    }();
    return frame;
}

// Legacy sprites bake the display pose into a 1.5-unit mesh. Convert
// that mesh into the same 16-pixel space as the component renderer.
inline glm::mat4 const& legacySpriteFrame() {
    static auto const frame = [] {
        auto m = glm::translate(spriteFrame(),{8,0,8});
        m = glm::rotate(m,glm::radians(60.f),{0,1,0});
        m = glm::rotate(m,glm::radians(45.f),{1,0,0});
        m = glm::rotate(m,glm::radians(-90.f),{0,0,1});
        m = glm::scale(m,glm::vec3{16.f/1.5f});
        return glm::translate(m,{.46f,-.54f,-.215f});
    }();
    return frame;
}

// Component items already supply a first-person model transform. Remove
// it before applying the hand frame or Bedrock will scale the item twice.
inline glm::mat4 componentFrame(glm::mat4 const& motion, glm::mat4 const& model,
                                glm::mat4 const& fallback) {
    auto d = glm::determinant(glm::mat3(model));
    if (!(std::abs(d) > 1.e-9f) || !std::isfinite(d)) return fallback;
    return motion * spriteFrame() * glm::inverse(model);
}

// The player model is submitted first. Its rightArm has pivot (-5,2,0)
// and the first-person animation translates it by (13.5,-10,12).
inline glm::vec3 palmPosition(glm::mat4 const& model) {
    static glm::vec4 const palm = [] {
        auto bind = glm::rotate(glm::mat4{1},glm::radians(115.f),{0,0,1});
        bind = glm::rotate(bind,glm::radians(-45.f),{0,1,0});
        bind = glm::rotate(bind,glm::radians(95.f),{1,0,0});
        return glm::vec4{8.5f,12.f,12.f,1.f} + bind * glm::vec4{-1,8,0,0};
    }();
    return glm::vec3(model * palm);
}

// Calibrated contact points in the unanimated Bedrock first-person pass.
// A block rests on the hand. The lower shaft of a tool passes through it.
inline glm::vec3 nativeContact(Mount mount) {
    if (mount == Mount::Sword) return {-.4689121f,-.5777996f,.5331254f};
    if (mount == Mount::Handle) return {-.4678027f,-.5460618f,.6223675f};
    if (mount == Mount::Block) return {-.6245903f,-.6509267f,.5857862f};
    return {-.563f,-.615f,.51f};
}

inline glm::mat4 heldFrame(glm::mat4 const& motion, glm::vec3 palm, Mount mount, bool reverseFace=false) {
    // RenderItem receives an independent equip/swing transform. Use the
    // native bind orientation once and let the arm own those animations.
    static auto const bind = [] {
        auto m = glm::translate(glm::mat4{1},{-.56f,-.525f,.717f});
        m = glm::rotate(m, glm::radians(-135.f), {0,1,0});
        return glm::scale(m,glm::vec3{.4f});
    }();
    auto frame = glm::translate(motion,palm);
    if (mount == Mount::Sword) {
        static auto const blade = [] {
            auto m = glm::rotate(glm::mat4{1},glm::radians(1.f),{0,1,0});
            m = glm::rotate(m,glm::radians(-13.5f),{0,0,1});
            return glm::scale(m,glm::vec3{1.32864f});
        }();
        frame *= blade;
    }
    if (mount == Mount::Block) {
        static auto const block = [] {
            auto m = glm::rotate(glm::mat4{1},glm::radians(-10.f),{1,0,0});
            m = glm::rotate(m,glm::radians(12.f),{0,0,1});
            return glm::scale(m,glm::vec3{.99f});
        }();
        frame *= block;
    }
    if (mount == Mount::Handle) {
        // Columns are the two texture axes and the face normal. Convert the
        // native handheld plane to the 3.2d grip once, before arm motion.
        static auto const toolFrame = [] {
            glm::mat3 const nativeAxes{{0,.422618f,-.906308f},{0,.906308f,.422618f},{1,0,0}};
            glm::mat3 const handAxes{{-.003906f,.652229f,.758012f},{-.231833f,.736775f,-.635151f},{-.972748f,-.178212f,.148331f}};
            auto m = glm::mat4(handAxes * glm::transpose(nativeAxes));
            return glm::scale(m,glm::vec3{1.4283f});
        }();
        frame *= toolFrame;
        if (reverseFace) {
            // A half turn about the diagonal through the handle exchanges
            // the two texture axes without moving the grip or mirroring UVs.
            static auto const halfTurn=glm::rotate(glm::mat4{1},glm::radians(180.f),
                glm::normalize(glm::vec3{0, .422618f+.906308f, .422618f-.906308f}));
            frame *= halfTurn;
        }
    }
    return glm::translate(frame,-nativeContact(mount)) * bind;
}

constexpr bool nativeHead(std::string_view id) {
    return id=="minecraft:skull" || id=="minecraft:skeleton_skull" || id=="minecraft:wither_skeleton_skull" ||
           id=="minecraft:zombie_head" || id=="minecraft:player_head" || id=="minecraft:creeper_head" ||
           id=="minecraft:dragon_head" || id=="minecraft:piglin_head";
}

inline glm::mat4 headFrame(glm::mat4 const& motion,glm::vec3 palm,bool dragon) {
    // The renderer uses a block-local origin, with the base of the
    // skull centred at (.5,0,.5). Pin that point before turning the face.
    auto contact=glm::translate(motion,palm+glm::vec3{0,dragon?.033f:.075f,dragon?.085f:.032f});
    auto model=glm::scale(glm::rotate(contact,glm::radians(26.f),{0,1,0}),
                          glm::vec3{dragon?.232f:.328f});
    return glm::translate(model,{-.5f,0,-.5f});
}

inline glm::mat4 wristMatrix(Pose const& p, bool left = false) {
    // The first-person matrix is mirrored along X and looks along positive Z.
    // Convert the complete local pose, including the wrist pivot, together.
    glm::vec3 const wrist{left ? .675f : -.675f, -.55f, .96f};
    auto transform = glm::translate(glm::mat4{1.f}, wrist + glm::vec3{-p.x, p.y, -p.z});
    transform = glm::rotate(transform, glm::radians(-p.roll), {0.f, 0.f, 1.f});
    transform = glm::rotate(transform, glm::radians(p.yaw), {0.f, 1.f, 0.f});
    transform = glm::rotate(transform, glm::radians(-p.pitch), {1.f, 0.f, 0.f});
    return glm::translate(transform, -wrist);
}

// Both arms share the player matrix. Anchor the free shoulder below
// the view while the weapon turns around the opposite wrist.
inline glm::vec3 supportOffset(Pose const& p, float brace) {
    auto local = glm::inverse(wristMatrix(p)) *
        glm::vec4{.38f - .20f * brace, -1.48f + .57f * brace, .70f, 1.f};
    constexpr float unit = .05859375f;
    return {-local.x / unit - 5.f, 2.f + (local.y + .205f) / unit, local.z / unit};
}

// The arm mesh and separately drawn items rotate around the same point.
// Nested geometry already inherits the parent's matrix. The stack scope
// restores the previous matrix even when a nested draw exits early.
template <typename Stack, typename Draw>
void drawWithMatrix(Stack& stack, glm::mat4 const& delta, bool& applied, Draw draw) {
    if (applied || stack.stack->empty()) return draw();
    auto scope = stack.push(false);
    auto& matrix = *stack.getTop()._m;
    matrix = delta * matrix;
    struct Reset {
        bool& applied;
        ~Reset() { applied = false; }
    } reset{applied};
    applied = true;
    draw();
}
template <typename Stack, typename Draw>
void drawWithMotion(Stack& stack, Pose const& p, bool& applied, Draw draw, bool left = false) {
    if (p == Pose{}) return draw();
    drawWithMatrix(stack, wristMatrix(p, left), applied, draw);
}
} // namespace punchy
