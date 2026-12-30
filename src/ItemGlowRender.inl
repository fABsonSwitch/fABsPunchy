#include "ItemGlow.h"
#include "mc/deps/renderer/MatrixStack.h"

// A single textured billboard. Use the stock particle materials with
// depth writes off. Keep emission local to the held model.
namespace punchy::glow {
void render(BaseActorRenderContext& ctx,Profile const& profile,glm::vec3 center,float alpha,float brightness) {
    auto& screen=ctx.mScreenContext;
    auto& camera=screen.camera;
    if (!(alpha>.001f && brightness>0) || camera.worldMatrixStack->stack->empty() ||
        camera.viewMatrixStack->stack->empty()) return;
    auto service=screen.tessellator.mBufferResourceService.lock();
    auto group=ctx.mClientInstance.getTextureGroup();
    if (!service || !group) return;
    auto name=profile.additive ? "particles_add" : "particles_blend";
    mce::MaterialPtr material(mce::RenderMaterialGroup::switchable(),HashedString(name));
    auto const& info=material.mRenderMaterialInfoPtr.get();
    if (!info || !info->mPtr || info->mHashedName->getString()!=name) return;
    auto texture=group->getTexture(::ResourceLocation{Core::PathView(profile.texture.c_str())},
                                  false,std::nullopt,cg::TextureSetLayerType::Color);
    if (!texture.mClientTexture || !texture.mResourceLocationPtr ||
        !(unsigned(texture.mClientTexture->mTextureLoadState)&unsigned(TextureLoadState::LoadedBit)) ||
        texture.mClientTexture->mIsMissingTexture==IsMissingTexture::Yes) return;
    auto const& view=*camera.viewMatrixStack->getTop()._m;
    if (!(std::abs(glm::determinant(view))>=1.e-8f)) return;
    auto point=view*glm::vec4{center,1};
    if (!(std::abs(point.x)<128 && std::abs(point.y)<128 && std::abs(point.z)<128)) return;
    auto restore=camera.worldMatrixStack->push(false);
    *camera.worldMatrixStack->getTop()._m=glm::inverse(view);
    Tessellator mesh(service);
    mesh.begin({},mce::PrimitiveMode::TriangleList,6,false);
    auto vertex=[&](float u,float v) {
        mesh.color(brightness,brightness,brightness,alpha);
        mesh.mNextUV[0]->emplace(u,v);
        mesh.vertex(point.x+(2*u-1)*profile.radius,point.y+(1-2*v)*profile.radius,point.z);
    };
    vertex(0,0);vertex(0,1);vertex(1,1);
    vertex(0,0);vertex(1,1);vertex(1,0);
    using Binding=std::variant<std::monostate,mce::TexturePtr,mce::ClientTexture,mce::ServerTexture>;
    Binding const binding(std::in_place_type<mce::TexturePtr>,texture);
    MeshHelpers::renderMeshImmediately(screen,mesh,material,binding,OffscreenCaptureDescription{});
}
} // namespace punchy::glow
