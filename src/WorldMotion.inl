// Included from Client.cpp in punchy::client. Read physical state once
// per simulation tick even if a first-person frame is submitted repeatedly.
std::array<ReactionPlayback,4> reactions{};
LL_TYPE_INSTANCE_HOOK(ObserveEnvironment, ll::memory::HookPriority::Normal, LocalPlayer,
    &LocalPlayer::$normalTick, void) {
    origin();
    if (!enabled) return;
    auto slot=static_cast<unsigned>(getClientSubId());
    if (slot>=reactions.size()) return;
    auto cfg=settings::read();
    if (!hasRuntimeID() || !isAlive() || isSpectator()) {
        std::lock_guard lock(swingMutex);
        mountClocks[slot]={};
        reactions[slot]={};
        effects::states[slot]={};
        return;
    }
    auto const& item=getCarriedItem();
    auto const& off=getOffhandSlot();
    auto key=selection(*this,item);
    auto horse=horseId(*this);
    if (!cfg->enableMod || !cfg->showArms) {
        std::lock_guard lock(swingMutex);
        mountClocks[slot].observe(key,horse,mTickCount);
        reactions[slot]={};
        effects::states[slot]={};
        return;
    }
    auto bank=effects::art.load();
    auto condition=bank ? effects::observe(*this,item,off) : ArmEffects::Input{};
    ReactionPlayback::Input q;
    q.animationSpeed=cfg->animationSpeed;
    q.sleeping=isSleeping();
    // Estimate the full drop once on the simulation thread. Fluid
    // surfaces must not cut off a projected fall above an underwater block.
    bool heldMace=!cfg->disableNativeItemPhysics &&
        ((!item.isNull() && item.getTypeName()=="minecraft:mace") ||
         (!off.isNull() && off.getTypeName()=="minecraft:mace"));
    float vertical=getPosDelta().y;
    bool grounded=isOnGround();
    bool flying=isFlying();
    auto feet=getFeetPos();
    float remainingDrop=20.f;
    if (heldMace && !grounded && !flying && vertical<-.15f) {
        auto end=feet;
        end.y-=20.f;
        auto hit=getDimensionBlockSource().clip(feet,end,false,ShapeType::Collision,20,false,false,this,
            [](BlockSource const&,Block const&,bool){return true;},false);
        if (hit.mType==HitResultType::Tile) remainingDrop=std::clamp(feet.y-hit.mPos.y,0.f,20.f);
    }
    q.onFire=isOnFire();
    q.offItem=!off.isNull();
    q.primaryBusy=getItemUseDuration()>0 || isBlocking() || mAttackAnim || mOAttackAnim;
    std::lock_guard lock(swingMutex);
    mountClocks[slot].observe(key,horse,mTickCount);
    slots[slot].mace.step(key,mTickCount,heldMace,grounded,flying,vertical,feet.y,[&]{return remainingDrop;});
    q.equip=slots[slot].equip.playing();
    reactions[slot].tick(key,mTickCount,q);
    if (bank) effects::states[slot].tick(key,mTickCount,condition,cfg->enableMud);
}

