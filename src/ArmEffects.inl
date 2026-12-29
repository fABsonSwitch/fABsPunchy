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

ArmEffects::Input observe(LocalPlayer& actor,ItemStack const& main,ItemStack const& other) {
    ArmEffects::Input q;
    q.skin=skinType(actor);
    if (q.skin==ArmEffects::Skin::Unsupported) return q;
    q.cold[0]=!main.isNull() && ArmEffects::icy(main.getTypeName());
    q.cold[1]=!other.isNull() && ArmEffects::icy(other.getTypeName());
    q.wet=actor.isInWater() || actor.isImmersedInWater();
    if (actor.mDestroyingBlock) {
        auto const& hit=actor.mClient.getLatestHitResult();
        if (hit.mType==HitResultType::Tile)
            q.mud=ArmEffects::muddy(actor.getDimensionBlockSource().getBlock(hit.mBlock).getTypeName());
    }
    if (auto frozen=actor.getEntityContext().tryGetComponent<::FreezingComponent>())
        q.freeze=frozen->mFreezingEffectStrength;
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

void drawFlames(Pass& pass,clips::ItemBonePose const& sleeve,float brace) {
    auto& fire=pass.flame;
    auto* ctx=std::exchange(fire.context,nullptr);
    if (!ctx || pass.stack.stack->empty()) return;
    auto const player=*pass.stack.getTop()._m;
    for (bool left:{false,true}) {
        if (!fire.visible(left,brace)) continue;
        auto scope=pass.stack.push(false);
        *pass.stack.getTop()._m=flames::shoulder(player,left,sleeve.turn,sleeve.shift,sleeve.scale);
        models::draw(*ctx,flames::model(),pass.tick,0xffffff,pass.player);
    }
}
} // namespace effects
