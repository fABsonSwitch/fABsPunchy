// Included in punchy::client, alongside the existing item hook.
static_assert(unsigned(ItemContextFlags::FirstPersonPass)==1 && unsigned(ItemContextFlags::WorldPass)==2 &&
              unsigned(ItemContextFlags::UIPass)==4 && unsigned(ItemContextFlags::InHand)==32 &&
              unsigned(ItemContextFlags::Glint)==64);

struct ThirdBanks { models::Library right, left; };
std::atomic<std::shared_ptr<ThirdBanks const>> thirdMeshes{};

void loadThird(ll::mod::NativeMod& mod) {
    try {
        auto dir = mod.getConfigDir();
        auto right = dir / "held_third_right.bin";
        auto left = dir / "held_third_left.bin";
        if (!std::filesystem::exists(right) && !std::filesystem::exists(left)) return;
        auto data = std::make_shared<ThirdBanks>();
        data->right = models::read(right);
        data->left = models::read(left);
        if (data->right.empty() || data->right.size()!=data->left.size())
            throw std::runtime_error("Unpaired third-person item banks");
        for (auto const& [key, model] : data->right)
            if (!data->left.contains(key)) throw std::runtime_error("Unpaired third-person item model");
        mod.getLogger().info("Loaded {} paired third-person models", data->right.size());
        thirdMeshes.store(std::move(data));
    } catch (std::exception const& e) {
        mod.getLogger().warn("Keeping native third-person items. {}",e.what());
    }
}

std::optional<glm::mat4> thirdFrame(Actor& actor, MatrixStack& stack, third::Hand hand, bool block,
                                    std::string_view id) {
    auto const& frames = *stack.stack;
    if (frames.size()<2 || !actor.mAnimationComponent.get()) return {};
    // Read before pushing. The actor frame is the parent of the native item.
    auto const& root = *frames[frames.size()-2]._m;
    auto const& top = *stack.getTop()._m;
    std::optional<glm::mat4> frame;
    bool main = hand == third::Hand::Main;
    for (auto const& [index,bones] : *actor.mAnimationComponent.get()->mBoneOrientations) {
        if (bones.size()!=17 && bones.size()!=22 && bones.size()!=26) continue;
        BoneOrientation const *itemBone{}, *arm{}, *body{};
        for (auto const& b : bones) {
            auto const& name = b.mName->getString();
            if (main ? name=="rightItem" || name=="rightitem" : name=="leftItem" || name=="leftitem") itemBone=&b;
            else if (main ? name=="rightArm" || name=="rightarm" : name=="leftArm" || name=="leftarm") arm=&b;
            else if (name=="body") body=&b;
        }
        if (!arm || !body || !itemBone) continue;
        int parent = itemBone->mParentBoneIndex;
        if (parent!=-2 && parent!=arm-bones.data()) continue;
        int hierarchy = static_cast<int>(itemBone->mParentSkeletalHierarchyIndex);
        if (hierarchy!=-1 && hierarchy!=static_cast<int>(index)) continue;
        auto const& rest = arm->mDefaultTransform->mData[0].get();
        auto candidate = third::socketFrame(root,top,*itemBone->mMatrix->_m,hand,block,
            *arm->mMatrix->_m,*body->mMatrix->_m,{rest.x,rest.y,rest.z},bones.size(),id);
        if (!candidate) continue;
        if (frame) return {};
        frame = candidate;
    }
    return frame;
}

