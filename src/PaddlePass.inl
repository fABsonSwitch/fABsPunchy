namespace paddlePass {
using namespace punchy::paddles;
using Dispatch=void (::ActorRenderDispatcher::*)(
    BaseActorRenderContext&,Actor&,Vec3 const&,Vec3 const&,Vec2 const&,bool);
static thread_local std::array<paddles::Frame,4> previous;
static std::atomic_bool installed{};
struct Capture {
    RidePlayback state;
    RidePlayback::Input input;
    Selection key;
    int offId;
    Owner owner;
    BaseActorRenderContext* ctx;
    clips::Bank const* bank;
};
static void remember(Pass& pass,Capture const& c,glm::mat4 const& motion) {
    if(!c.bank || !pass.player || !pass.useArmFrame || pass.nativeEmpty || pass.authored ||
       pass.binding || pass.mapSupport || pass.handoff || pass.transfer || !pass.view ||
       pass.view->stack->empty() || pass.subclient>=previous.size()) return;
    auto& screen=c.ctx->mScreenContext;
    auto& lens=*screen.camera.projectionMatrixStack;
    if(lens.stack->empty())return;
    Arms arms;
    arms.source={c.key.actor,c.input.vehicle,c.key.dimension,pass.tick,c.ctx->mFrameAlpha};
    arms.lens=*lens.top()._m;
    auto base=*pass.view->getTop()._m*pass.cameraFrame*motion;
    for(bool left:{false,true}) {
        if(left && (pass.brace<.999f || pass.sleeve.scale<.01f))continue;
        arms.eye[left]=base*ArmEffects::frame(left,pass.sleeve.turn,pass.sleeve.shift,pass.sleeve.scale);
        arms.visible[left]=true;
    }
    previous[pass.subclient].remember(*c.bank,c.key,c.offId,c.owner,arms,c.state,c.input);
}
static RidePlayback::Input live(BaseActorRenderContext& ctx,LocalPlayer& rider,Actor& boat,
                                RidePlayback::Input q) {
    q.headYaw=RidePlayback::Input::boatLook(rider.getRotation().y,boat.getRotation().y);
    q.pitch=rider.getRotation().x;
    auto const& delta=boat.getPosDelta();
    q.speed=std::hypot(delta.x,delta.z);
    q.side=q.forward=0;
    q.paddles(false,false);
    if(auto in=rider.getEntityContext().tryGetComponent<::MoveInputComponent>()) {
        auto& v=*in->mMove;
        q.side=std::clamp(v.x,-1.f,1.f);
        q.forward=std::clamp(v.y,-1.f,1.f);
        auto const& bits=*in->mIsPaddling;
        q.paddles(bits[unsigned(SharedTypes::Side::Left)],bits[unsigned(SharedTypes::Side::Right)]);
        using Flag=::MoveInputState::Flag;
        bool unlocked=ctx.mClientInstance.isInGameInputEnabled() &&
            !in->mFlagValues->test(unsigned(::MoveInputComponent::Flag::MoveInputStateLocked));
        auto down=[&](Flag k){return unlocked && in->mInputState->mFlagValues->test(unsigned(k));};
        bool ul=down(Flag::UpLeft),ur=down(Flag::UpRight),dl=down(Flag::DownLeft),dr=down(Flag::DownRight);
        q.steer(down(Flag::Up)||ul||ur,down(Flag::Down)||dl||dr,down(Flag::Left)||ul||dl,down(Flag::Right)||ur||dr);
    }
    return q;
}
struct Draw {
    static inline thread_local Draw* active{};
    ScreenContext* screen{};
    glm::mat4 pose[2]{glm::mat4{1},glm::mat4{1}};
    bool ready[2]{},cargo{};
    int tick{};
};
static void prepare(BaseActorRenderContext& ctx,Actor& boat,Vec3 const& pos,Vec2 const& rot,Draw& out){
    auto& screen=ctx.mScreenContext;
    auto slot=unsigned(screen.subClientId);
    if(slot>=previous.size())return;
    auto const& prior=previous[slot];
    if(!prior.last.vehicle || !boat.hasRuntimeID() || std::uint64_t(boat.getRuntimeID().rawID)!=prior.last.vehicle)return;
    auto type=boat.getEntityTypeId();
    bool cargo=type==ActorType::ChestBoatRideable;
    if(!cargo && type!=ActorType::BoatRideable)return;
    if(!ctx.mIsOnScreen || ctx.mIsRenderingOnMap || screen.isDrawingUI ||
       screen.isDrawingPersistentUIElement || screen.isCapturingPanorama || screen.isDrawingFirstPersonObjects ||
       ctx.mClientInstance.getOptions().getPlayerViewPerspective()!=0)return;
    auto* rider=ctx.mClientInstance.getLocalPlayer();
    if(!rider || rider->getVehicle()!=&boat || !rider->hasUniqueID() || !rider->hasRuntimeID() ||
       boat.getControllingPlayer()!=rider->getOrCreateUniqueID() || !rider->isAlive() ||
       rider->isSleeping() || rider->isSpectator() || rider->isScoping() || rider->getStatusFlag(ActorFlags::Invisible) ||
       rider->getItemUseDuration()>0 || rider->mAttackAnim || rider->mOAttackAnim || rider->mDestroyingBlock)return;
    auto cfg=settings::read();
    auto bank=library.load();
    if(!cfg->enableMod || !cfg->showArms || cfg->disableBoatFirstPersonAnimations || !bank)return;
    auto& actor=*rider;
    auto key=selection(actor,actor.getCarriedItem());
    int off=actor.getOffhandSlot().isNull()?-1:actor.getOffhandSlot().getId();
    int tick=actor.mTickCount;
    auto owner=viewFor(slot,key.actor,tick).owner;
    auto now=Identity{key.actor,prior.last.vehicle,key.dimension,tick,ctx.mFrameAlpha};
    auto input=live(ctx,actor,boat,prior.mount);
    auto arms=prior.predict(*bank,key,off,owner,now,input);
    if(!arms.visible[0] && !arms.visible[1])return;
    auto& camera=screen.camera;
    if(camera.worldMatrixStack->stack->empty() || camera.viewMatrixStack->stack->empty() ||
       camera.projectionMatrixStack->stack->empty())return;
    auto view=*camera.viewMatrixStack->top()._m;
    auto lens=*camera.projectionMatrixStack->top()._m;
    auto const& box=boat.getAABB();
    auto hull=HullFrame::from({pos.x,pos.y,pos.z},rot.y,box.max.x-box.min.x,box.max.y-box.min.y,
                              view,arms.lens,lens);
    if(!hull)return;
    out.screen=&screen;
    out.cargo=cargo;
    out.tick=tick;
    for(bool left:{false,true}) {
        if(auto pose=hull->world(arms,now,left)){
            out.pose[left]=*pose;
            out.ready[left]=true;
        }
    }
}
LL_TYPE_INSTANCE_HOOK(BoatPass,ll::memory::HookPriority::Low,::ActorRenderDispatcher,
    static_cast<Dispatch>(&::ActorRenderDispatcher::render),void,
    BaseActorRenderContext& ctx,Actor& boat,Vec3 const& target,Vec3 const& pos,Vec2 const& rot,bool ignoreLighting) {
    auto render=[&]{origin(ctx,boat,target,pos,rot,ignoreLighting);};
    if(!Draw::active && (!installed || !enabled || current || third::first || third::ui))return render();
    auto prior=std::exchange(Draw::active,nullptr);
    auto restore=gsl::finally([prior]{Draw::active=prior;});
    auto slot=unsigned(ctx.mScreenContext.subClientId);
    if(prior || slot>=previous.size() || !previous[slot].last.vehicle || !boat.hasRuntimeID() ||
       std::uint64_t(boat.getRuntimeID().rawID)!=previous[slot].last.vehicle)return render();
    Draw pass;
    try{prepare(ctx,boat,pos,rot,pass);}catch(...){return render();}
    if(pass.ready[0] || pass.ready[1])Draw::active=&pass;
    render();
}
static bool shape(::ModelPart const* p,size_t parts,bool left) {
    if(!p || !p->mVisible || p->mNeverRender || p->mParent || p->mMirror)return false;
    auto const& pos=*p->mPos;
    return stockShape(parts,left,{pos.x,pos.y,pos.z},p->mPartIndex,p->mCubes->size());
}
using LastPose=std::optional<glm::mat4> const&;
using UniformOpt=std::optional<::MERSUniformData> const&;
LL_TYPE_INSTANCE_HOOK(PaddleBones,ll::memory::HookPriority::Normal,::SkinnedMesh,&::SkinnedMesh::draw,void,
    ::ScreenContext& screen, ::dragon::RenderMetadata const& meta, ::RenderController const* controller,
    uint idx, ::MaterialVariants const& mat, ::ClientPBRTextureData const& texture,::SortedMeshDrawList* queue,
    LastPose last, UniformOpt uniforms, ::ShadowContext shadow,bool dither){
    auto* pass=Draw::active;
    auto native=[&]{origin(screen,meta,controller,idx,mat,texture,queue,last,uniforms,shadow,dither);};
    if(current && current->applied && current->rowing && current->useArmFrame && current->brace>=.999f &&
       !queue && mUseBones && mTotalVertices==72 && mSkinnedParts->size()==2 && mBoneMatrices->size()==2){
        auto stock=[&](size_t slot,std::string_view name){
            auto* p=(*mSkinnedParts)[slot];
            return p && p->mVisible && !p->mNeverRender && size_t(p->mPartIndex)==slot && p->mName->getString()==name;
        };
        if(stock(0,"leftarm") && stock(1,"leftsleeve")){
            auto const& arm=current->sleeve;
            auto shoulder=glm::vec3{5,2,0}+arm.shift*glm::vec3{1,-1,1};
            SupportHeight pose{*mBoneMatrices},prior{*mPreviousBoneMatrices};
            if(pose.align(shoulder) && !last)prior.align(shoulder);
            return native();
        }
    }
    if(!pass || pass->screen!=&screen || queue || idx || !mUseBones ||
       screen.camera.worldMatrixStack->stack->empty())return native();
    auto const& nodes=*mSkinnedParts;
    if(!stockBatch(pass->cargo,nodes.size(),mTotalVertices) || mBoneMatrices->size()!=nodes.size() ||
       !shape(nodes[paddleSlot(nodes.size(),true)],nodes.size(),true) ||
       !shape(nodes[paddleSlot(nodes.size(),false)],nodes.size(),false))return native();
    auto const& frame=*screen.camera.worldMatrixStack->top()._m;
    BoneScope posed{*mBoneMatrices};
    if(!posed.bind(frame,pass->pose,pass->ready))return native();
    // Without a previous actor transform this renderer mirrors the current
    // palette into its previous-frame buffer. Keep those two entries paired.
    BoneScope paired{*mPreviousBoneMatrices};
    if(!last && mPreviousBoneMatrices->size()==nodes.size())
        paired.bind(frame,pass->pose,pass->ready);
    Draw::active=nullptr;
    auto restore=gsl::finally([pass]{Draw::active=pass;});
    native();
}
static bool dispatcher{},bones{};
static void start(){
    if(!bones)bones=PaddleBones::hook()>=0;
    if(bones && !dispatcher)dispatcher=BoatPass::hook()>=0;
    installed=dispatcher && bones;
}
static bool stop(){
    installed=false;
    if(dispatcher && BoatPass::unhook())dispatcher=false;
    if(bones && PaddleBones::unhook())bones=false;
    return !dispatcher && !bones;
}
} // namespace paddlePass
