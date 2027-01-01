// Included in punchy::client, alongside the existing item hook.
static_assert(unsigned(ItemContextFlags::FirstPersonPass)==1 && unsigned(ItemContextFlags::WorldPass)==2 &&
              unsigned(ItemContextFlags::UIPass)==4 && unsigned(ItemContextFlags::InHand)==32 &&
              unsigned(ItemContextFlags::Glint)==64);

struct ThirdBanks { models::Library right, left; offhand::Profiles profiles, idleLeft; };
std::atomic<std::shared_ptr<ThirdBanks const>> thirdMeshes{};
struct LanternBanks { models::Library first; ThirdBanks third; offhand::LanternArms arms; };
std::atomic<std::shared_ptr<LanternBanks const>> lanternMeshes{};

// Start the six texture requests on the render thread before the first
// switch. Keep no texture handles across level or resource pack changes.
void prepareLanterns(BaseActorRenderContext& ctx,Actor const& actor) {
    static thread_local std::weak_ptr<LanternBanks const> requested;
    static thread_local void const* level{};
    if (level==actor.mLevel && !requested.expired()) return;
    if (auto bank=lanternMeshes.load(); bank && models::requestTextures(ctx,bank->first)) {
        requested=bank;
        level=actor.mLevel;
    }
}

// Better Lanterns has its own four matching tables. Never make loading
// this set conditional on the general item replacement pack.
void loadLanterns(ll::mod::NativeMod& mod) {
    auto dir = mod.getConfigDir();
    try {
        if (!std::filesystem::exists(dir/"lanterns.bin")) return;
        auto set = std::make_shared<LanternBanks>();
        set->first = models::read(dir/"lanterns.bin");
        auto& pair = set->third;
        pair.right = models::read(dir/"lanterns_third_right.bin");
        pair.left = models::read(dir/"lanterns_third_left.bin");
        pair.profiles = offhand::read(dir/"lanterns_offhand.bin",pair.left,&set->arms);
        if (set->first.size()!=10 || pair.left.size()!=10 ||
            pair.right.size()!=10 || pair.profiles.size()!=10)
            throw std::runtime_error("Incomplete lantern set");
        for (auto const& [key, model] : set->first) {
            if (!third::lantern(key) || !pair.right.contains(key) || !pair.left.contains(key) ||
                !pair.profiles.contains(key)) throw std::runtime_error("Mismatched lantern model");
        }
        lanternMeshes.store(std::move(set));
        mod.getLogger().info("Loaded 10 lanterns for both hands");
    } catch (std::exception const& e) {
        mod.getLogger().warn("Lantern models unavailable. {}",e.what());
    }
}

std::shared_ptr<models::Library const> firstBank(std::string_view id,bool items3D) {
    if (third::lantern(id)) if (auto bank=lanternMeshes.load()) return {bank,&bank->first};
    return items3D ? meshes.load() : nullptr;
}
std::shared_ptr<ThirdBanks const> thirdBank(std::string_view id,bool items3D) {
    if (third::lantern(id)) if (auto bank=lanternMeshes.load()) return {bank,&bank->third};
    return items3D ? thirdMeshes.load() : nullptr;
}

// Called by a local stock-rig body pass after its view and foreign-mode
// guards. Bit 0 is the main hand and bit 1 the offhand. No calls back
// into the querying DLL. Rendering still validates the actual actor and socket.
extern "C" __declspec(dllexport) std::uint32_t Punchy_ThirdItemMaskV1(
    char const* main, char const* off, std::uint32_t usingMask) noexcept {
    if (!enabled || !main || !off || usingMask>2) return 0;
    auto cfg=settings::read();
    if (!cfg || !cfg->enableMod) return 0;
    try {
        auto handles=[&](std::string_view id,std::string_view opposite,unsigned bit) {
            if (id.empty() || id=="minecraft:air") return false;
            auto banks=thirdBank(id,cfg->items3D);
            if (!banks || cfg->blockedHand(id,opposite) || items::lookup(id)) return false;
            if (id=="minecraft:bow" || id=="minecraft:crossbow")
                return cfg->items3D && third::bow::complete(*banks,id=="minecraft:crossbow");
            if (!third::supportsItem(id,(usingMask&bit)!=0)) return false;
            if (id=="minecraft:lodestone_compass") id="minecraft:compass";
            auto const& bank=bit==1 ? banks->right : banks->left;
            return bank.find(id)!=bank.end();
        };
        return (handles(main,off,1)?1u:0u) | (handles(off,main,2)?2u:0u);
    } catch (...) { return 0; }
}

