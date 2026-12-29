namespace mapRender {

// A native map submission can include paper, terrain, several decorations
// and player markers. Keep a separate change of basis for each hand.
struct Submission {
    static inline thread_local Submission* active{};
    MapGrip& grip;
    glm::mat4 root;
    bool left;
    std::optional<glm::mat4> correction;
    bool applying{};

    template<class Draw> void layer(mce::MeshContext& ctx,
                                    mce::MaterialPtr const& material,Draw&& draw) {
        auto& camera=ctx.camera;
        if (applying || third::first!=1 || third::ui || ctx.isDrawingUI ||
            &camera!=&grip.ctx.mScreenContext.camera || camera.worldMatrixStack->stack->empty() ||
            camera.viewMatrixStack->stack->empty()) return draw();
        auto& stack=*camera.worldMatrixStack;
        auto const world=*stack.getTop()._m;
        if (!correction) {
            if (!material.mRenderMaterialInfoPtr.get() ||
                material.mRenderMaterialInfoPtr->mHashedName->getString()!="map") return draw();
            correction=maps::placement(root,world,*(left ? grip.hands.off : grip.hands.main),left);
            if (!correction) return draw();
        }
        auto scope=stack.push(false);
        *stack.getTop()._m=*correction*world;
        applying=true;
        auto restore=gsl::finally([this]{applying=false;});
        draw();
    }
};

LL_TYPE_INSTANCE_HOOK(Photo,ll::memory::HookPriority::Normal,ItemInHandRenderer,
    &ItemInHandRenderer::_renderPhotoMapItem,void,::BaseActorRenderContext& ctx,::Player& player,float alpha,bool main) {
    auto* grip=MapGrip::active;
    auto previous=std::exchange(Submission::active,nullptr);
    auto restore=gsl::finally([previous]{Submission::active=previous;});
    auto& camera=ctx.mScreenContext.camera;
    if (!grip || !(main ? grip->hands.main : grip->hands.off) || previous || &camera!=&grip->ctx.mScreenContext.camera ||
        camera.worldMatrixStack->stack->empty() || &player!=grip->actor ||
        third::first!=1 || third::ui || ctx.mIsRenderingOnMap) return origin(ctx,player,alpha,main);
    Submission frame{*grip,*camera.worldMatrixStack->getTop()._m,!main,{}};
    Submission::active=&frame;
    origin(ctx,player,alpha,main);
}

using Texture=std::variant<std::monostate,mce::TexturePtr,mce::ClientTexture,mce::ServerTexture>;
using MeshFn=void(mce::Mesh::*)(mce::MeshContext&,mce::MaterialPtr const&,Texture const&,uint,uint,::OffscreenCaptureDescription const&,mce::IndexBufferContainer const*) const;
LL_TYPE_INSTANCE_HOOK(Mesh,ll::memory::HookPriority::Normal,mce::Mesh,static_cast<MeshFn>(&mce::Mesh::renderMesh),void,
    mce::MeshContext& c,mce::MaterialPtr const& mat,Texture const& tex,uint start,uint amount,
    ::OffscreenCaptureDescription const& info,mce::IndexBufferContainer const* index) {
    auto draw=[&]{origin(c,mat,tex,start,amount,info,index);};
    if (auto* pass=Submission::active) return pass->layer(c,mat,draw);
    draw();
}

} // namespace mapRender
