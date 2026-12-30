// Included after Pass in punchy::client. Only skin dimensions cross
// the simulation/render boundary. The original player draw is unchanged.
namespace effects {
std::array<ArmEffects,4> states{};
std::atomic<std::shared_ptr<models::Library const>> art{};

ArmEffects::Skin skinType(LocalPlayer& actor) {
    using Skin=ArmEffects::Skin;
    if (actor.mSkin && actor.mSkin->mSkinImpl) {
        auto const& skin=actor.mSkin->mSkinImpl->mObject;
        auto const& name=skin.mDefaultGeometryName.get();
        if (name=="geometry.humanoid.customSlim") return Skin::Slim;
        else if (name=="geometry.humanoid.custom" || name=="geometry.humanoid") {
            auto height=skin.mSkinImage->mHeight;
            return height && height<=32 ? Skin::Legacy : Skin::Wide;
        }
    }
    return Skin::Unsupported;
}

// Local simulation can own the freeze component. Client replicas may
// receive only the synchronized strength. Never add the two or infer
// freezing from a biome, powder snow contact or the item in hand.
float freezeStrength(LocalPlayer& actor) {
    auto& context=actor.getEntityContext();
    if (auto frozen=context.tryGetComponent<::FreezingComponent>()) {
        float strength=frozen->mFreezingEffectStrength;
        if (std::isfinite(strength) && strength>0) return std::min(strength,1.f);
    }
    auto data=context.tryGetComponent<::SynchedActorDataComponent>();
    if (!data) return 0;
    auto const& items=*data->mData->mItemsArray;
    constexpr auto id=static_cast<unsigned short>(::ActorDataIDs::FreezingEffectStrength);
    if (id>=items.size() || !items[id] || items[id]->getId()!=id) return 0;
    auto strength=items[id]->getData<float>();
    return strength && std::isfinite(*strength) ? std::clamp(*strength,0.f,1.f) : 0.f;
}

ArmEffects::Input observe(LocalPlayer& actor,ItemStack const& main,ItemStack const& other) {
    ArmEffects::Input q;
    q.skin=skinType(actor);
    if (q.skin==ArmEffects::Skin::Unsupported) return q;
    q.cold[0]=!main.isNull() && ArmEffects::icy(main.getTypeName());
    q.cold[1]=!other.isNull() && ArmEffects::icy(other.getTypeName());
    q.wet=actor.isInWater() || actor.isImmersedInWater();
    if (actor.mDestroyingBlock) {
        // MiningActionTracker identifies the block being destroyed. The
        // next cursor hit may already point to an unrelated neighbour.
        auto muddy=[&](::BlockPos const& pos) {
            return ArmEffects::muddy(actor.getDimensionBlockSource().getBlock(pos).getTypeName());
        };
        if (actor.mGameMode) q.mud=muddy(actor.mGameMode->getDestroyBlockPos());
        else {
            auto const& hit=actor.mClient.getLatestHitResult();
            if (hit.mType==HitResultType::Tile) q.mud=muddy(hit.mBlock);
        }
    }
    q.freeze=freezeStrength(actor);
    return q;
}

void load(ll::mod::NativeMod& mod) {
    try {
        auto path=mod.getConfigDir()/"arm_effects.bin";
        if (!std::filesystem::exists(path)) return;
        auto data=std::make_shared<models::Library>(models::read(path));
        if (data->size()!=48) throw std::runtime_error("Incomplete arm effect cache");
        for (auto const& [key,batches]:*data)
            if (batches.size()!=1 || batches.front().flags>models::Batch::Blend ||
                batches.front().quads.size()>1536)
                throw std::runtime_error("Invalid arm effect layer");
        art.store(std::move(data));
    } catch (std::exception const& e) {
        mod.getLogger().warn("Skipping optional arm overlays. {}",e.what());
    }
}

void prepare(Pass& pass,BaseActorRenderContext& ctx,ArmEffects::Pose p,
             glm::mat4& offArm,bool blockOff) {
    if (!pass.useArmFrame || !pass.show || pass.authored || pass.binding ||
        p.skin==ArmEffects::Skin::Unsupported) return;
    if (blockOff) p.hands[1]={};
    if (p.hands[0].visible() || p.hands[1].visible()) {
        pass.effects=p;
        pass.effectContext=&ctx;
    }
    if (!(p.freeze>0)) return;
    // Apply identical camera-space shake to sleeve, item and any prop.
    // Do not write the camera, simulation or another provider's matrices.
    auto shake=p.shake();
    auto right=wristMatrix(pass.motion);
    auto left=wristMatrix(pass.other,true);
    auto r=glm::inverse(right)*shake*right;
    auto l=glm::inverse(left)*shake*left;
    pass.travel=r*pass.travel;
    pass.itemTravel=r*pass.itemTravel;
    if (!blockOff) {
        offArm=l*offArm;
        pass.offTravel=l*pass.offTravel;
    }
    if (pass.prop) pass.propPose=shake*pass.propPose;
    if (pass.transfer) pass.transferPose=shake*pass.transferPose;
}

void draw(Pass& pass,glm::mat4 const& motion) {
    auto* ctx=std::exchange(pass.effectContext,nullptr);
    if (!ctx || pass.stack.stack->empty()) return;
    auto data=art.load();
    if (!data) return;
    for (bool left:{false,true}) {
        auto const& hand=pass.effects.hands[left];
        if (!hand.visible() || (left && pass.brace<.999f)) continue;
        auto scope=pass.stack.push(false);
        *pass.stack.getTop()._m=pass.cameraFrame*motion*ArmEffects::frame(left,pass.sleeve.turn,pass.sleeve.shift,pass.sleeve.scale);
        char prefix[]{pass.effects.skin==ArmEffects::Skin::Slim?'s':'w',left?'l':'r',0};
        auto render=[&](std::string const& id,float alpha) {
            if (!(alpha>.001f)) return;
            auto layer=data->find(prefix+id);
            if (layer==data->end()) return;
            models::drawOverlay(*ctx,layer->second,pass.tick,alpha);
        };
        if (hand.burn>.001f) render(pass.effects.skin==ArmEffects::Skin::Legacy?"legacy":"burn",hand.burn);
        if (hand.frost) render("freeze"+std::to_string(hand.frost),hand.alpha);
        if (hand.mud) render("mud"+std::to_string(hand.mud),1.f);
    }
}

Pass::Armor armorLayer(LocalPlayer& actor,BaseActorRenderContext& ctx,settings::Config const& cfg,
                       Owner owner,bool main,bool off) {
    if (!cfg.renderArmorArmsFP || !cfg.enableMod || !cfg.showArms || (!main && !off) ||
        (owner!=Owner::Standalone && owner!=Owner::Build && owner!=Owner::Idle)) return {};
    auto const& chest=actor.getArmor(SharedTypes::Legacy::ArmorSlot::Torso);
    if (chest.isNull()) return {};
    auto material=armor::material(chest.getTypeName());
    if (material==armor::Material::None) return {};
    auto skin=skinType(actor);
    if (skin==ArmEffects::Skin::Unsupported) return {};
    std::optional<uint32_t> rgb;
    if (material==armor::Material::Leather && chest.mUserData) {
        auto const& tags=chest.mUserData->mTags;
        auto dye=tags.find("customColor");
        if (dye!=tags.end())
            if (auto v=std::get_if<::IntTag>(&dye->second.mTagStorage)) rgb=uint32_t(v->data);
    }
    return {{&ctx,main,off},material,armor::tint(material,rgb),skin==ArmEffects::Skin::Slim,
            chest.isEnchanted(),armor::readTrim(material,chest.mUserData.get())};
}

// The player submission sets the final pose, including authored inspections
// and the native map parent. Consume both layers once on that same draw.
void drawSleeves(Pass& pass,clips::ItemBonePose const& sleeve,float brace) {
    auto& plate=pass.plate;
    auto* armorCtx=std::exchange(plate.hands.context,nullptr);
    auto& fire=pass.flame;
    auto* ctx=std::exchange(fire.context,nullptr);
    if ((!ctx && !armorCtx) || pass.stack.stack->empty()) return;
    auto const player=*pass.stack.getTop()._m;
    for (bool left:{false,true}) {
        bool armorVisible=armorCtx && plate.hands.visible(left,brace);
        bool burning=ctx && fire.visible(left,brace);
        if (!armorVisible && !burning) continue;
        auto scope=pass.stack.push(false);
        *pass.stack.getTop()._m=flames::shoulder(player,left,sleeve.turn,sleeve.shift,sleeve.scale);
        if (armorVisible && models::draw(*armorCtx,armor::model(plate.material,left,plate.slim),
                                         pass.tick,plate.tint,pass.player,plate.glint) && plate.trim) {
            auto const& inlay=armor::sleeveTrim(armorCtx->mClientInstance,plate.material,left,plate.slim,
                                               plate.trim,pass.tick);
            if (!inlay.empty()) models::draw(*armorCtx,inlay,pass.tick,0xffffffu,pass.player);
        }
        if (burning && models::draw(*ctx,flames::model(),pass.tick,0xffffff,pass.player))
            flameOverlay::submitted(pass.player,ctx->mScreenContext);
    }
}

void drawMap(Pass& pass,float height) {
    if (pass.stack.stack->empty()) return;
    // The native model parent already carries the player's camera and bob.
    // Anchor both overlay renderers to that parent instead of moving the map.
    static auto const unbind=glm::inverse(armFrame());
    pass.cameraFrame=*pass.stack.getTop()._m*maps::mainArm(height)*unbind;
    if (pass.effectContext) draw(pass,glm::mat4{1});
    if (pass.flame.context || pass.plate.hands.context) {
        auto scope=pass.stack.push(false);
        *pass.stack.getTop()._m=pass.cameraFrame*armModelFrame();
        drawSleeves(pass,{},0);
    }
}
} // namespace effects