void loadThird(ll::mod::NativeMod& mod) {
    try {
        auto dir = mod.getConfigDir();
        auto right = dir / "held_third_right.bin";
        auto left = dir / "held_third_left.bin";
        if (!std::filesystem::exists(right) && !std::filesystem::exists(left)) return;
        auto data = std::make_shared<ThirdBanks>();
        data->right = models::read(right);
        data->left = models::read(left,models::matchesBank);
        if (data->right.empty() || data->right.size()!=data->left.size())
            throw std::runtime_error("Unpaired third-person item banks");
        for (auto const& [key, model] : data->right)
            if (!data->left.contains(key)) throw std::runtime_error("Unpaired third-person item model");
        mod.getLogger().info("Loaded {} paired third-person models", data->right.size());
        auto profiles = dir / "held_offhand.bin";
        if (std::filesystem::exists(profiles)) {
            try {
                data->profiles = offhand::read(profiles,data->left,nullptr,&data->idleLeft);
                mod.getLogger().info("Loaded {} first-person offhand profiles",data->profiles.size());
            } catch (std::exception const& e) {
                mod.getLogger().warn("Keeping native offhand. {}",e.what());
            }
        }
        thirdMeshes.store(std::move(data));
    } catch (std::exception const& e) {
        mod.getLogger().warn("Keeping native third-person items. {}",e.what());
    }
}

template<class Bones> bool dormantPlayerRig(Bones const& bones,bool remote) {
    return third::bow::dormantEpic(bones,
        [](auto const& b)->std::string_view {return b.mName->getString();},
        [](auto const& b)->glm::mat4 const& {return *b.mMatrix->_m;},
        remote && GetModuleHandleW(L"fABsEpicFight.dll")!=nullptr);
}

std::optional<glm::mat4> thirdFrame(Actor& actor, MatrixStack& stack, third::Hand hand, bool block,
                                    std::string_view id,Owner owner=Owner::Standalone) {
    auto const& frames = *stack.stack;
    if (frames.size()<2 || !actor.mAnimationComponent.get()) return {};
    // Read before pushing. The actor frame is the parent of the native item.
    auto const& root = *frames[frames.size()-2]._m;
    auto const& top = *stack.getTop()._m;
    std::optional<glm::mat4> frame;
    bool main = hand == third::Hand::Main;
    for (auto const& [index,bones] : *actor.mAnimationComponent.get()->mBoneOrientations) {
        // Epic can release the camera when its first-person arms are
        // disabled while still posing an active world player.
        if (bones.size()==75 && (!actor.isLocalPlayer() || owner==Owner::Idle) &&
            !dormantPlayerRig(bones,!actor.isLocalPlayer())) return {};
        if (bones.size()!=17 && bones.size()!=22 && bones.size()!=26) continue;
        BoneOrientation const *itemBone{}, *arm{}, *body{};
        bool duplicate=false;
        auto assign=[&](BoneOrientation const*& field,BoneOrientation const& bone) {
            if (field) duplicate=true;
            field=&bone;
        };
        for (auto const& b : bones) {
            auto const& name = b.mName->getString();
            if (main ? name=="rightItem" || name=="rightitem" : name=="leftItem" || name=="leftitem") assign(itemBone,b);
            else if (main ? name=="rightArm" || name=="rightarm" : name=="leftArm" || name=="leftarm") assign(arm,b);
            else if (name=="body") assign(body,b);
        }
        if (!arm || !body || !itemBone) continue;
        if (duplicate) return {};
        int parent = itemBone->mParentBoneIndex;
        if (parent!=-2 && parent!=arm-bones.data()) continue;
        int hierarchy = static_cast<int>(itemBone->mParentSkeletalHierarchyIndex);
        if (hierarchy!=-1 && hierarchy!=static_cast<int>(index)) continue;
        auto const& rest = arm->mDefaultTransform->mData[0].get();
        auto candidate = third::socketFrame(root,top,*itemBone->mMatrix->_m,hand,block,
            *arm->mMatrix->_m,*body->mMatrix->_m,{rest.x,rest.y,rest.z},bones.size(),id);
        // A hand animation may replace the item's local rotation. The
        // shoulder and wrist still define a socket on a recognised player rig.
        if (!candidate && parent==arm-bones.data())
            candidate=third::remoteSocket(root,*arm->mMatrix->_m,*body->mMatrix->_m,!main,
                                          {rest.x,rest.y,rest.z},unsigned(bones.size()));
        if (!candidate) continue;
        if (frame) return {};
        frame = candidate;
    }
    return frame;
}

