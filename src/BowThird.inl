// Called only for the world attachable. Leave the ordinary held-item
// routes reserved for bows so this is the only replacement submission.
std::optional<glm::mat4> bowArm(Actor& actor,glm::mat4 const& root,bool left,
                                third::mob::Layout layout,Owner owner) {
    if(!actor.mAnimationComponent.get()) return {};
    std::optional<glm::mat4> result;
    for (auto const& [index,bones]:*actor.mAnimationComponent.get()->mBoneOrientations) {
        if (bones.size()==75 && actor.isPlayer() && (!actor.isLocalPlayer() || owner==Owner::Idle)) {
            if (!dormantPlayerRig(bones,!actor.isLocalPlayer())) return {};
            continue;
        }
        if (third::bow::cachedEpic(owner,bones,[](auto const& b)->std::string_view {
            return b.mName->getString();
        }))continue;
        BoneOrientation const *body{}, *arm{}, *item{};
        for(auto const& b:bones) {
            auto const& name=b.mName->getString();
            if(name=="rightForearm" || name=="rightforearm" ||
               name=="leftForearm" || name=="leftforearm")return {};
            BoneOrientation const** field{};
            if (name=="body")field=&body;
            else if (left ? name=="leftArm" || name=="leftarm" : name=="rightArm" || name=="rightarm")field=&arm;
            else if (left ? name=="leftItem" || name=="leftitem" : name=="rightItem" || name=="rightitem")field=&item;
            if (field) {
                if (*field)return {};
                *field=&b;
            }
        }
        if(!arm || !body || !item)continue;
        auto childOf=[&](BoneOrientation const* child,BoneOrientation const* parent){
            int p=child->mParentBoneIndex;
            int hierarchy=static_cast<int>(child->mParentSkeletalHierarchyIndex);
            return (p==-2 || p==parent-bones.data()) &&
                   (hierarchy==-1 || hierarchy==static_cast<int>(index));
        };
        if(!childOf(item,arm) || (!actor.isPlayer() && !childOf(arm,body)))continue;
        auto const& rest=arm->mDefaultTransform->mData[0].get();
        auto pose=third::bow::pose(actor.isPlayer(),layout,bones.size(),left,root,
            *body->mMatrix->_m,*arm->mMatrix->_m,*item->mMatrix->_m,{rest.x,rest.y,rest.z});
        if(!pose)continue;
        if(result)return {};
        result=pose;
    }
    return result;
}

