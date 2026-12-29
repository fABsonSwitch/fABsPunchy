// Included in punchy::client. The player tick owns the mount clock.
// Camera setup reads a copy before querying other providers.
std::array<mount::Clock,4> mountClocks{};
thread_local std::array<mount::Applied,4> mountViews{};
bool horseType(ActorType id) {
    switch (id) {
    case ActorType::Horse: case ActorType::SkeletonHorse: case ActorType::ZombieHorse:
    case ActorType::Donkey: case ActorType::Mule: case ActorType::Llama:
    case ActorType::TraderLlama: case ActorType::Camel: case ActorType::CamelHusk:
        return true;
    default:return false;
    }
}
std::uint64_t horseId(LocalPlayer& player) {
    auto* ride=player.getVehicle();
    return ride && ride->hasRuntimeID() && horseType(ride->getEntityTypeId()) ?
        std::uint64_t(ride->getRuntimeID().rawID) : 0;
}

LL_TYPE_INSTANCE_HOOK(MountView,ll::memory::HookPriority::Normal,LevelRendererPlayer,
                      &LevelRendererPlayer::setupCamera,void,::mce::Camera& camera,float alpha) {
    origin(camera,alpha);
    if (!enabled || &camera!=&mClientInstance.getCamera()) return;
    auto* player=mClientInstance.getLocalPlayer();
    if (!player) return;
    auto slot=unsigned(player->getClientSubId());
    if (slot>=mountViews.size()) return;
    auto& applied=mountViews[slot];
    applied={};
    if (!(alpha>=0 && alpha<=1) || camera.viewMatrixStack->stack->empty() ||
        !player->hasRuntimeID() || player->mRemoved || !player->mLevel ||
        !player->isAlive() || player->isSleeping() || player->isSpectator()) return;
    auto id=horseId(*player);
    if (!id) return;
    auto key=selection(*player,player->getCarriedItem());
    int tick=player->mTickCount;
    int start;
    {
        std::lock_guard lock(swingMutex);
        start=mountClocks[slot].begin(key,id,tick);
    }
    if (start<0 || tick-start>40) return;
    auto* target=mClientInstance.getCameraActor();
    if (!target) target=mClientInstance.getCameraTargetActor();
    auto cfg=settings::read();
    if (!mount::eligible(*cfg,target==player,mClientInstance.getOptions().getPlayerViewPerspective())) return;
    auto bank=library.load();
    if (!bank) return;
    auto turn=mount::rotation(*bank,start,tick,alpha);
    if (!turn || !mountCameraAvailable(slot,key.actor,tick)) return;
    auto& view=*camera.viewMatrixStack->getTop()._m;
    float det=glm::determinant(glm::mat3(view));
    if (!std::isfinite(det) || std::abs(det)<1.e-7f) return;
    // Java CameraMixin postmultiplies the camera quaternion, so the
    // world-to-camera view gets the inverse rotation on its left.
    view=glm::transpose(*turn)*view;
    camera.updateViewMatrixDependencies();
    applied={key.actor,id,key.dimension,tick,*turn};
}