bool drawDisplay(BaseActorRenderContext& ctx,Actor& actor,ItemStack const& item,
                 models::Library const& bank,models::Library::const_iterator model,
                 std::string_view id,bool main,int useTicks,glm::mat4 const& pose,bool completed=false,
                 bool world=false) {
    auto& stack = *ctx.mScreenContext.camera.worldMatrixStack;
    int tick = actor.mTickCount;
    models::VariantState state;
    state.aux = item.getAuxValue();
    if (id=="minecraft:axolotl_bucket") state.axolotlVariant = models::axolotlVariant(item);
    if ((id=="minecraft:compass" || id=="minecraft:recovery_compass" || id=="minecraft:fishing_rod") &&
        !actor.isPlayer()) return false;
    if (item.mItem && (id=="minecraft:compass" || id=="minecraft:recovery_compass"))
        state.compassFrame = item.mItem->getAnimationFrameFor(static_cast<Player*>(&actor),false,&item,true);
    if (item.mItem && id=="minecraft:fishing_rod")
        state.cast = item.mItem->getAnimationFrameFor(static_cast<Player*>(&actor),false,&item,true)==1;
    if (completed && !potions::drink(id,!main).empty()) {
        state.remaining=0;
        state.elapsed=id=="minecraft:honey_bottle" ? 40.f : 32.f;
    } else if (useTicks>0 && actor.isPlayer() &&
        (id=="minecraft:potion" || id=="minecraft:ominous_bottle" || id=="minecraft:honey_bottle")) {
        auto& player=static_cast<Player&>(actor);
        auto const& active=*player.mItemInUse;
        bool off=active.mSlot->mContainerId==ContainerID::Offhand;
        if (off!=main && !active.mItem->isNull() && active.mItem->getId()==item.getId() &&
            active.mItem->getAuxValue()==item.getAuxValue()) {
            state.remaining=useTicks;
            state.elapsed=active.getUsedDuration(player.getEntityContext())+ctx.mFrameAlpha;
        }
    }
    if (auto variant = models::variantKey(id,state,bank); !variant.empty()) {
        auto i = bank.find(variant);
        if (i!=bank.end()) model=i;
    }
    auto tint = (id=="minecraft:potion" || id=="minecraft:splash_potion" || id=="minecraft:lingering_potion")
                ? models::potionRgb(state.aux) : 0xffffffu;
    // Only opaque uncoloured batches can use the two-texture foil material.
    // Leave any other enchanted surface and all of its passes with Bedrock.
    bool enchanted=world && item.isEnchanted();
    if (enchanted && !third::opaque(model->second)) return false;
    auto scope = stack.push(false);
    auto frame=pose;
    *stack.getTop()._m=frame;
    if (world || !modelParts::draw(ctx,actor,model->first,!main,pose,tint,enchanted)) {
        if (!world && !main) {
            // Transfer and item passes can use a different bank from the
            // live offhand. Never apply the general profile to Better Lanterns.
            auto hands=current && current->offBank && &current->offBank->left==&bank
                ? current->offBank : thirdMeshes.load();
            if (hands && &hands->left==&bank) {
                auto it=hands->idleLeft.find(model->first);
                if (it!=hands->idleLeft.end()) {
                    frame=pose*it->second;
                    *stack.getTop()._m=frame;
                }
            }
        }
        if (!models::draw(ctx,model->second,tick,tint,&actor,enchanted,
                          models::creature::handFor(id,main,world))) return false;
    }
    if (!world) recordBreakPose(actor,item,main,model->second,frame);
    if (!world && !main) drawItemLight(ctx,actor,id,true,frame);
    if (enchanted || (world && actor.isPlayer() && third::toolAttachment(id)))
        third::bow::GlintScope::claim(&actor,&ctx,!main,item.getId(),item.getAuxValue());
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
    return true;
}