bool drawWorldAttachable(ItemStack const& item,AttachableSlotIndex slot,RenderParams& params,Actor& actor) {
    if (!enabled || current || third::first || third::ui || third::item ||
        (slot!=AttachableSlotIndex::CarriedItem && slot!=AttachableSlotIndex::OffhandItem) ||
        item.isNull() || !item.mItem)return false;
    auto const& id=item.getTypeName();
    bool tool=third::toolAttachment(id) && actor.isPlayer();
    if(!tool && !attachable::ranged(id))return false;
    bool crossbow=id=="minecraft:crossbow";
    auto* data=params.mActorRenderData;
    auto* context=params.mBaseActorRenderContext;
    // Stock world attachables can supply an actor directly without
    // an ActorRenderData record. Require a matching owner in either path.
    if (!context || (data ? (data->mActor!=&actor || data->mIsInUI) : params.mActor!=&actor) ||
        (params.mActor && params.mActor!=&actor) || context->mIsRenderingOnMap ||
        params.mShadowContext==ShadowContext::ShadowOnly ||
        params.mShadowContext==ShadowContext::PlayerShadowMapOnly ||
        actor.mRemoved || !actor.hasRuntimeID() || !actor.isAlive() || actor.isInvisible() ||
        actor.isSleeping() || actor.isSpectator() || actor.isBaby() || actor.getStatusFlag(ActorFlags::IsInUi))return false;
    auto cfg=settings::read();
    auto banks=thirdMeshes.load();
    if(!cfg->enableMod || !cfg->items3D || !banks || (!tool && !third::bow::complete(*banks,crossbow)))return false;
    auto& ctx=*context;
    auto& screen=ctx.mScreenContext;
    auto client=unsigned(screen.subClientId);
    auto* viewer=ctx.mClientInstance.getLocalPlayer();
    if(client>=slots.size() || !third::worldScreen(screen) || !viewer || viewer->mRemoved || !viewer->mLevel ||
       viewer->mLevel!=actor.mLevel || viewer->getDimensionId()!=actor.getDimensionId() ||
       (actor.isLocalPlayer() && &actor!=viewer))return false;
    bool left=slot==AttachableSlotIndex::OffhandItem;
    auto const& held=left?actor.getOffhandSlot():actor.getCarriedItem();
    auto const& other=left?actor.getCarriedItem():actor.getOffhandSlot();
    if(!third::equipped(held,item) || held.isEnchanted()!=item.isEnchanted())return false;
    int charged=crossbow?third::bow::chargedFrame(held,item):0;
    if(charged<0)return false;
    bool enchanted=held.isEnchanted();
    if (third::bow::GlintScope::claimed(&actor,context,left,item.getId(),item.getAuxValue(),charged))return true;
    if (data && data->glint)return false;
    auto owner=&actor==viewer?viewFor(client,std::uint64_t(actor.getRuntimeID().rawID),actor.mTickCount).owner:
                              Owner::Standalone;
    auto opposite=other.isNull()?std::string{}:other.getTypeName();
    if(!third::bow::enabled(owner,cfg->blockedHand(id,opposite),bool(items::lookup(id))))return false;
    // A pack may submit a tool as both a player attachable and a held item.
    // Whichever path draws first owns just that hand for this render pass.
    if(tool && !third::bow::GlintScope::accepts(&actor,context))return false;
    int frame=charged?charged:-1;
    if(tool)frame=0;
    third::mob::Layout layout;
    if(actor.isPlayer()) {
        auto& player=static_cast<Player&>(actor);
        if(player.isSimulated())return false;
        if(frame<0 && &actor==viewer && !left && player.getItemUseDuration()>0) {
            auto const& use=*player.mItemInUse;
            if(use.mSlot->mContainerId==ContainerID::Inventory && !use.mItem->isNull() &&
               attachable::ranged(use.mItem->getTypeName()) && !liveRangedUse(*viewer,held,use))
                frame=crossbow?4:0;
        }
        if(frame<0 && player.getItemUseDuration()>0) {
            auto const& use=*player.mItemInUse;
            if((use.mSlot->mContainerId==ContainerID::Offhand)!=left) {
                // A shield or consumable in the opposite hand is not a draw.
                frame=crossbow?4:0;
            } else {
                if(!third::equipped(held,*use.mItem))return false;
                auto elapsed=use.getUsedDuration(actor.getEntityContext());
                if(elapsed<0)return false;
                frame=crossbow?attachable::rangedFrame(true,elapsed,
                    EnchantUtils::getEnchantLevel(Enchant::Type::QuickCharge,held),{},true):
                    third::bow::pull(elapsed,ctx.mFrameAlpha);
                if(frame<0)return false;
            }
        }
    } else {
        if(!actor.hasCategory(ActorCategory::Mob))return false;
        auto const& entity=actor.getTypeName();
        layout=third::mob::layout(entity);
        if(!layout.bones || (left && layout.single) ||
           (entity=="minecraft:vindicator" && !actor.getStatusFlag(ActorFlags::Angry)) ||
           (entity=="minecraft:evocation_illager" && !actor.getStatusFlag(ActorFlags::Casting)))return false;
    }
    bool emptyIcon=false;
    if(frame<0) {
        bool charging=actor.getStatusFlag(ActorFlags::Usingitem) || actor.getStatusFlag(ActorFlags::Charging);
        int atlasFrame=item.mItem->getAnimationFrameFor(static_cast<Mob*>(&actor),false,&held,true);
        emptyIcon=atlasFrame==0;
        frame=third::bow::replicated(atlasFrame,charging,opposite==id,crossbow);
    }
    auto& stack=*screen.camera.worldMatrixStack;
    if(stack.stack->empty())return false;
    // At renderAttachableNoChecks the actor transform already consumes
    // model pixels. The arm socket math expects an actor in block units.
    auto root=third::bow::root(*stack.getTop()._m);
    std::optional<glm::mat4> pose;
    if (&actor!=viewer && actor.isPlayer()) pose=replicatedGrip(root,client,actor,held,left,ctx.mFrameAlpha);
    if (!pose) pose=bowArm(actor,root,left,layout,owner);
    if(!pose)return false;
    // Bedrock can clear the use timer before syncing the loaded stack.
    // Only the viewing player's last live pull can bridge an empty icon.
    // A replicated projectile or a new stack always wins immediately.
    if (crossbow && &actor==viewer) {
        auto key=selection(*viewer,held);
        if (left) key.slot=-1;
        int net=rangedStackId(held);
        int remaining=viewer->getItemUseDuration();
        std::lock_guard lock(swingMutex);
        if (slots[client].worldLoads[left].worldPull(key,net,actor.mTickCount,remaining,frame,emptyIcon)) frame=7;
    }
    if(frame<0)return false;
    auto const& bank=left?banks->left:banks->right;
    if(tool) {
        auto model=bank.find(id);
        if(model==bank.end())return false;
        if (&actor==viewer) applyMovesItem(*pose,client,actor,held,left,ctx.mFrameAlpha);
        return drawDisplay(ctx,actor,held,bank,model,id,!left,0,*pose,false,true);
    }
    auto model=bank.find(attachable::rangedFrames[frame].key);
    if(model==bank.end())return false;
    if (&actor==viewer) applyMovesItem(*pose,client,actor,held,left,ctx.mFrameAlpha);
    auto scope=stack.push(false);
    *stack.getTop()._m=*pose;
    if (!models::draw(ctx,model->second,actor.mTickCount,0xffffffu,&actor,enchanted))return false;
    third::bow::GlintScope::claim(&actor,context,left,item.getId(),item.getAuxValue(),charged);
    return true;
}

LL_TYPE_INSTANCE_HOOK(WorldBow,ll::memory::HookPriority::Normal,DataDrivenModel,
    &DataDrivenModel::renderAttachableNoChecks,void,::ItemStack const& item,
    ::AttachableSlotIndex const& slot,::RenderParams& params,::Actor& actor) {
    if(slot==AttachableSlotIndex::OffhandItem && replacedRocket(&actor,item,true))return;
    if(!drawWorldAttachable(item,slot,params,actor))origin(item,slot,params,actor);
}