bool drawThird(BaseActorRenderContext& ctx, Actor& actor, ItemStack const& item,
               ItemContextFlags flags, bool main, bool outer) {
    auto& screen = ctx.mScreenContext;
    if (!enabled || current || !third::worldPass(unsigned(flags),third::first,third::ui,!outer) ||
        screen.isCapturingPanorama || ctx.mIsRenderingOnMap || item.isNull()) return false;
    auto cfg = settings::read();
    if (!cfg->enableMod || !cfg->items3D) return false;
    auto banks = thirdMeshes.load();
    if (!banks || actor.mRemoved || !actor.isPlayer() || !actor.hasRuntimeID() || !actor.isAlive() ||
        static_cast<Player&>(actor).isSimulated() ||
        actor.isInvisible() || actor.isSleeping() || actor.isSpectator()) return false;
    auto* viewer = ctx.mClientInstance.getLocalPlayer();
    if (!viewer || viewer->mRemoved || !viewer->mLevel || viewer->mLevel!=actor.mLevel ||
        viewer->getDimensionId() != actor.getDimensionId()) return false;
    auto slot = unsigned(screen.subClientId);
    if (slot >= slots.size()) return false;
    auto const& held = actor.getCarriedItem();
    auto const& other = actor.getOffhandSlot();
    auto matches = [&](ItemStack const& equipped) {
        return !equipped.isNull() && equipped.getId()==item.getId() &&
               equipped.getAuxValue()==item.getAuxValue();
    };
    auto hand = third::select(main,matches(held),matches(other));
    if (hand==third::Hand::None) return false;
    auto const& opposite = main ? other : held;
    auto originalId = item.getTypeName();
    std::string_view id = originalId;
    if (id=="minecraft:lodestone_compass") id="minecraft:compass";
    auto const& bank = main ? banks->right : banks->left;
    auto model = bank.find(id);
    if (model==bank.end()) return false;
    // Epic Fight's view handoff is local. A viewer entering combat cannot
    // take over another player's hand. The same socket guards apply to both.
    auto who = std::uint64_t(actor.getRuntimeID().rawID);
    int tick = actor.mTickCount;
    if (actor.isLocalPlayer() && &actor!=viewer) return false;
    auto owner = &actor==viewer ? viewFor(slot,who,tick).owner : Owner::Standalone;
    auto blocked = cfg->blockedHand(originalId,opposite.isNull() ? std::string{} : opposite.getTypeName());
    int useTicks = static_cast<Player&>(actor).getItemUseDuration();
    if (!third::allowed(cfg->enableMod,cfg->items3D,owner,blocked,
                        bool(items::lookup(originalId)),originalId,useTicks>0)) return false;
    auto& stack = *screen.camera.worldMatrixStack;
    auto pose = thirdFrame(actor,stack,hand,item.mBlock!=nullptr,id);
    if (!pose) return false;
    models::VariantState state;
    state.aux = item.getAuxValue();
    if (id=="minecraft:axolotl_bucket") state.axolotlVariant = models::axolotlVariant(item);
    if (item.mItem && (id=="minecraft:compass" || id=="minecraft:recovery_compass"))
        state.compassFrame = item.mItem->getAnimationFrameFor(static_cast<Player*>(&actor),false,&item,true);
    if (item.mItem && id=="minecraft:fishing_rod")
        state.cast = item.mItem->getAnimationFrameFor(static_cast<Player*>(&actor),false,&item,true)==1;
    if (main && useTicks > 0) state.remaining = useTicks;
    if (auto variant = models::variantKey(id,state); !variant.empty()) {
        auto i = bank.find(variant);
        if (i!=bank.end()) model=i;
    }
    auto tint = (id=="minecraft:potion" || id=="minecraft:splash_potion" || id=="minecraft:lingering_potion")
                ? models::potionRgb(state.aux) : 0xffffffu;
    auto scope = stack.push(false);
    *stack.getTop()._m = *pose;
    if (!models::draw(ctx,model->second,tick,tint,&actor)) return false;
    if (id=="minecraft:mace" && item.isEnchanted()) {
        auto layer=[&](char const* key) {
            auto entry=bank.find(key);
            if (entry!=bank.end()) models::draw(ctx,entry->second,tick,0xffffffu,&actor);
        };
        layer("minecraft:mace#mace_other_enchanted_3d");
        if (EnchantUtils::hasEnchant(Enchant::Type::Density,item))
            layer("minecraft:mace#mace_density_3d");
        if (EnchantUtils::hasEnchant(Enchant::Type::Breach,item))
            layer("minecraft:mace#mace_breach_3d");
        if (EnchantUtils::hasEnchant(Enchant::Type::WindBurst,item))
            layer("minecraft:mace#mace_wind_burst_3d");
    }
    // Successful draw owns this one native item call only.
    return true;
}
