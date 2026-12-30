// Include inside punchy::client, after selection(). This layer observes
// the client result. It never dispatches a second action.
namespace uses {
inline ItemStack const& equipped(LocalPlayer const& player, bool left) {
    return left ? player.getOffhandSlot() : player.getCarriedItem();
}
inline bool heldUse(LocalPlayer const& player) {
    return player.getItemUseDuration()>0 || player.getStatusFlag(ActorFlags::Usingitem) ||
           player.getStatusFlag(ActorFlags::Eating) || player.getStatusFlag(ActorFlags::Charging);
}
inline bool sustained(ItemStack const& stack) {
    if (stack.isNull() || !stack.mItem) return false;
    using Anim = SharedTypes::Legacy::UseAnimation;
    switch (stack.mItem->mUseAnim) {
    case Anim::Drink:
        // Bedrock shares the drink animation with bottles that launch immediately.
        return potions::throwing(stack.getTypeName(),false).empty();
    case Anim::Eat: case Anim::Block: case Anim::Bow:
    case Anim::Camera: case Anim::Spear: case Anim::Crossbow: case Anim::Spyglass:
    case Anim::GoatHorn: case Anim::Brush: return true;
    default: return false;
    }
}
struct Capture {
    Invocation depth;
    inline static thread_local Capture* air{};
    Capture* previous{air};
    LocalPlayer* local{};
    Event event;
    bool effect{};
    ~Capture(){air=previous;}
    Capture(Player& player, HandSlot hand, UseKind kind, ItemStack const* argument, bool first=true) {
        // SurvivalMode can delegate the same hand to GameMode. An unrelated
        // nested interaction cannot confirm a declined outer air use.
        if (previous && ((kind!=previous->event.input.kind &&
            !(previous->event.input.kind==UseKind::Block && kind==UseKind::Air)) || previous->local!=&player ||
            previous->event.input.left!=(hand==HandSlot::Offhand))) air=nullptr;
        if (!depth.outer || !enabled || !player.isLocalPlayer() ||
            (hand!=HandSlot::Mainhand && hand!=HandSlot::Offhand) ||
            player.mRemoved || !player.hasRuntimeID() || !player.isAlive() || player.isSpectator()) return;
        auto& p=static_cast<LocalPlayer&>(player);
        auto slot=unsigned(p.getClientSubId());
        if (slot>=slots.size() || heldUse(p)) return;
        auto cfg=settings::read();
        if (!cfg->enableMod) return;
        bool left=hand==HandSlot::Offhand;
        auto const& stack=equipped(p,left);
        // A held build action can place more than one block. Ignore
        // continuation callbacks for ordinary interactions and drops.
        bool placing=kind==UseKind::Block && !stack.isNull() && stack.mBlock;
        if (!first && !placing) return;
        if (argument && (stack.isNull()!=argument->isNull() ||
            (!stack.isNull() && (stack.getId()!=argument->getId() ||
                                  stack.getAuxValue()!=argument->getAuxValue())))) return;
        if (kind==UseKind::Air && (stack.isNull() ||
            (sustained(stack) && stack.getTypeName()!="minecraft:goat_horn"))) return;
        // Observe manually dropped main-hand items only. Do not reinterpret
        // a menu discard, death scatter, or a replacement from another slot.
        if (kind==UseKind::Drop && (left || stack.isNull() || !p.mClient.isInGameInputEnabled() ||
            !argument || !stack.sameItemAndAuxAndBlockData(*argument) || !stack.hasSameUserData(*argument))) return;
        auto id=stack.isNull()?std::string{}:stack.getTypeName();
        // Sample the cooldown before the call. A successful note can set
        // its own cooldown before GameMode returns.
        if (kind==UseKind::Air && id=="minecraft:goat_horn" &&
            (!stack.mItem || p.isItemOnCooldown(stack.mItem->getCooldownCategory()))) return;
        auto clip=UsePlayback::select(id,kind,left);
        if (clip.empty()) return;
        auto const& other=equipped(p,!left);
        if (cfg->blockedHand(id,other.isNull()?std::string{}:other.getTypeName())) return;
        auto before=selection(p,stack);
        int tick=p.mTickCount;
        auto owner=viewFor(slot,before.actor,tick).owner;
        if (owner!=Owner::Standalone && owner!=Owner::Build && owner!=Owner::Idle) return;
        event.before=before;
        event.owner=owner;
        event.input={tick,kind,left,false};
        event.id=std::move(id);
        event.aux=stack.isNull()?-1:stack.getAuxValue();
        event.lastStack=!stack.isNull() && stack.mCount==1 &&
            (placing || ((kind==UseKind::Air || kind==UseKind::Block) && clip=="throw_item"));
        event.subclient=slot;
        local=&p;
        if (kind==UseKind::Air || (kind==UseKind::Block && clip=="throw_item")) air=this;
    }
    static void observe(Player& player,ItemStackBase const& stack,ItemUseMethod method) {
        if (!air || air->local!=&player || stack.isNull()) return;
        auto const& e=air->event;
        if (stack.getId()!=e.before.item || stack.getAuxValue()!=e.aux || stack.getTypeName()!=e.id) return;
        if (UsePlayback::select(e.id,UseKind::Air,e.input.left)=="throw_item") {
            if (method==ItemUseMethod::Throw) air->effect=true;
            return;
        }
        switch (method) {
        case ItemUseMethod::FillBottle: case ItemUseMethod::FillBucket: case ItemUseMethod::PourBucket:
        case ItemUseMethod::Interact: case ItemUseMethod::UseTool: case ItemUseMethod::EquipArmor:
            air->effect=true;
            break;
        default: break;
        }
    }
    void finish(bool accepted, bool swing=false, bool blockHit=false) {
        if (!local || !enabled || local->mRemoved || !local->hasRuntimeID() ||
            unsigned(local->getClientSubId())!=event.subclient || int(local->mTickCount)!=event.input.triggerTick) return;
        bool airUse=event.input.kind==UseKind::Air;
        bool shot=event.input.kind==UseKind::Block && (blockHit || effect) &&
                  UsePlayback::select(event.id,event.input.kind,event.input.left)=="throw_item";
        // A short horn tap can finish before the first render. The native
        // callback can decline the stack change but still start the note.
        // Capture already checked idle state, stack identity and cooldown.
        bool horn=airUse && event.id=="minecraft:goat_horn";
        if (((airUse || shot) && effect) || (horn && heldUse(*local))) accepted=true;
        if (!accepted && !airUse && !shot) {
            if (!blockHit || event.input.kind!=UseKind::Block || event.id!="minecraft:bone_meal") return;
            event.input.fallback=true;
        }
        event.accepted=accepted;
        event.swing=swing;
        auto const& result=equipped(*local,event.input.left);
        event.after=selection(*local,result);
        event.resultAux=result.isNull()?-1:result.getAuxValue();
        if (!accepted && (airUse || shot)) {
            if (local->isCreative() && !heldUse(*local)) mailbox.awaitShot(std::move(event));
            return;
        }
        // The horn starts a single V2 clip when Bedrock accepts the use.
        // A held horn stays latched by the pre-action heldUse check.
        if (horn && (event.before!=event.after || event.aux!=event.resultAux)) return;
        mailbox.record(std::move(event),!horn && heldUse(*local));
    }
};

// This effect is emitted separately from the GameMode stack-change result.
// Observe the pre-consumption identity without changing either return path.
LL_TYPE_INSTANCE_HOOK(AirEffect,ll::memory::HookPriority::Normal,Player,&Player::$useItem,
    void,::ItemStackBase& stack,::ItemUseMethod method,bool consume) {
    // Some instant bottles bypass GameMode after a declined block callback.
    // Accept only the local throw notification for one unambiguous held stack.
    // An existing capture owns nested calls and will deliver its own result.
    if (!Invocation::depth && enabled && method==ItemUseMethod::Throw && consume &&
        isLocalPlayer() && !stack.isNull() && !potions::throwing(stack.getTypeName(),false).empty()) {
        auto& localUser=static_cast<LocalPlayer&>(static_cast<Player&>(*this));
        auto matches=[&](ItemStack const& held) {
            return !held.isNull() && held.getId()==stack.getId() && held.getAuxValue()==stack.getAuxValue();
        };
        bool inMain=matches(equipped(localUser,false)),inOff=matches(equipped(localUser,true));
        if (inMain!=inOff && localUser.mClient.isInGameInputEnabled()) {
            Capture direct(*this,inOff?HandSlot::Offhand:HandSlot::Mainhand,UseKind::Air,nullptr);
            Capture::observe(*this,stack,method);
            origin(stack,method,consume);
            direct.finish(false);
            return;
        }
    }
    Capture::observe(*this,stack,method);
    origin(stack,method,consume);
}

inline std::string_view launchedItem(ActorType type) {
    switch (type) {
    case ActorType::Snowball: return "minecraft:snowball";
    case ActorType::ThrownEgg: return "minecraft:egg";
    case ActorType::Enderpearl: return "minecraft:ender_pearl";
    case ActorType::EyeOfEnder: return "minecraft:ender_eye";
    case ActorType::ExperiencePotion: return "minecraft:experience_bottle";
    case ActorType::ThrownPotion: return "minecraft:splash_potion";
    case ActorType::LingeringPotion: return "minecraft:lingering_potion";
    case ActorType::WindChargeProjectile: return "minecraft:wind_charge";
    default: return {};
    }
}
using SpawnHandler=void(LegacyClientNetworkHandler::*)(NetworkIdentifier const&,AddActorPacket const&);
LL_TYPE_INSTANCE_HOOK(ShotAdded,ll::memory::HookPriority::Normal,LegacyClientNetworkHandler,
    static_cast<SpawnHandler>(&LegacyClientNetworkHandler::$handle),void,
    ::NetworkIdentifier const& source,::AddActorPacket const& packet) {
    if (!enabled || !mailbox.awaitingShot()) return origin(source,packet);
    auto* player=mClient.getLocalPlayer();
    if (!player || !player->mLevel || player->getLevel().getRuntimeEntity(*packet.mRuntimeId,false))
        return origin(source,packet);
    origin(source,packet);
    if (!enabled || player!=mClient.getLocalPlayer() || player->mRemoved || !player->mLevel ||
        !player->hasRuntimeID() || !player->hasUniqueID() || !player->isAlive() || player->isSpectator() ||
        !player->isCreative() || heldUse(*player)) return;
    auto* actor=player->getLevel().getRuntimeEntity(*packet.mRuntimeId,false);
    if (!actor || actor->mRemoved || actor->getOwnerId()!=player->getOrCreateUniqueID()) return;
    auto id=launchedItem(actor->getEntityTypeId());
    if (id.empty()) return;
    auto const& main=player->getCarriedItem();
    auto const& off=player->getOffhandSlot();
    mailbox.confirmShot(unsigned(player->getClientSubId()),player->mTickCount,id,
        selection(*player,main),main.isNull()?-1:main.getAuxValue(),
        selection(*player,off),off.isNull()?-1:off.getAuxValue());
}

#define PUNCHY_USE_HOOKS(Prefix, Mode) \
LL_TYPE_INSTANCE_HOOK(Prefix##Air,ll::memory::HookPriority::Normal,Mode,&Mode::$useItem, \
    bool, ::ItemStack& stack, ::HandSlot hand) { \
    Capture capture(mPlayer,hand,UseKind::Air,&stack); \
    auto result=origin(stack,hand); \
    capture.finish(result); \
    return result; \
} \
LL_TYPE_INSTANCE_HOOK(Prefix##Block,ll::memory::HookPriority::Normal,Mode,&Mode::$useItemOn, \
    ::InteractionResult, ::ItemStack& stack, ::BlockPos const& pos, uchar face, ::Vec3 const& hit, \
    ::HandSlot hand, ::Block const* block, bool first) { \
    Capture capture(mPlayer,hand,UseKind::Block,&stack,first); \
    capture.event.hitX=pos.x; capture.event.hitY=pos.y; capture.event.hitZ=pos.z; \
    capture.event.face=face; \
    auto result=origin(stack,pos,face,hit,hand,block,first); \
    capture.finish(result.mSuccess,result.mSwing,first && block && face<6); \
    return result; \
} \
LL_TYPE_INSTANCE_HOOK(Prefix##Entity,ll::memory::HookPriority::Normal,Mode,&Mode::$interact, \
    bool, ::Actor& target, ::Vec3 const& location, ::HandSlot hand) { \
    Capture capture(mPlayer,hand,UseKind::Entity,nullptr); \
    auto result=origin(target,location,hand); \
    capture.finish(result); \
    return result; \
}
PUNCHY_USE_HOOKS(BaseUse,GameMode)
PUNCHY_USE_HOOKS(ClientUse,SurvivalMode)
#undef PUNCHY_USE_HOOKS

LL_TYPE_INSTANCE_HOOK(DropSelected,ll::memory::HookPriority::Normal,Player,&Player::$drop,
    bool, ::ItemStack const& stack, bool randomly) {
    Capture capture(*this,HandSlot::Mainhand,UseKind::Drop,&stack,!randomly);
    bool accepted=origin(stack,randomly);
    capture.finish(accepted);
    return accepted;
}

class Hooks {
    std::array<bool,9> attached{};
    template<class Hook> bool start(unsigned i) {
        return attached[i]=attached[i] || Hook::hook()>=0;
    }
    template<class Hook> void stop(unsigned i) {
        if (attached[i] && Hook::unhook()) attached[i]=false;
    }
public:
    bool enable() {
        return start<BaseUseAir>(0) && start<BaseUseBlock>(1) && start<BaseUseEntity>(2) &&
               start<ClientUseAir>(3) && start<ClientUseBlock>(4) && start<ClientUseEntity>(5) && start<DropSelected>(6) &&
               start<AirEffect>(7) && start<ShotAdded>(8);
    }
    bool disable() {
        stop<ShotAdded>(8);
        stop<AirEffect>(7);
        stop<DropSelected>(6);
        stop<ClientUseEntity>(5); stop<ClientUseBlock>(4); stop<ClientUseAir>(3);
        stop<BaseUseEntity>(2); stop<BaseUseBlock>(1); stop<BaseUseAir>(0);
        mailbox.clear();
        return std::none_of(attached.begin(),attached.end(),[](bool v){return v;});
    }
};
} // namespace uses
