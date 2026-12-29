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
    case Anim::Eat: case Anim::Drink: case Anim::Block: case Anim::Bow:
    case Anim::Camera: case Anim::Spear: case Anim::Crossbow: case Anim::Spyglass:
    case Anim::GoatHorn: case Anim::Brush: return true;
    default: return false;
    }
}
struct Capture {
    Invocation depth;
    LocalPlayer* local{};
    Event event;
    Capture(Player& player, HandSlot hand, UseKind kind, ItemStack const* argument, bool first=true) {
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
        if (kind==UseKind::Drop && (left || stack.isNull() || !p.mClient.isInGameInputEnabled())) return;
        auto id=stack.isNull()?std::string{}:stack.getTypeName();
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
            (placing || (kind==UseKind::Air && clip=="throw_item"));
        event.subclient=slot;
        local=&p;
    }
    void finish(bool accepted, bool swing=false, bool blockHit=false) {
        if (!local || !enabled || local->mRemoved || !local->hasRuntimeID() ||
            unsigned(local->getClientSubId())!=event.subclient || int(local->mTickCount)!=event.input.triggerTick) return;
        if (!accepted) {
            if (!blockHit || event.input.kind!=UseKind::Block || event.id!="minecraft:bone_meal") return;
            event.input.fallback=true;
        }
        event.accepted=accepted;
        event.swing=swing;
        auto const& result=equipped(*local,event.input.left);
        event.after=selection(*local,result);
        event.resultAux=result.isNull()?-1:result.getAuxValue();
        // The horn starts a single V2 clip when Bedrock accepts the use.
        // A held horn stays latched by the pre-action heldUse check.
        bool horn=event.input.kind==UseKind::Air && event.id=="minecraft:goat_horn";
        if (horn && (event.before!=event.after || event.aux!=event.resultAux)) return;
        mailbox.record(std::move(event),!horn && heldUse(*local));
    }
};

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
    std::array<bool,7> attached{};
    template<class Hook> bool start(unsigned i) {
        return attached[i]=attached[i] || Hook::hook()>=0;
    }
    template<class Hook> void stop(unsigned i) {
        if (attached[i] && Hook::unhook()) attached[i]=false;
    }
public:
    bool enable() {
        return start<BaseUseAir>(0) && start<BaseUseBlock>(1) && start<BaseUseEntity>(2) &&
               start<ClientUseAir>(3) && start<ClientUseBlock>(4) && start<ClientUseEntity>(5) && start<DropSelected>(6);
    }
    bool disable() {
        stop<DropSelected>(6);
        stop<ClientUseEntity>(5); stop<ClientUseBlock>(4); stop<ClientUseAir>(3);
        stop<BaseUseEntity>(2); stop<BaseUseBlock>(1); stop<BaseUseAir>(0);
        mailbox.clear();
        return std::none_of(attached.begin(),attached.end(),[](bool v){return v;});
    }
};
} // namespace uses