std::optional<third::mob::Display> mobFrame(Actor& actor,MatrixStack& stack,
                                             third::mob::Layout layout,bool block) {
    auto const& frames=*stack.stack;
    if (frames.size()<2 || !actor.mAnimationComponent.get()) return {};
    auto const& root=*frames[frames.size()-2]._m;
    auto const& top=*stack.getTop()._m;
    std::optional<third::mob::Display> found;
    for (auto const& [index,bones] : *actor.mAnimationComponent.get()->mBoneOrientations) {
        BoneOrientation const *arms[2]{}, *sockets[2]{}, *body{};
        bool duplicate=false;
        auto set=[&](BoneOrientation const*& field,BoneOrientation const& bone) {
            if (field) duplicate=true;
            field=&bone;
        };
        for (auto const& b : bones) {
            auto const& name=b.mName->getString();
            // Epic Fight drives a separate Tool joint on its forearm. Even a
            // coincident vanilla armour socket must not replace that item.
            if (name=="rightForearm" || name=="rightforearm" ||
                name=="leftForearm" || name=="leftforearm") return {};
            if (!layout.matches(bones.size())) continue;
            if (name=="rightItem" || name=="rightitem") set(sockets[0],b);
            else if (name=="leftItem" || name=="leftitem") set(sockets[1],b);
            else if (name=="rightArm" || name=="rightarm") set(arms[0],b);
            else if (name=="leftArm" || name=="leftarm") set(arms[1],b);
            else if (name=="body") set(body,b);
        }
        if (!body || !arms[0] || !arms[1] || !sockets[0] || bool(sockets[1])==layout.single) continue;
        if (duplicate) return {};
        auto childOf=[&](BoneOrientation const* child,BoneOrientation const* parent) {
            int p=child->mParentBoneIndex;
            int hierarchy=static_cast<int>(child->mParentSkeletalHierarchyIndex);
            return (p==-2 || p==parent-bones.data()) &&
                   (hierarchy==-1 || hierarchy==static_cast<int>(index));
        };
        for (unsigned side=0;side<2;++side) {
            auto arm=arms[side], item=sockets[side];
            if (!item || !childOf(item,arm) || !childOf(arm,body)) continue;
            auto const& rest=arm->mDefaultTransform->mData[0].get();
            auto candidate=third::mob::socket(layout.rig,side!=0,block,root,top,*item->mMatrix->_m,
                *arm->mMatrix->_m,*body->mMatrix->_m,{rest.x,rest.y,rest.z});
            if (!candidate) continue;
            if (found) return {};
            found=candidate;
        }
    }
    return found;
}

bool drawMob(BaseActorRenderContext& ctx,Actor& actor,ItemStack const& incoming,
             ThirdBanks const& banks,settings::Config const& cfg,bool main) {
    auto const& entity=actor.getTypeName();
    auto layout=third::mob::layout(entity);
    auto const& id=incoming.getTypeName();
    if (!third::mob::supports(layout.rig,id) || !banks.right.contains(id) ||
        actor.isBaby() || actor.getStatusFlag(ActorFlags::IsInUi) ||
        actor.getStatusFlag(ActorFlags::Usingitem) || actor.getStatusFlag(ActorFlags::Charging) ||
        actor.getStatusFlag(ActorFlags::Charged) || actor.getStatusFlag(ActorFlags::Eating) ||
        (entity=="minecraft:vindicator" && !actor.getStatusFlag(ActorFlags::Angry)) ||
        (entity=="minecraft:evocation_illager" && !actor.getStatusFlag(ActorFlags::Casting))) return false;
    // The hook's main flag identifies the equipment slot. The animation
    // matrix identifies which physical arm displays it.
    auto const& held=main ? actor.getCarriedItem() : actor.getOffhandSlot();
    if (!third::equipped(held,incoming) || held.isEnchanted()!=incoming.isEnchanted()) return false;
    auto const& other=main ? actor.getOffhandSlot() : actor.getCarriedItem();
    if (cfg.blockedHand(id,other.isNull() ? std::string{} : other.getTypeName()) || items::lookup(id)) return false;
    auto pose=mobFrame(actor,*ctx.mScreenContext.camera.worldMatrixStack,layout,held.mBlock!=nullptr);
    if (!pose) return false;
    auto const& bank=pose->left ? banks.left : banks.right;
    auto model=bank.find(id);
    return model!=bank.end() && drawDisplay(ctx,actor,held,bank,model,id,main,0,pose->pose,false,true);
}