bool waterCell(BlockSource& world,::BlockPos const& pos) {
    auto const& id=world.getLiquidBlock(pos).getTypeName();
    return id=="minecraft:water" || id=="minecraft:flowing_water";
}
// FallOverWater looks down from the centre of the feet. On a missed
// liquid hit, recover only a clear column above an exposed vanilla fluid.
// Keep collision shapes, waterlogged blocks and mixed fluids on the ray path.
float openWaterDistance(BlockSource& world, ::Vec3 const& start) {
    int top=int(world.getMaxHeight()), bottom=int(world.getMinHeight());
    if (top<=bottom || !std::isfinite(start.y) || start.y<bottom || start.y>top+256.f ||
        !(std::abs(start.x)<32000000.f && std::abs(start.z)<32000000.f)) return -1;
    int x=int(std::floor(start.x)), z=int(std::floor(start.z));
    int last=std::max(bottom,int(std::floor(start.y-256.f)));
    for (int y=std::min(top-1,int(std::floor(start.y)));y>=last;--y) {
        auto const& cell=world.getBlock(::BlockPos{x,y,z});
        auto const& id=cell.getTypeName();
        if (id=="minecraft:air") continue;
        if (id!="minecraft:water" && id!="minecraft:flowing_water") return -1;
        int level=cell.getState<int>(::VanillaStates::LiquidDepth()).value_or(-1);
        if (level<0 || level>15) return -1;
        // Java FlowingFluid maps falling water to level 8. With air above
        // the surface height is the water amount divided by nine.
        float height=float(level>=8 ? 8 : 8-level)/9.f;
        float distance=(start.y-float(y))-height;
        return distance>=0.f && distance<=256.f ? distance : -1.f;
    }
    return -1;
}
float waterDistance(LocalPlayer& actor) {
    auto& world=actor.getDimensionBlockSource();
    auto start=actor.getFeetPos();
    start.y+=.01f;
    auto end=start;
    end.y-=256.f;
    auto hit=world.clip(start,end,true,ShapeType::Collision,256,false,false,&actor,
        [](BlockSource const&,Block const&,bool){return true;},true);
    if (!hit.mIsHitLiquid || !waterCell(world,hit.mLiquid) ||
        (hit.mType==HitResultType::Tile && hit.mPos.y>hit.mLiquidPos.y+.001f))
        return openWaterDistance(world,start);
    return start.y-hit.mLiquidPos.y;
}
void sampleWorld(PlayerSlot& state,LocalPlayer& actor,float side,float forward,bool wet,bool support,
                 bool submerged,bool grounded,float vertical,float fall,bool swimming,bool swimEnabled) {
    auto& q=state.environment;
    q={};
    q.swimEnabled=swimEnabled;
    auto* vehicle=actor.getVehicle();
    auto& w=q.water;
    w.wet=wet;
    w.support=support;
    w.immersed=submerged;
    w.swimming=swimming;
    w.grounded=grounded;
    w.flying=actor.isFlying();
    w.gliding=actor.isGliding();
    w.riding=vehicle!=nullptr;
    w.vertical=vertical;
    w.fallDistance=fall;
    if (swimEnabled && !swimming && !vehicle && !w.flying && !w.gliding && (!wet || !submerged)) {
        auto const& box=actor.getAABB();
        auto& world=actor.getDimensionBlockSource();
        auto cells=WaterPlayback::probeFeet(box.min.x,box.max.x,box.min.z,box.max.z,box.min.y,
            box.max.y,!wet && state.mobility.water.needsDrySupport(),
            [&](int x,int y,int z){return waterCell(world,{x,y,z});},
            [&](int x,int y,int z){return bool(world.getBlock(::BlockPos{x,y,z}).mCachedComponentData->mIsSolid);});
        w.touching=cells.touching;
        w.shallow=!submerged && cells.shallow;
        w.drySupport=cells.drySupport;
    }
    if (swimEnabled && WaterPlayback::falling(w) && fall>.5f)
        w.waterBelow=waterDistance(actor);
    if (vehicle && vehicle->hasRuntimeID()) {
        using K=RidePlayback::Kind;
        auto type=vehicle->getEntityTypeId();
        if (horseType(type)) q.ride.kind=K::Horse;
        else if (type==ActorType::BoatRideable || type==ActorType::ChestBoatRideable) {
            // Only the controlling rider can contribute paddle input.
            // The caller reads MoveInputComponent after this ownership gate.
            if (actor.hasUniqueID() && vehicle->getControllingPlayer()==actor.getOrCreateUniqueID()) {
                q.ride.kind=K::Boat;
                auto const& view=actor.getRotation();
                q.ride.pitch=view.x;
                q.ride.headYaw=RidePlayback::Input::boatLook(view.y,vehicle->getRotation().y);
            }
        }
        q.ride.vehicle=static_cast<std::uint64_t>(vehicle->getRuntimeID().rawID);
        auto const& speed=vehicle->getPosDelta();
        q.ride.speed=std::hypot(speed.x,speed.z);
        q.ride.forward=forward;
        q.ride.side=side;
    }
    auto const& v=actor.getPosDelta();
    q.flight={std::hypot(v.x,v.y,v.z),w.gliding,grounded,actor.isInWater(),swimming};
    q.flight.flying=w.flying;
    q.flight.vertical=v.y;
    if (w.gliding || state.mobility.flight.bare) {
        auto const& chest=actor.getArmor(SharedTypes::Legacy::ArmorSlot::Torso);
        q.flight.wings=!chest.isNull() && chest.getTypeName()=="minecraft:elytra";
    }
    state.walkSpeed=std::lerp(state.walkSpeed,std::clamp(4.f*state.stride.distance,0.f,1.f),.4f);
    state.walkPhase+=state.walkSpeed;
    q.motion.walkSpeed=state.walkSpeed;
    q.motion.walkPhase=state.walkPhase;
    q.motion.vertical=vertical;
    q.motion.grounded=grounded;
}
