#include "Transform.h"
#include "Ownership.h"
#include <Windows.h>

#include "ll/api/memory/Hook.h"
#include "ll/api/mod/RegisterHelper.h"
#include "mc/client/game/IClientInstance.h"
#include "mc/client/gui/screens/ScreenContext.h"
#include "mc/client/model/models/DataDrivenModel.h"
#include "mc/client/player/LocalPlayer.h"
#include "mc/client/renderer/BaseActorRenderContext.h"
#include "mc/client/renderer/actor/ActorRenderData.h"
#include "mc/client/renderer/game/ItemInHandRenderer.h"
#include "mc/deps/renderer/Camera.h"
#include "mc/legacy/ActorRuntimeID.h"
#include <array>
#include <atomic>
#include <mutex>

#ifndef LL_PLAT_C
#error fABsPunchy requires the LeviLamina client SDK
#endif

namespace punchy {
namespace client {
std::atomic_bool enabled{};
std::mutex swingMutex;
std::array<HandState, 4> slots{};

Owner currentOwner() {
    // Keep a reference only for the call. Never retain pointers across
    // unloads or rely on an enable order between optional mods.
    HMODULE mod{};
    if (!GetModuleHandleExW(0, L"fABsEpicFight.dll", &mod)) return Owner::Standalone;
    auto query = reinterpret_cast<QueryCombat>(GetProcAddress(mod, "EpicFight_InCombatV1"));
    auto result = resolve(true, query);
    FreeLibrary(mod);
    return result;
}

Action actionFor(ActorSwingSource source) {
    switch (source) {
    case ActorSwingSource::Build: return Action::Place;
    case ActorSwingSource::Mine: return Action::Mine;
    case ActorSwingSource::Interact:
    case ActorSwingSource::UseItem: return Action::Interact;
    case ActorSwingSource::ThrowItem:
    case ActorSwingSource::DropItem: return Action::Throw;
    default: return Action::Swing;
    }
}

LL_TYPE_INSTANCE_HOOK(ObserveSwing, ll::memory::HookPriority::Normal, LocalPlayer,
    &LocalPlayer::$swing, bool, ::ActorSwingSource source, ::HandSlot hand) {
    bool const accepted = origin(source, hand);
    if (accepted && enabled && hand == HandSlot::Mainhand && hasRuntimeID()) {
        auto slot = static_cast<unsigned>(getClientSubId());
        if (slot < slots.size()) {
            Swing event{static_cast<std::uint64_t>(getRuntimeID().rawID), mTickCount, actionFor(source)};
            auto owner = currentOwner();
            std::lock_guard lock(swingMutex);
            if (slots[slot].enter(owner)) slots[slot].swing = event;
        }
    }
    return accepted;
}

struct Pass {
    LocalPlayer* player;
    MatrixStack& stack;
    Pose motion;
    bool applied{};
};
thread_local Pass* current{};

LL_TYPE_INSTANCE_HOOK(FirstPerson, ll::memory::HookPriority::Normal, ItemInHandRenderer,
    &ItemInHandRenderer::renderFirstPerson, void, ::BaseActorRenderContext& ctx,
    ::Matrix const& projection, ::ItemContextFlags flags) {
    auto draw = [&] { origin(ctx, projection, flags); };
    auto& screen = ctx.mScreenContext;
    if (!enabled || current || screen.isCapturingPanorama ||
        (unsigned(flags) & unsigned(ItemContextFlags::UIPass))) return draw();
    auto slot = unsigned(screen.subClientId);
    if (slot >= slots.size()) return draw();
    auto owner = currentOwner();
    Swing swing;
    bool animate;
    {
        std::lock_guard lock(swingMutex);
        animate = slots[slot].enter(owner);
        swing = slots[slot].swing;
    }
    if (!animate) return draw();
    auto* actor = ctx.mClientInstance.getLocalPlayer();
    if (!actor || !actor->hasRuntimeID() || !actor->isAlive() || actor->isSleeping() ||
        actor->isSpectator() || actor->isBlocking() || actor->getItemUseDuration() > 0 ||
        *actor->mSwingingHand == HandSlot::Offhand) return draw();

    auto const& hands = *mHandAnimationState;
    auto const& main = hands[HandSlot::Mainhand];
    auto const& other = *hands[HandSlot::Offhand].mItem;
    if (!other.isNull() && gripFor(other.getTypeName()) == Grip::Reserved) return draw();
    auto grip = main.mItem->isNull() ? Grip::Fist : gripFor(main.mItem->getTypeName());
    if (grip == Grip::Reserved) return draw();
    auto const& delta = actor->getPosDelta();
    Frame frame{
        actor->mTickCount, ctx.mFrameAlpha, std::hypot(delta.x, delta.z), actor->isSprinting(),
        grip, swing.forFrame(actor->getRuntimeID().rawID, actor->mTickCount),
        actor->mOAttackAnim, actor->mAttackAnim, main.mPreviousHeight, main.mHeight
    };
    Pass pass{actor, *screen.camera.worldMatrixStack, sample(frame)};
    if (pass.motion == Pose{}) return draw();
    struct Reset {
        ~Reset() { current = nullptr; }
    } reset;
    current = &pass;
    draw();
}

LL_TYPE_INSTANCE_HOOK(ArmModel, ll::memory::HookPriority::Normal, DataDrivenModel,
    &DataDrivenModel::render, void, std::shared_ptr<::DataDrivenRenderer> renderer,
    ::ActorRenderData& data, ::Vec3 const& position, ::Vec3 const& camera) {
    auto draw = [&] { origin(std::move(renderer), data, position, camera); };
    if (!current || data.mIsInUI || data.mActor != current->player || data.mItemStack)
        return draw();
    drawWithMotion(current->stack, current->motion, current->applied, draw);
}

LL_TYPE_INSTANCE_HOOK(HeldItem, ll::memory::HookPriority::Normal, ItemInHandRenderer,
    &ItemInHandRenderer::renderItem, void, ::BaseActorRenderContext& ctx, ::Actor& actor,
    ::ItemStack const& item, bool json, ::ItemContextFlags flags, bool asIs, bool main) {
    auto draw = [&] { origin(ctx, actor, item, json, flags, asIs, main); };
    if (!current || !main || &actor != current->player ||
        (unsigned(flags) & unsigned(ItemContextFlags::UIPass)) ||
        &*ctx.mScreenContext.camera.worldMatrixStack != &current->stack) return draw();
    drawWithMotion(current->stack, current->motion, current->applied, draw);
}

class Mod {
    bool swing{}, arm{}, held{}, first{};
public:
    static Mod& instance() {
        static Mod mod;
        return mod;
    }
    bool load() {
        ll::mod::NativeMod::current()->getLogger().info("fABsPunchy 0.1.0-dev.2 | first-person client");
        return true;
    }
    bool enable() {
        if (enabled) return true;
        if (currentOwner() == Owner::Legacy) {
            ll::mod::NativeMod::current()->getLogger().info(
                "First-person motion paused. This Epic Fight version does not report combat mode.");
        }
        if ((swing = swing || ObserveSwing::hook() >= 0) &&
            (arm = arm || ArmModel::hook() >= 0) &&
            (held = held || HeldItem::hook() >= 0) &&
            (first = first || FirstPerson::hook() >= 0)) {
            enabled = true;
            return true;
        }
        bool clean = disable();
        ll::mod::NativeMod::current()->getLogger().error("First-person hooks failed. Rollback complete = {}", clean);
        return false;
    }
    bool disable() {
        enabled = false;
        if (first && FirstPerson::unhook()) first = false;
        if (held && HeldItem::unhook()) held = false;
        if (arm && ArmModel::unhook()) arm = false;
        if (swing && ObserveSwing::unhook()) swing = false;
        std::lock_guard lock(swingMutex);
        slots = {};
        return !first && !held && !arm && !swing;
    }
};
} // namespace client
} // namespace punchy

LL_REGISTER_MOD(punchy::client::Mod, punchy::client::Mod::instance());