std::optional<glm::mat4> replicatedGrip(glm::mat4 const& root,unsigned slot,Actor& actor,
                                        ItemStack const& held,bool left,float partial) {
    if (!actor.isPlayer() || actor.isLocalPlayer() || !actor.mAnimationComponent ||
        slot>=4 || !actor.hasRuntimeID() || !(partial>=0.f && partial<=1.f)) return {};
    auto* component=actor.mAnimationComponent->tryGetClient();
    if (!component) return {};
    LoadedModule moves(L"fABsPunchyMoves.dll");
    if (!moves) return {};
    auto query=moves.find<PunchyMovesRemoteItemFn>("PunchyMoves_RemoteItemV1");
    if (!query) return {};
    float delta[16]{};
    int hierarchy=-1;
    auto result=query(slot,std::uint64_t(actor.getRuntimeID().rawID),
        reinterpret_cast<std::uintptr_t>(&actor),actor.mTickCount,int(actor.getDimensionId()),
        component->mLastUpdateFrame,int(held.getId()),unsigned(left),partial,&hierarchy,delta);
    if (!result || (result&~511u) || hierarchy<0) return {};
    auto const& rigs=*component->mBoneOrientations;
    auto socket=[&](auto const& bones, int key, bool stock) -> std::optional<glm::mat4> {
        BoneOrientation const *arm{},*body{},*item{};
        for (auto const& bone:bones) {
            auto const& name=bone.mName->getString();
            bool wanted=left ? name=="leftArm" || name=="leftarm" : name=="rightArm" || name=="rightarm";
            bool node=stock && (left ? name=="leftItem" || name=="leftitem" : name=="rightItem" || name=="rightitem");
            if (!wanted && !node && name!="body") continue;
            auto& part=wanted?arm:node?item:body;
            if (part) return {};
            part=&bone;
        }
        if (!arm || !body) return {};
        if (stock) {
            if (!item) return {};
            int parent=item->mParentBoneIndex;
            int source=static_cast<int>(item->mParentSkeletalHierarchyIndex);
            if ((parent!=-2 && parent!=arm-bones.data()) || (source!=-1 && source!=key)) return {};
        }
        auto const& rest=arm->mDefaultTransform->mData[0].get();
        return third::remoteSocket(root,*arm->mMatrix->_m,*body->mMatrix->_m,left,
                                   {rest.x,rest.y,rest.z},unsigned(bones.size()));
    };
    for (auto const& [key,bones]:rigs) {
        if (int(key)!=hierarchy || bones.size()!=(result&255u)) continue;
        std::optional<glm::mat4> pose;
        // Epic's player controller is local-only. Older Moves builds can
        // return its cached rig after the visible remote avatar was posed.
        // Use a unique validated stock arm, preserving the held-item delta.
        if (bones.size()==75) {
            for (auto const& [index,other]:rigs) {
                if (other.size()!=17 && other.size()!=22 && other.size()!=26) continue;
                if (auto visible=socket(other,int(index),true)) {
                    if (pose) return {};
                    pose=visible;
                }
            }
        }
        if (!pose) pose=socket(bones,hierarchy,false);
        if (pose && (result&256u) && !third::lantern(held.getTypeName()) &&
            !third::applyDelta(*pose,delta,left,held.getTypeName()=="minecraft:fishing_rod")) return {};
        return pose;
    }
    return {};
}


void applyMovesItem(glm::mat4& pose,unsigned slot,Actor& actor,ItemStack const& held,
                    bool left,float partial) {
    LoadedModule moves(L"fABsPunchyMoves.dll");
    if (!moves)return;
    auto query=moves.find<PunchyMovesItemFn>("PunchyMoves_ItemV1");
    third::applyItem(pose,query,slot,std::uint64_t(actor.getRuntimeID().rawID),actor.mTickCount,
                     int(actor.getDimensionId()),int(held.getId()),left,partial,
                     held.getTypeName()=="minecraft:fishing_rod");
}

