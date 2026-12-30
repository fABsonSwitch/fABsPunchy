// Included in punchy::client. The native flame decision follows the hand
// inside the transparent pass. Never touch the actor, textures or materials.
namespace flameOverlay {
inline thread_local flames::ScreenPass* active{};
inline std::atomic_bool ready{};
inline bool transparent{},hand{},state{};
static void submitted(::Actor const* player,::ScreenContext const& screen) noexcept {
    if(active)active->submitted(player,&screen);
}
LL_TYPE_INSTANCE_HOOK(Transparent,ll::memory::HookPriority::Normal,::InGamePlayScreen,
    &::InGamePlayScreen::$_renderTransparentFirstPerson3DObjects,void,::ScreenContext& ctx,::LevelRenderer& level) {
    auto* before=std::exchange(active,nullptr);
    auto restore=gsl::finally([before]{active=before;});
    if(!ready || !enabled || before || !ctx.isDrawingFirstPersonObjects || ctx.isDrawingUI ||
       ctx.isDrawingPersistentUIElement || ctx.isCapturingPanorama)return origin(ctx,level);
    auto& client=*mClient;
    ::Actor const* local=client.getLocalPlayer();
    if(!local || client.getOptions().getPlayerViewPerspective()!=0)return origin(ctx,level);
    flames::ScreenPass pass{local,&ctx};
    active=&pass;
    origin(ctx,level);
}
LL_TYPE_INSTANCE_HOOK(Hand,ll::memory::HookPriority::Normal,::InGamePlayScreen,
    &::InGamePlayScreen::$_renderItemInHand,void,::ScreenContext& ctx,::Player& p) {
    if(!active)return origin(ctx,p);
    active->enter(static_cast<::Actor const*>(&p),&ctx);
    origin(ctx,p);
    active->finish();
}
LL_TYPE_INSTANCE_HOOK(Burning,ll::memory::HookPriority::Normal,::Actor,&::Actor::$isOnFire,bool) {
    bool const original=origin();
    return active && ready && enabled ? active->onFire(this,original) : original;
}
static bool stop() {
    ready=false;
    if(transparent && Transparent::unhook())transparent=false;
    if(hand && Hand::unhook())hand=false;
    if(state && Burning::unhook())state=false;
    return !transparent && !hand && !state;
}
static bool start() {
    if(!state)state=Burning::hook()>=0;
    if(!hand)hand=Hand::hook()>=0;
    if(!transparent)transparent=Transparent::hook()>=0;
    if(!state || !hand || !transparent){stop();return false;}
    ready=true;
    return true;
}
}
