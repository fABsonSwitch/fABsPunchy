#include "HeldModels.h"
#include "mc/client/game/IClientInstance.h"
#include "mc/client/gui/screens/ScreenContext.h"
#include "mc/client/player/LocalPlayer.h"
#include "mc/client/renderer/BaseActorRenderContext.h"
#include "mc/client/renderer/game/ItemInHandRenderer.h"
#include "mc/client/renderer/TextureGroup.h"
#include "mc/client/renderer/RenderMaterialGroup.h"
#include "mc/client/renderer/Tessellator.h"
#include "mc/client/renderer/TessellatorQuadInfo.h"
#include "mc/common/client/renderer/helpers/MeshHelpers.h"
#include "mc/common/Brightness.h"
#include "mc/deps/core/math/Color.h"
#include "mc/deps/core/file/PathView.h"
#include "mc/deps/core/file/PathBuffer.h"
#include "mc/deps/core/renderer/RenderMaterialInfo.h"
#include "mc/deps/core/resource/ResourceLocation.h"
#include "mc/deps/core/string/HashedString.h"
#include "mc/deps/core_graphics/TextureSetLayerType.h"
#include "mc/deps/minecraft_renderer/renderer/TexturePtr.h"
#include "mc/deps/minecraft_renderer/renderer/BedrockTextureData.h"
#include "mc/deps/minecraft_renderer/renderer/IsMissingTexture.h"
#include "mc/deps/minecraft_renderer/renderer/MaterialPtr.h"
#include "mc/deps/minecraft_renderer/renderer/RenderMaterial.h"
#include "mc/deps/minecraft_renderer/resources/ClientTexture.h"
#include "mc/deps/minecraft_renderer/resources/OffscreenCaptureDescription.h"
#include "mc/deps/minecraft_renderer/resources/ServerTexture.h"
#include "mc/deps/renderer/Camera.h"
#include <glm/glm.hpp>
#include <set>

namespace punchy::models {
bool requestTextures(BaseActorRenderContext& ctx, Library const& library) {
    auto group=ctx.mClientInstance.getTextureGroup();
    if (!group) return false;
    std::set<std::string_view> requested;
    for (auto const& [id,model] : library) {
        for (auto const& batch : model) {
            if (!requested.insert(batch.texture).second) continue;
            (void)group->getTexture(::ResourceLocation{Core::PathView(batch.texture.c_str())},
                                    false,std::nullopt,cg::TextureSetLayerType::Color);
        }
    }
    return true;
}

void requestTextures(BaseActorRenderContext& ctx, Model const& model) {
    auto group=ctx.mClientInstance.getTextureGroup();
    if (!group) return;
    for (auto const& batch : model) {
        (void)group->getTexture(::ResourceLocation{Core::PathView(batch.texture.c_str())},
                                false,std::nullopt,cg::TextureSetLayerType::Color);
    }
}

bool draw(BaseActorRenderContext& ctx, Model const& model, int tick, uint32_t tint, Actor* holder) {
    auto& screen=ctx.mScreenContext;
    auto group=ctx.mClientInstance.getTextureGroup();
    auto service=screen.tessellator.mBufferResourceService.lock();
    if (!service || !group || model.empty()) return false;
    // Resolve every layer before replacing any part of the native item.
    std::vector<mce::TexturePtr> textures;
    textures.reserve(model.size());
    std::vector<mce::MaterialPtr> materials;
    materials.reserve(model.size());
    for (auto const& batch:model) {
        // Inverted cuboids form silhouettes. Drawing both sides fills the
        // interior with the outline colour and hides the original texture.
        auto name=(batch.flags & Batch::PotionTint) ? "item_in_hand_entity_alphatest_one_sided_color" :
                  (batch.flags & Batch::Blend) ? "entity_alphablend_nocolor" : "entity_alphatest_one_sided";
        auto& material=materials.emplace_back(mce::RenderMaterialGroup::switchable(),HashedString(name));
        auto const& info=material.mRenderMaterialInfoPtr.get();
        if (!info || !info->mPtr || info->mHashedName->getString()!=name) return false;
        auto texture=group->getTexture(::ResourceLocation{Core::PathView(batch.texture.c_str())},
                                       false,std::nullopt,cg::TextureSetLayerType::Color);
        if (!texture.mClientTexture || !texture.mResourceLocationPtr ||
            !(unsigned(texture.mClientTexture->mTextureLoadState)&unsigned(TextureLoadState::LoadedBit)) ||
            texture.mClientTexture->mIsMissingTexture==IsMissingTexture::Yes) return false;
        textures.push_back(std::move(texture));
    }
    for (size_t i=0; i<model.size(); ++i) {
        auto const& quads=model[i].quads;
        auto uv=model[i].frames.at(tick);
        auto submit=[&](mce::MaterialPtr const& material) {
            Tessellator local(service);
            local.begin({},mce::PrimitiveMode::TriangleList,int(quads.size()*6),false);
            for (auto const& q:quads) {
                auto p = [&](int j) { return glm::vec3{q[j].x,q[j].y,q[j].z}; };
                auto normal = glm::cross(p(1)-p(0),p(2)-p(0));
                float len = glm::length(normal);
                normal = len>1.e-9f ? normal/len : glm::vec3{0,1,0};
                for (int k : {0,1,2,0,2,3}) {
                    auto const& v = q[k];
                    local.mNextUV[0]->emplace(uv.u(v.u),uv.v(v.v));
                    local.mNextNormal->emplace(normal,0.f);
                    if (model[i].flags & Batch::PotionTint)
                        local.color(((tint>>16)&255)/255.f,((tint>>8)&255)/255.f,(tint&255)/255.f,1.f);
                    local.vertex(v.x,v.y,v.z);
                }
            }
            using Binding=std::variant<std::monostate,mce::TexturePtr,mce::ClientTexture,mce::ServerTexture>;
            Binding const texture(std::in_place_type<mce::TexturePtr>,textures[i]);
            MeshHelpers::renderMeshImmediately(screen,local,material,texture,OffscreenCaptureDescription{});
        };
        if (model[i].flags & Batch::Emissive) {
            // Vanilla's emissive layer relies on ignore_lighting in its render
            // controller. These meshes bypass controllers and their Java alpha
            // markers aren't Bedrock's emissive mask. Keep the culled material
            // and light this batch through the held actor's shader instead.
            if (auto* actor=holder ? holder : ctx.mClientInstance.getLocalPlayer()) {
                auto& renderer=ctx.mItemInHandRenderer;
                bool const ignored=ctx.mIgnoresLighting;
                auto restore=gsl::finally([&] {
                    ctx.mIgnoresLighting=ignored;
                    renderer.setupShaderParameters(screen,ctx,*actor,ctx.mFrameAlpha);
                });
                ctx.mIgnoresLighting=true;
                ActorShaderManager::setupShaderParameters(
                    screen,ctx,*actor,renderer._getOverlayColor(*actor,ctx.mFrameAlpha),
                    ctx.mFrameAlpha,Brightness::MAX(),std::nullopt);
                submit(materials[i]);
                continue;
            }
        }
        submit(materials[i]);
    }
    return true;
}
} // namespace punchy::models
