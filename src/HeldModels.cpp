#include "HeldModels.h"
#include "CreatureMotion.h"
#include "mc/legacy/ActorRuntimeID.h"
#include <chrono>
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
#include "mc/deps/core/math/Vec4.h"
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
#include "mc/deps/minecraft_renderer/renderer/Mesh.h"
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

static creature::Pose creaturePose(BaseActorRenderContext& ctx,creature::Hand hand) {
    auto* viewer=ctx.mClientInstance.getLocalPlayer();
    if (!viewer || !viewer->hasRuntimeID()) return {};
    static thread_local std::array<std::array<creature::Frame,2>,4> frames;
    auto slot=static_cast<unsigned>(viewer->getClientSubId());
    if (slot>=frames.size()) return {};
    double now=std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
    auto& frame=frames[slot][hand==creature::Hand::Left ? 1 : 0];
    return frame.sample(std::uint64_t(viewer->getRuntimeID().rawID),viewer->mTickCount,ctx.mFrameAlpha,
                        now,viewer->getRotation().y,viewer->getPosDelta().y,viewer->isOnGround());
}

static bool drawLayers(BaseActorRenderContext& ctx, Model const& model, int tick, uint32_t tint,
                       Actor* holder, bool enchanted, float opacity, creature::Hand hand=creature::Hand::None) {
    bool overlay=opacity>=0;
    auto& screen=ctx.mScreenContext;
    auto group=ctx.mClientInstance.getTextureGroup();
    auto service=screen.tessellator.mBufferResourceService.lock();
    if (!service || !group || model.empty()) return false;
    // Resolve every layer before replacing any part of the native item.
    std::vector<mce::TexturePtr> textures;
    textures.reserve(model.size());
    std::vector<mce::MaterialPtr> materials;
    materials.reserve(model.size());
    auto loaded=[](mce::TexturePtr const& texture) {
        return texture.mClientTexture && texture.mResourceLocationPtr &&
            (unsigned(texture.mClientTexture->mTextureLoadState)&unsigned(TextureLoadState::LoadedBit)) &&
            texture.mClientTexture->mIsMissingTexture!=IsMissingTexture::Yes;
    };
    for (auto const& batch:model) {
        // Inverted cuboids form silhouettes. Drawing both sides fills the
        // interior with the outline colour and hides the original texture.
        auto name=overlay ? "entity_alphablend" :
                  (batch.flags & Batch::PotionTint) ? "item_in_hand_entity_alphatest_one_sided_color" :
                  (batch.flags & Batch::Blend) ? "entity_alphablend_nocolor" : "entity_alphatest_one_sided";
        auto& material=materials.emplace_back(mce::RenderMaterialGroup::switchable(),HashedString(name));
        auto const& info=material.mRenderMaterialInfoPtr.get();
        if (!info || !info->mPtr || info->mHashedName->getString()!=name) return false;
        auto texture=group->getTexture(::ResourceLocation{Core::PathView(batch.texture.c_str())},
                                       false,std::nullopt,cg::TextureSetLayerType::Color);
        if (!loaded(texture)) continue;
        textures.push_back(std::move(texture));
    }
    // Request all layers on the same cold frame. Only draw a complete item.
    if (textures.size()!=model.size()) return false;
    // The stock bow controller binds base + enchanted on one mesh. Keep
    // every layer on the ordinary 3D path until both bindings are ready.
    auto& renderer=ctx.mItemInHandRenderer;
    auto const& foil=renderer.mGlintTexture.get();
    std::optional<mce::MaterialPtr> glint;
    std::vector<mce::Mesh> prepared;
    // The stock leather glint material applies the dye through the colour
    // mask instead of the vertex stream. Leave every other dyed item alone.
    bool const leather=model.size()==1 && model.front().flags==Batch::PotionTint &&
                       model.front().texture=="textures/models/armor/leather_1";
    if (enchanted && holder && loaded(foil) && foil.mClientTexture->mClientTexture.get() &&
        (leather || std::ranges::all_of(model,[](Batch const& b){return !b.flags;})) &&
        std::ranges::all_of(textures,[](auto const& t){return bool(t.mClientTexture->mClientTexture.get());})) {
        auto const name=leather ? "entity_alphatest_change_color_glint" : "entity_alphatest_glint";
        glint.emplace(mce::RenderMaterialGroup::switchable(),HashedString(name));
        auto const& info=glint->mRenderMaterialInfoPtr.get();
        if (!info || !info->mPtr || info->mHashedName->getString()!=name) glint.reset();
        else prepared.reserve(model.size());
    }
    auto pose=hand==creature::Hand::None ? creature::Pose{} : creaturePose(ctx,hand);
    for (size_t i=0; i<model.size(); ++i) {
        auto const& quads=model[i].quads;
        auto layer=creature::layerMotion(hand,model[i].texture,model.front().display,pose);
        auto uv=model[i].frames.at(tick);
        auto submit=[&](mce::MaterialPtr const& material) {
            Tessellator local(service);
            local.begin({},mce::PrimitiveMode::TriangleList,int(quads.size()*6),false);
            auto submitQuad=[&](Quad const& q) {
                auto p = [&](int j) { return glm::vec3{q[j].x,q[j].y,q[j].z}; };
                auto normal = glm::cross(p(1)-p(0),p(2)-p(0));
                float len = glm::length(normal);
                normal = len>1.e-9f ? normal/len : glm::vec3{0,1,0};
                for (int k : {0,1,2,0,2,3}) {
                    auto const& v = q[k];
                    local.mNextUV[0]->emplace(uv.u(v.u),uv.v(v.v));
                    local.mNextNormal->emplace(normal,0.f);
                    if (overlay) local.color(1.f,1.f,1.f,opacity);
                    else if (!glint && (model[i].flags & Batch::PotionTint))
                        local.color(((tint>>16)&255)/255.f,((tint>>8)&255)/255.f,(tint&255)/255.f,1.f);
                    local.vertex(v.x,v.y,v.z);
                }
            };
            if (layer) {
                for (auto const& q:quads) submitQuad(creature::move(q,*layer));
            } else {
                for (auto const& q:quads) submitQuad(q);
            }
            if (glint) {
                prepared.emplace_back(local.end(Tessellator::UploadMode::Buffered,"Punchy archery",
                                                SupplementaryFieldAutoGenerationMode::None));
                return;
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
    if (glint) {
        // No geometry has been submitted yet. A failed upload can still
        // take the ordinary immediate path without duplicating any batch.
        if (!std::ranges::all_of(prepared,[](auto const& m){return m.isValid();}))
            return draw(ctx,model,tick,tint,holder,false);
        auto restore=gsl::finally([&] {renderer.setupShaderParameters(screen,ctx,*holder,ctx.mFrameAlpha);});
        constexpr mce::Color white{1.f,1.f,1.f,1.f};
        mce::Color const dye{((tint>>16)&255)/255.f,((tint>>8)&255)/255.f,(tint&255)/255.f,1.f};
        Vec4 uvAnim{};
        uvAnim.z=1.f;
        uvAnim.w=1.f;
        ActorShaderManager::setupShaderParameters(screen,ctx,*holder,
            renderer._getOverlayColor(*holder,ctx.mFrameAlpha),leather?dye:white,white,uvAnim,1.f,ctx.mFrameAlpha,true);
        for (size_t i=0;i<prepared.size();++i) {
            mce::ClientTexture const* pair[]{&textures[i].mClientTexture->mClientTexture.get(),
                                            &foil.mClientTexture->mClientTexture.get()};
            prepared[i].renderMesh(screen,*glint,gsl::span<mce::ClientTexture const*>{pair},
                0,unsigned(model[i].quads.size()*6),OffscreenCaptureDescription{},nullptr);
        }
    }
    return true;
}

bool draw(BaseActorRenderContext& ctx, Model const& model, int tick, uint32_t tint, Actor* holder, bool enchanted,
          creature::Hand hand) {
    return drawLayers(ctx,model,tick,tint,holder,enchanted,-1.f,hand);
}

bool drawOverlay(BaseActorRenderContext& ctx, Model const& model, int tick, float alpha) {
    if (!(alpha>.001f && alpha<=1.f) || model.size()!=1 || model.front().flags>Batch::Blend) return false;
    bool blend=alpha<1.f || (model.front().flags & Batch::Blend);
    return drawLayers(ctx,model,tick,0xffffff,nullptr,false,blend ? alpha : -1.f);
}
} // namespace punchy::models

#include "ItemParticlesRender.inl"
#include "ItemGlowRender.inl"