bool drawThird(BaseActorRenderContext& ctx, Actor& actor, ItemStack const& item,
               ItemContextFlags flags, bool main, bool outer) {
    auto& screen = ctx.mScreenContext;
    auto glint=unsigned(flags)&unsigned(ItemContextFlags::Glint);
    if (!enabled || current || !third::worldPass(unsigned(flags)&~unsigned(ItemContextFlags::Glint),
                                                 third::first,third::ui,!outer) ||
        !third::worldScreen(screen) || ctx.mIsRenderingOnMap || item.isNull() ||
        actor.getStatusFlag(ActorFlags::IsInUi)) return false;
    auto cfg = settings::read();
    if (!cfg->enableMod) return false;
    if (actor.mRemoved || !actor.hasRuntimeID() || !actor.isAlive() ||
        actor.isInvisible() || actor.isSleeping() || actor.isSpectator()) return false;
    auto* viewer = ctx.mClientInstance.getLocalPlayer();
    if (!viewer || viewer->mRemoved || !viewer->mLevel || viewer->mLevel!=actor.mLevel ||
        viewer->getDimensionId() != actor.getDimensionId()) return false;
    auto slot = unsigned(screen.subClientId);
    if (slot >= slots.size()) return false;
    // TaCZ puts the support hand at the sights. Stow its rocket in both
    // display modes until the gun is put away, leaving the inventory intact.
    if (!main && actor.isPlayer() && third::holsterRocket(actor.getCarriedItem().getTypeName(),item.getTypeName()) &&
        third::equipped(actor.getOffhandSlot(),item)) return true;
    auto banks = thirdBank(item.getTypeName(),cfg->items3D);
    if (!banks) return false;
    // Only a successful replacement owns a later vanilla pass. Reject stale
    // charge changes, mismatched slots and different draws of the same actor.
    bool ranged=attachable::ranged(item.getTypeName());
    if (glint || ranged || item.isEnchanted() || third::toolAttachment(item.getTypeName())) {
        auto const& actual=main ? actor.getCarriedItem() : actor.getOffhandSlot();
        if (!third::equipped(actual,item) || actual.isEnchanted()!=item.isEnchanted()) return false;
        int charge=item.getTypeName()=="minecraft:crossbow" ? third::bow::chargedFrame(actual,item) : 0;
        if (charge>=0 && third::bow::GlintScope::claimed(&actor,&ctx,!main,item.getId(),item.getAuxValue(),charge))
            return true;
        if (glint || ranged) return false;
    }
    if (!actor.isPlayer()) return drawMob(ctx,actor,item,*banks,*cfg,main);
    if (static_cast<Player&>(actor).isSimulated()) return false;
    auto const& held = actor.getCarriedItem();
    auto const& other = actor.getOffhandSlot();
    auto const& actual=main ? held : other;
    if (!third::equipped(actual,item) || actual.isEnchanted()!=item.isEnchanted()) return false;
    auto hand=main ? third::Hand::Main : third::Hand::Off;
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
    auto& player=static_cast<Player&>(actor);
    int useTicks=player.getItemUseDuration();
    if (useTicks>0) useTicks=third::handUse(main,player.mItemInUse->mSlot->mContainerId==ContainerID::Offhand,useTicks);
    if (!third::allowed(cfg->enableMod,cfg->items3D || third::lantern(originalId),owner,blocked,
                        bool(items::lookup(originalId)),originalId,useTicks>0)) return false;
    auto& stack = *screen.camera.worldMatrixStack;
    std::optional<glm::mat4> pose;
    if (&actor!=viewer && stack.stack->size()>=2) {
        auto const& frames=*stack.stack;
        pose=replicatedGrip(*frames[frames.size()-2]._m,slot,actor,actual,!main,ctx.mFrameAlpha);
    }
    if (!pose) pose=thirdFrame(actor,stack,hand,item.mBlock!=nullptr,id,owner);
    if (!pose) return false;
    if (third::lantern(id) && stack.stack->size()>=2) {
        auto const& frames=*stack.stack;
        *pose=third::hangingLantern(*pose,*frames[frames.size()-2]._m,!main,!cfg->disableNativeItemPhysics);
    } else if (&actor==viewer) applyMovesItem(*pose,slot,actor,actual,!main,ctx.mFrameAlpha);
    return drawDisplay(ctx,actor,actual,bank,model,id,main,useTicks,*pose,false,true);
}
