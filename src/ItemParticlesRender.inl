#include "ItemParticles.h"
#include "mc/world/level/BlockSource.h"

namespace punchy::particles {
// The hand render has finished. Use its native colour material, one
// submission per visible atlas/light pair, with no custom pack assets.
void render(BaseActorRenderContext& ctx,Actor& actor,Streams const& streams,
            glm::dvec3 eye,glm::mat3 const& inverse,bool glow) {
    auto& screen=ctx.mScreenContext;
    auto service=screen.tessellator.mBufferResourceService.lock();
    auto group=ctx.mClientInstance.getTextureGroup();
    if (!service || !group) return;
    auto& renderer=ctx.mItemInHandRenderer;
    mce::MaterialPtr material(mce::RenderMaterialGroup::switchable(),HashedString("entity_alphablend"));
    auto const& info=material.mRenderMaterialInfoPtr.get();
    if (!info || !info->mPtr || info->mHashedName->getString()!="entity_alphablend") return;
    static constexpr char const* textures[]{
        "textures/particle/cherry_petal_atlas","textures/particle/biome_tinted_leaves_atlas",
        "textures/particle/particles","textures/particle/cherry_petal_atlas"
    };
    static_assert(std::size(textures)==unsigned(Atlas::Count));
    std::array<int,std::size(textures)> counts{};
    for (auto const& hand:streams) for (auto const& dot:hand.active) ++counts[unsigned(dot.data.atlas)];
    auto right=glm::normalize(inverse[0]),up=glm::normalize(inverse[1]),normal=glm::normalize(inverse[2]);
    bool const ignored=ctx.mIgnoresLighting;
    auto restore=gsl::finally([&] {
        ctx.mIgnoresLighting=ignored;
        renderer.setupShaderParameters(screen,ctx,actor,ctx.mFrameAlpha);
    });
    for (unsigned a=0;a<counts.size();++a) {
        if (!counts[a]) continue;
        auto texture=group->getTexture(::ResourceLocation{Core::PathView(textures[a])},
                                       false,std::nullopt,cg::TextureSetLayerType::Color);
        if (!texture.mClientTexture || !texture.mResourceLocationPtr ||
            !(unsigned(texture.mClientTexture->mTextureLoadState)&unsigned(TextureLoadState::LoadedBit)) ||
            texture.mClientTexture->mIsMissingTexture==IsMissingTexture::Yes) continue;
        Tessellator mesh(service);
        mesh.begin({},mce::PrimitiveMode::TriangleList,counts[a]*6,false);
        for (auto const& hand:streams) for (auto const& p:hand.active) {
            if (a!=unsigned(p.data.atlas)) continue;
            glm::vec3 center{p.position-eye};
            auto color=p.data.tint;
            float size=p.size(),alpha=p.alpha();
            auto dx=right*size,dy=up*size;
            auto vertex=[&](bool r,bool lower){
                auto point=center+(r?dx:-dx)+(lower?-dy:dy);
                mesh.mNextUV[0]->emplace(r?p.region.z:p.region.x,lower?p.region.w:p.region.y);
                mesh.mNextNormal->emplace(normal,0.f);
                mesh.color(color.r,color.g,color.b,alpha);
                mesh.vertex(point.x,point.y,point.z);
            };
            vertex(false,false); vertex(false,true); vertex(true,true);
            vertex(false,false); vertex(true,true); vertex(true,false);
        }
        if (glow || a==unsigned(Atlas::CherryFall)) {
            ctx.mIgnoresLighting=a!=unsigned(Atlas::CherryFall);
            auto light=Brightness::MAX();
            if (!ctx.mIgnoresLighting) {
                auto ambient=std::clamp(actor.getBrightness(ctx.mFrameAlpha,actor.getDimensionBlockSource()),0.f,1.f);
                light.mValue=static_cast<unsigned char>(std::round((.7f+.3f*ambient)*float(light.mValue)));
            }
            ActorShaderManager::setupShaderParameters(screen,ctx,actor,renderer._getOverlayColor(actor,ctx.mFrameAlpha),
                                                       ctx.mFrameAlpha,light,std::nullopt);
        } else {
            ctx.mIgnoresLighting=false;
            renderer.setupShaderParameters(screen,ctx,actor,ctx.mFrameAlpha);
        }
        using Binding=std::variant<std::monostate,mce::TexturePtr,mce::ClientTexture,mce::ServerTexture>;
        Binding const binding(std::in_place_type<mce::TexturePtr>,texture);
        MeshHelpers::renderMeshImmediately(screen,mesh,material,binding,OffscreenCaptureDescription{});
    }
}
} // namespace punchy::particles
