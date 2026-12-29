#pragma once
#include "ArmEffects.h"
#include "HeldModels.h"
#include "Settings.h"
#include <glm/gtc/quaternion.hpp>

namespace punchy::flames {
// The Java fire layer follows the visible player model. It is independent
// of the hot-item overlay, the optional effects bank and the item renderer.
inline bool enabled(settings::Config const& cfg,Owner owner) {
    return cfg.enableMod && cfg.showArms && !cfg.disableEnhancedFireArmEffects &&
           (owner==Owner::Standalone || owner==Owner::Build || owner==Owner::Idle);
}
struct Draw {
    BaseActorRenderContext* context{};
    bool main{},off{};
    bool visible(bool left,float brace) const {
        return left ? off && brace>=.999f : main;
    }
};

// The supplied player animation expresses the arm transform in pixels.
// Reuse the final matrix and support sleeve, including camera, walking,
// controller overrides and edits. Never sample a second movement clock.
inline glm::mat4 shoulder(glm::mat4 const& player,bool left,glm::vec3 turn,glm::vec3 shift,float scale) {
    static const auto local=glm::inverse(armModelFrame());
    return player*local*ArmEffects::frame(left,turn,shift,scale);
}

inline models::Model const& model() {
    static const auto mesh=[] {
        models::Model out(2);
        for (unsigned i=0;i<2;++i) {
            auto& b=out[i];
            b.texture=i?"textures/blocks/fire_1":"textures/blocks/fire_0";
            b.frames=models::ItemTextureFrames::vertical(32,i?0:16);
            b.flags=models::Batch::Emissive;
            b.quads.reserve(i?20:40);
        }
        // Java 26.4 FlameFeatureRenderer.prepare uses the entity width
        // to build three tapered, one-sided cutout layers at these sizes.
        auto emit=[&](glm::vec3 at,float yaw,float width,float height) {
            auto rx=glm::angleAxis(-1.5707964f,glm::vec3{1,0,0});
            auto rotation=rx*glm::angleAxis(yaw,glm::vec3{0,1,0});
            float unit=1.4f*width;
            float remaining=height/unit;
            float z=.3f-.02f*std::floor(remaining);
            float half=.5f, bottom=0;
            for (unsigned i=0;remaining>0;++i) {
                auto vertex=[&](float x,float y,float u,float v) {
                    auto p=16.f*(at+rotation*(unit*glm::vec3{x,y,z}));
                    return models::Vertex{p.x,p.y,p.z,u,v};
                };
                float u=(i/2)%2 ? 1.f : 0.f;
                out[i%2].quads.push_back({
                    vertex(-half,bottom,u,1),vertex(half,bottom,1-u,1),
                    vertex(half,bottom+1.4f,1-u,0),vertex(-half,bottom+1.4f,u,0)
                });
                remaining-=.45f;
                bottom+=.45f;
                half*=.9f;
                z-=.03f;
            }
        };
        // PunchyArmRenderer.renderFlameOnArmBase uses the arm's own axes
        // for both sides, including the four outer offsets and centre.
        for (float y:{-.02f,-.22f,-.42f,-.62f}) {
            glm::vec3 centre{.004f,.56f+y,.2f};
            for (float angle:{0.f,1.5707964f,3.1415927f,4.712389f})
                emit(centre+glm::vec3{.06f*std::cos(angle),0,.06f*std::sin(angle)},angle,.24f,.32f);
            emit(centre+glm::vec3{0,0,-.02f},0,.18f,.28f);
        }
        return out;
    }();
    return mesh;
}
} // namespace punchy::flames
