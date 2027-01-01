// Request all draw stages before a hotbar change can expose a flat frame.
// Geometry still loads on demand from the active Bedrock resource stack.
void prepareRanged(BaseActorRenderContext& ctx,Actor const& actor,bool items3D) {
    static thread_local IClientInstance const* client{};
    static thread_local void const* level{};
    static thread_local ResourcePackStack const* stack{};
    static thread_local std::weak_ptr<models::Library const> ready;
    auto& packs=ctx.mClientInstance.getResourcePackManager();
    if (packs.mPendingRestack) return;
    auto* active=packs.mFullStack.get();
    if (client!=&ctx.mClientInstance || level!=actor.mLevel || stack!=active) {
        models::Library native;
        for (auto const& frame:attachable::rangedFrames)
            native[std::string{frame.texture}].emplace_back().texture=frame.texture;
        for (auto path:{"textures/items/fishing_rod_uncast","textures/items/fishing_rod_cast","textures/entity/spyglass"})
            native[path].emplace_back().texture=path;
        for (auto const& layer:armor::layers)
            native[std::string{layer.texture}].emplace_back().texture=layer.texture;
        if (!models::requestTextures(ctx,native)) return;
        // A map can be the first arm to freeze. Request the small overlay
        // textures on world entry and when the resource stack changes.
        if (auto overlays=effects::art.load(); overlays && !models::requestTextures(ctx,*overlays)) return;
        client=&ctx.mClientInstance;
        level=actor.mLevel;
        stack=active;
        ready.reset();
    }
    if (!items3D) return;
    auto bank=meshes.load();
    if (!bank || ready.lock()==bank) return;
    for (auto const& frame:attachable::rangedFrames)
        if (auto it=bank->find(frame.key);it!=bank->end()) models::requestTextures(ctx,it->second);
    ready=bank;
}

struct RangedAttachment {
    models::Model const* model{};
    models::Model const* fallback{};
};

RangedAttachment rangedAttachment(BaseActorRenderContext& ctx,LocalPlayer& player,ItemStack const& item,
                                  models::Library const* bank,int remaining,bool meshStarted,std::string_view loaded,
                                  bool finalPull,int retainedPull=-2) {
    bool crossbow=item.getTypeName()=="minecraft:crossbow";
    auto const& held=player.getCarriedItem();
    auto const& current=!held.isNull() && held.getId()==item.getId() ? held : item;
    int elapsed=-1,quick=0;
    if (remaining>0) {
        auto const& use=*player.mItemInUse;
        if (use.mSlot->mContainerId!=ContainerID::Offhand && !use.mItem->isNull() &&
            use.mItem->getId()==item.getId()) {
            elapsed=use.getUsedDuration(player.getEntityContext());
            if (crossbow) quick=EnchantUtils::getEnchantLevel(Enchant::Type::QuickCharge,current);
        }
    }
    if (crossbow && finalPull && remaining==0) elapsed=25;
    if (!crossbow && retainedPull>=-1) elapsed=retainedPull;
    auto const& frame=attachable::rangedFrames[attachable::rangedFrame(crossbow,elapsed,quick,loaded,meshStarted)];
    auto native=attachable::nativeModel(ctx.mClientInstance,frame.texture);
    if (bank) {
        auto it=bank->find(frame.key);
        if (it!=bank->end()) return {&it->second,native};
    }
    return {native,{}};
}

// Render a replacement only inside the owning first-person pass. A native
// item can be submitted more than once for glint or a nested model render.
models::Model const* localAttachment(BaseActorRenderContext& ctx,ItemStack const& item,models::Library const* bank) {
    if (item.isNull()) return nullptr;
    auto id=item.getTypeName();
    if (third::spear(id)) {
        if (bank) {
            auto it=bank->find(id);
            if (it!=bank->end()) return &it->second;
        }
    } else if (id=="minecraft:shield") {
        // Keep Bedrock's glint, dyed base and banner layers intact.
        auto* tags=item.mUserData.get();
        if (item.isEnchanted() || (tags && (tags->mTags.contains("Base") ||
            tags->mTags.contains("Patterns") || tags->mTags.contains("BlockEntityTag")))) return nullptr;
    } else if (id!="minecraft:trident" || EnchantUtils::hasEnchant(Enchant::Type::Riptide,item)) {
        return nullptr;
    }
    return attachable::nativeModel(ctx.mClientInstance,id);
}

// The support arrow precedes the bow's mesh cue. All pulling models
// supply their own arrow. Keep the stock draw intact if a model failed.
bool drawHandArrow(Pass const& pass) {
    return pass.attachmentDrawn && pass.useTicks>0 && !pass.special.meshStarted &&
        pass.special.action==SpecialPlayback::Action::Bow;
}

void maskOffhand(Pass& pass) {
    if (!pass.renderer || !pass.offAttachmentDrawn || pass.handoff || !(pass.offBank || pass.flatOff)) return;
    auto& cached=*(*pass.renderer->mHandAnimationState)[HandSlot::Offhand].mItem;
    pass.offCache.mask(cached,pass.offAttachment,pass.player->getOffhandSlot());
}

glm::mat4 const& bowSocket() {
    static auto const socket=glm::translate(inspection::socket(false),glm::vec3{.50f,-.45f,0.f});
    return socket;
}

bool drawAttachment(Pass& pass,bool left) {
    if (left ? pass.offAttachmentNative : pass.rangedNative) return false;
    auto item=left ? pass.offAttachment : pass.attachment;
    auto model=left ? pass.offAttachmentModel : pass.attachmentModel;
    auto& drawn=left ? pass.offAttachmentDrawn : pass.attachmentDrawn;
    if (!item || !pass.useArmFrame || !model || !pass.context || !pass.view ||
        pass.view->stack->empty() || pass.stack.stack->empty()) return false;
    if (drawn || (left ? pass.hideOff : pass.hideMain || (pass.special.hideItem && !pass.special.left)))
        return true;
    auto camera=pass.armCamera();
    if (left && pass.offBank) {
        // Offhand profiles already include the item transform. Resolve the
        // same active variant, tint and use stage as a standalone item pass.
        auto id=item->getTypeName();
        if (id=="minecraft:lodestone_compass") id="minecraft:compass";
        auto const& bank=pass.offBank->left;
        auto entry=bank.find(id);
        if (entry==bank.end() || &entry->second!=model) return false;
        drawn=drawDisplay(*pass.context,*pass.player,*item,bank,entry,id,false,pass.offUseTicks,
                          camera*pass.offModel,pass.offCompleted);
        if (!drawn) pass.offAttachmentNative=true;
        else maskOffhand(pass);
        return drawn;
    }
    auto motion=left ? wristMatrix(pass.other,true)*pass.offTravel : wristMatrix(pass.motion)*pass.itemTravel;
    auto local=inspection::socket(left);
    auto const id=item->getTypeName();
    if (!left && id=="minecraft:bow" && pass.attachmentFallback) {
        // Seat the narrow archery grip inside the palm at every draw stage.
        local=bowSocket();
    }
    if (id=="minecraft:shield")
        local=attachable::shield(left,pass.companion,SpecialRoute::guardWeight(pass.special,left));
    else if (id=="minecraft:trident")
        local=attachable::first(attachable::Kind::Trident,false,pass.special.action==SpecialPlayback::Action::Aim);
    auto scope=pass.stack.push(false);
    *pass.stack.getTop()._m=camera*motion*local;
    // Replacing the native surface also replaces its enchantment pass.
    // Decorated shields and Riptide stay with the native renderer above.
    bool enchanted=((!left && pass.heldWorld) || attachable::ranged(id) || attachable::handheld(id) ||
                    third::spear(id) || id=="minecraft:trident" ||
                    (left && pass.flatOff) || editor::nativeWeapon(id,left)) && item->isEnchanted();
    drawn=models::draw(*pass.context,*model,pass.tick,0x385dc6,pass.player,enchanted);
    if (drawn) recordBreakPose(*pass.player,*item,!left,*model,*pass.stack.getTop()._m);
    if (drawn) drawItemLight(*pass.context,*pass.player,id,left,*pass.stack.getTop()._m);
    if (drawn && id=="minecraft:enchanting_table")
        heldBookGlyphs(*pass.context,*pass.player,model,left);
    if (!drawn && !left && pass.attachmentFallback)
        drawn=models::draw(*pass.context,*pass.attachmentFallback,pass.tick,0x385dc6,pass.player,enchanted);
    if (!drawn && ((left && pass.flatOff) || (!left && pass.heldWorld) || attachable::ranged(id) || editor::nativeWeapon(id,left)))
        (left ? pass.offAttachmentNative : pass.rangedNative)=true;
    if (left && drawn) maskOffhand(pass);
    return drawn;
}
