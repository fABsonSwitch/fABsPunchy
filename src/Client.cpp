#include "Transform.h"
#include "ClipView.h"
#include "ActionClips.h"
#include <memory>
#include "Providers.h"
#include "Timeline.h"
#include "ConsumeDisplay.h"
#include "mc/client/input/ClientInputHandler.h"
#include "Settings.h"
#include "UseDispatch.h"
#include "mc/world/gamemode/GameMode.h"
#include "mc/world/gamemode/SurvivalMode.h"
#include "mc/world/gamemode/InteractionResult.h"
#include "mc/world/actor/ActorFlags.h"
#include "Gesture.h"
#include "GroundMotion.h"
#include "AirMotion.h"
#include <chrono>
#include "mc/world/level/BlockSource.h"
#include "mc/world/level/block/Block.h"
#include "Equip.h"
#include "Traversal.h"
#include "Mobility.h"
#include "Crawl.h"
#include "BarePunch.h"
#include "Mining.h"
#include "ItemBridge.h"
#include "HeldModels.h"
#include "AttachableLoader.h"

#include "ThirdPerson.h"
#include "mc/client/world/actor/animation/ClientAnimationComponent.h"
#include "mc/world/actor/animation/BoneOrientation.h"
#include "mc/world/actor/SkeletalHierarchyIndex.h"
#include "ItemVariants.h"
#include "ItemAppearance.h"
#include "mc/world/item/enchanting/EnchantUtils.h"
#include "StrikePlayback.h"
#include "SpecialRoute.h"
#include "mc/world/item/ItemInstance.h"
#include "mc/deps/shared_types/v1_26_20/block/MaterialType.h"
#include "mc/world/phys/HitResult.h"
#include "LookMotion.h"
#include "InspectProp.h"
#include "InspectionFrame.h"
#include "Offhand.h"
#include "ll/api/event/EventBus.h"
#include "ll/api/event/input/KeyInputEvent.h"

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
#include "mc/entity/components/MoveInputComponent.h"
#include "mc/world/item/Item.h"
#include "mc/util/MolangVariableMap.h"
#include <array>
#include <atomic>
#include <mutex>

#include "HandEditor.h"

#ifndef LL_PLAT_C
#error fABsPunchy requires the LeviLamina client SDK
#endif

namespace punchy {
namespace client {
std::atomic_bool enabled{};
std::atomic<std::shared_ptr<clips::Bank const>> library{};
std::atomic<std::shared_ptr<models::Library const>> meshes{};
std::mutex swingMutex;
struct PlayerSlot : HandState {
    Gesture inspection{};
    LookMotion look{};
    GroundMotion gait{};
    StrideDistance stride{};
    AirMotion air{};
    Traversal traversal{};
    Mobility mobility{};
    Mobility::Input environment{};
    float walkSpeed{},walkPhase{};
    Crawl crawl{};
    BarePunch punch{};
    Mining mining{};
    MiningInput miningInput{};
    StrikePlayback strike{};
    SpecialRoute special{};
    uses::Dispatch use{};
    StrikeRecharge recharge{};
    bool attackEvent{}, critical{};
    std::chrono::steady_clock::time_point lastFrame{};
    bool slime{};
    Equip equip{};
    ConsumeDisplay<::ItemStack> consume{};
    int motionTick{-1};
    float animationSpeed{};
    void syncSpeed(float speed) {
        if (animationSpeed == speed) return;
        animationSpeed = speed;
        inspection.cancel();
        strike.cancel();
        special.cancel();
        use.cancel();
        equip = {};
        swing = {};
    }
};
std::array<PlayerSlot, 4> slots{};
std::array<InspectProp, 4> props{};
std::atomic_bool listening{};
std::atomic_uint taps{};
ll::event::ListenerPtr keyboard;
void onKey(ll::event::KeyInputEvent& event) {
    if (!enabled) return;
    auto cfg = settings::read();
    auto key = int(event.keyCode());
    if (editor::key(key,event.isDown(),cfg->editorKey)) { event.cancel(); return; }
    if (!event.isDown() || !listening || !cfg->enableMod) return;
    if (editor::available && key && key == cfg->editorKey) {
        editor::requested = true;
        event.cancel();
        return;
    }
    if (key && key == cfg->inspectKey) taps.fetch_or(1u);
    if (key && key == cfg->inspectOldKey) taps.fetch_or(2u);
    if (key && key == cfg->inspectReworkKey) taps.fetch_or(4u);
}

extern "C" __declspec(dllexport) int32_t Punchy_EpicModeV1() noexcept {
    auto owner = epicOwner();
    if (owner == Owner::Legacy) return PunchyEpicUnknown;
    return owner == Owner::Combat ? PunchyEpicActive : PunchyEpicInactive;
}

extern "C" __declspec(dllexport) int Punchy_AutoPerspectiveV1() noexcept {
    auto cfg = settings::read();
    return enabled && cfg->enableMod && cfg->autoPerspective;
}

// Called on the Epic Fight player tick before it publishes a handoff.
// Avoid recursive lookups and decline items with custom render paths.
extern "C" __declspec(dllexport) int Punchy_AcceptsViewV1(char const* main, char const* off) noexcept {
    if (!enabled || !main || !off) return 0;
    auto cfg = settings::read();
    return cfg->enableMod && !cfg->blockedHand(main, off) && gripFor(main) != Grip::Reserved && gripFor(off) != Grip::Reserved;
}

Selection selection(LocalPlayer const& player, ItemStack const& item) {
    return {static_cast<std::uint64_t>(player.getRuntimeID().rawID), static_cast<int>(player.getDimensionId()),
            player.getSelectedItemSlot(), item.isNull() ? -1 : item.getId()};
}

#include "ConsumeClient.inl"
#include "UseHooks.inl"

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
        auto cfg = settings::read();
        if (!cfg->enableMod || cfg->blockedHand(getCarriedItem().getTypeName(),
                                                getOffhandSlot().getTypeName())) return accepted;
        auto slot = static_cast<unsigned>(getClientSubId());
        if (slot < slots.size()) {
            auto key = selection(*this, getCarriedItem());
            Swing event{key.actor, mTickCount, actionFor(source)};
            // GameMode and Player::drop supply the accepted action. The
            // vanilla arm swing itself cannot distinguish rejection.
            if (event.action==Action::Place || event.action==Action::Interact || event.action==Action::Throw)
                return accepted;
            auto view = viewFor(slot, key.actor, event.tick);
            bool attack = source == ActorSwingSource::Attack && !getCarriedItem().isNull();
            StrikeSelection::Conditions conditions{};
            if (attack && !isOnGround() && getFallDistance() > 0) {
                auto lava = Actor::isInLiquid(SharedTypes::v1_26_20::MaterialType::Lava,
                                              getDimensionBlockSource(),getAABB(),{});
                conditions = {0.f,getFallDistance(),false,isInWater(),lava,onClimbableBlock(),
                              getVehicle()!=nullptr,isSprinting(),getEffect(15u)!=nullptr,isGliding()};
            }
            std::lock_guard lock(swingMutex);
            slots[slot].syncSpeed(cfg->animationSpeed);
            slots[slot].inspection.cancel();
            if (slots[slot].enter(view.owner, key, event.tick)) {
                slots[slot].accept(event);
                slots[slot].attackEvent = attack;
                slots[slot].critical = attack && slots[slot].recharge.accept(
                    key,getCarriedItem().getTypeName(),event.tick,conditions);
            }
        }
    }
    return accepted;
}

// The pack reads this variable only on the local first-person controller.
// Never set the map flag, which can switch both arms into the map pose.
class ArmVisibility {
    MolangVariableMap& variables;
    MolangVariableIndex attackPose{MolangVariableIndex::Unknown};
    MolangVariableIndex grip{MolangVariableIndex::Unknown}, support{MolangVariableIndex::Unknown};
    MolangVariableIndex x{MolangVariableIndex::Unknown}, y{MolangVariableIndex::Unknown}, z{MolangVariableIndex::Unknown};
    MolangVariableIndex lx{MolangVariableIndex::Unknown}, ly{MolangVariableIndex::Unknown}, lz{MolangVariableIndex::Unknown};
    MolangVariableIndex rx{MolangVariableIndex::Unknown}, ry{MolangVariableIndex::Unknown}, rz{MolangVariableIndex::Unknown};
    MolangVariableIndex dx{MolangVariableIndex::Unknown}, dy{MolangVariableIndex::Unknown}, dz{MolangVariableIndex::Unknown};
    void set(MolangVariableIndex& index, HashedString const& key, HashedString const& shortKey, float amount) {
        if (amount == 0.f) return;
        index = MolangVariable::getVariableIndex(key.getHash());
        if (index == MolangVariableIndex::Unknown) index = MolangVariable::getVariableIndex(shortKey.getHash());
        if (index != MolangVariableIndex::Unknown) variables.setMolangVariable(index, MolangScriptArg(amount));
    }
public:
    explicit ArmVisibility(MolangVariableMap& map, bool show, float brace,
                           clips::ItemBonePose sleeve, clips::ItemBonePose item, bool ownsAttack) : variables(map) {
        static const HashedString attack("variable.fabs_punchy_attack"), attackShort("fabs_punchy_attack");
        set(attackPose,attack,attackShort,ownsAttack ? 1.f : 0.f);
        auto const& turn = item.turn;
        static const HashedString full("variable.fabs_punchy_grip"), shortName("fabs_punchy_grip");
        static const HashedString left("variable.fabs_punchy_support"), shortLeft("fabs_punchy_support");
        set(grip, full, shortName, show ? 1.f : 0.f);
        set(support, left, shortLeft, brace);
        if (turn != glm::vec3(0)) {
            static const HashedString vx("variable.fabs_punchy_roll_x"), sx("fabs_punchy_roll_x");
            static const HashedString vy("variable.fabs_punchy_roll_y"), sy("fabs_punchy_roll_y");
            static const HashedString vz("variable.fabs_punchy_roll_z"), sz("fabs_punchy_roll_z");
            set(rx, vx, sx, turn.x);
            set(ry, vy, sy, turn.y);
            set(rz, vz, sz, turn.z);
        }
        if (item.shift != glm::vec3(0)) {
            static const HashedString vx("variable.fabs_punchy_item_x"), sx("fabs_punchy_item_x");
            static const HashedString vy("variable.fabs_punchy_item_y"), sy("fabs_punchy_item_y");
            static const HashedString vz("variable.fabs_punchy_item_z"), sz("fabs_punchy_item_z");
            set(dx, vx, sx, item.shift.x);
            set(dy, vy, sy, item.shift.y);
            set(dz, vz, sz, item.shift.z);
        }
        if (brace > 0) {
            static const HashedString vx("variable.fabs_punchy_left_x"), sx("fabs_punchy_left_x");
            static const HashedString vy("variable.fabs_punchy_left_y"), sy("fabs_punchy_left_y");
            static const HashedString vz("variable.fabs_punchy_left_z"), sz("fabs_punchy_left_z");
            set(x, vx, sx, sleeve.shift.x);
            set(y, vy, sy, sleeve.shift.y);
            set(z, vz, sz, sleeve.shift.z);
            static const HashedString tx("variable.fabs_punchy_left_rx"), ax("fabs_punchy_left_rx");
            static const HashedString ty("variable.fabs_punchy_left_ry"), ay("fabs_punchy_left_ry");
            static const HashedString tz("variable.fabs_punchy_left_rz"), az("fabs_punchy_left_rz");
            set(lx, tx, ax, sleeve.turn.x);
            set(ly, ty, ay, sleeve.turn.y);
            set(lz, tz, az, sleeve.turn.z);
        }
    }
    void replaceAttachment() {
        static const HashedString full("variable.fabs_punchy_attachment"), shortName("fabs_punchy_attachment");
        set(attachment,full,shortName,1.f);
    }
    MolangVariableIndex attachment{MolangVariableIndex::Unknown};
    ~ArmVisibility() {
        for (auto id : {attachment, attackPose, grip, support, x, y, z, lx, ly, lz, rx, ry, rz, dx, dy, dz}) {
            if (id != MolangVariableIndex::Unknown) variables.setMolangVariable(id, MolangScriptArg(0.f));
        }
    }
};

struct ThirdBanks;
struct Pass {
    LocalPlayer* player;
    MatrixStack& stack;
    Pose motion;
    int mainId;
    bool show;
    Pose other;
    float brace;
    clips::ItemBonePose sleeve;
    bool sprite;
    bool applied{};
    bool authored{};
    clips::Hand matrices{};
    clips::ItemBonePose gripPose{};
    glm::mat4 supportArm{1};
    ItemInHandRenderer* renderer{};
    BaseActorRenderContext* context{};
    ItemStack const* prop{};
    glm::mat4 propPose{1};
    Mount mount{Mount::Native};
    glm::vec3 palm{};
    bool hasPalm{};
    glm::mat4 travel{1}, offTravel{1}, itemTravel{1};
    bool useArmFrame{};
    bool inspectMesh{};
    std::shared_ptr<ThirdBanks const> offBank{};
    glm::mat4 offModel{1};
    int offId{},offAux{};
    bool ownsAttack{};
    bool hideMain{},hideOff{};
    SpecialPlayback::Pose special{};
    UsePlayback::Pose use{};
    MatrixStack* view{};
    glm::mat4 cameraFrame{1};
    items::Handle binding{};
    bool modelsEnabled{};
    ItemStack const* attachment{};
    models::Model const* attachmentModel{};
    bool attachmentDrawn{};
    ArmVisibility* playerVisibility{};
    std::shared_ptr<models::Library const> drawBank{};
    int useTicks{-1};
    float elapsedUse{-1.f};
    ItemStack const* consumeVisual{};
    bool consumeLeft{}, consumeDrawn{};
    uint64_t actor{};
    uint32_t subclient{};
    int32_t tick{};
};
thread_local Pass* current{};

bool supportedInWater(LocalPlayer& player) {
    auto const& box = player.getAABB();
    float dx = std::min(.2f,(box.max.x-box.min.x)*.25f);
    float dz = std::min(.2f,(box.max.z-box.min.z)*.25f);
    int y = int(std::floor(box.min.y-.05f));
    auto& source = player.getDimensionBlockSource();
    for (float x : {box.min.x+dx,box.max.x-dx,(box.min.x+box.max.x)*.5f})
        for (float z : {box.min.z+dz,box.max.z-dz,(box.min.z+box.max.z)*.5f}) {
            ::BlockPos below{int(std::floor(x)),y,int(std::floor(z))};
            if (source.getBlock(below).mCachedComponentData->mIsSolid) return true;
        }
    return false;
}

#include "ThirdPerson.inl"
#include "WorldMotion.inl"

// set_fire_right switches only the rendered support item, preserving inventory.
inline glm::mat4 flintPose(glm::mat4 const& travel) {
    static auto const profile = offhand::attach({.72000027f,0,-.18f,0,0,0,0,.13999999f,0,.01f});
    return travel * profile;
}
#include "AttachablePass.inl"

LL_TYPE_INSTANCE_HOOK(FirstPerson, ll::memory::HookPriority::Normal, ItemInHandRenderer,
    &ItemInHandRenderer::renderFirstPerson, void, ::BaseActorRenderContext& ctx,
    ::Matrix const& projection, ::ItemContextFlags flags) {
    third::Scope firstScope(third::first);
    auto draw = [&] { origin(ctx, projection, flags); };
    auto& screen = ctx.mScreenContext;
    if (!enabled || current || screen.isCapturingPanorama ||
        (unsigned(flags) & unsigned(ItemContextFlags::UIPass))) return draw();
    auto slot = unsigned(screen.subClientId);
    if (slot >= slots.size()) return draw();
    struct PropScope {
        InspectProp& cache;
        bool visible{};
        ~PropScope() { if (!visible) cache.clear(); }
    } propScope{props[slot]};
    auto* actor = ctx.mClientInstance.getLocalPlayer();
    if (!actor || !actor->hasRuntimeID() || !actor->isAlive() || actor->isSleeping() ||
        actor->isSpectator()) {
        std::lock_guard lock(swingMutex);
        slots[slot] = {};
        uses::mailbox.discard(slot);
        actor = nullptr;
    }
    if (!actor) return draw();
    auto cfg = settings::read();
    bool focused = slot == 0 && ctx.mClientInstance.getMouseGrabbed() &&
                   ctx.mClientInstance.isInGameInputEnabled();
    if (!slot) listening = focused && cfg->enableMod;
    unsigned pressed = slot ? 0u : taps.exchange(0);
    auto clear = [&] {
        std::lock_guard lock(swingMutex);
        slots[slot] = {};
        uses::mailbox.discard(slot);
    };
    if (!cfg->enableMod) { clear(); return draw(); }
    auto const& hands = *mHandAnimationState;
    auto const& main = hands[HandSlot::Mainhand];
    auto key = selection(*actor,*main.mItem);
    int tick = actor->mTickCount;
    auto view = viewFor(slot,key.actor,tick);
    int remaining = actor->getItemUseDuration();
    auto bankForEquip = library.load();
    ConsumeState::Frame consumption;
    {
        std::lock_guard lock(swingMutex);
        auto& state=slots[slot];
        if (state.selected.actor != key.actor || state.selected.dimension != key.dimension || tick < state.lastTick)
            state = {};
        consumption=sampleConsumption(state.consume,*actor,ctx.mClientInstance,bankForEquip.get(),
                                      *cfg,view.owner,key,tick,ctx.mFrameAlpha,remaining);
        if (consumption.pose.active || consumption.pose.sync) {
            state.inspection.cancel();
            state.equip={};
            state.swing={};
        }
    }
    auto const& consume=consumption.pose;
    bool busy=remaining>0 || consume.active;
    auto const& other = consumption.visual && consume.left ? *consumption.visual : *hands[HandSlot::Offhand].mItem;
    auto const& item = consumption.visual && !consume.left ? *consumption.visual : *main.mItem;
    key=selection(*actor,item);
    using Scope = settings::Config::Scope;
    auto rule = item.isNull() ? Scope::None : cfg->exclusion(item.getTypeName());
    auto offRule = other.isNull() ? Scope::None : cfg->exclusion(other.getTypeName());
    bool blockMain = rule != Scope::None;
    bool blockOff = offRule != Scope::None;
    if (rule == Scope::Both || offRule == Scope::Both || (blockMain && (blockOff || other.isNull()))) {
        clear();
        return draw();
    }
    auto grip = item.isNull() ? Grip::Fist : gripFor(item.getTypeName());
    auto binding = cfg->items3D && !blockMain && !item.isNull() && cfg->showArms &&
                   (view.owner == Owner::Standalone || view.owner == Owner::Build || view.owner == Owner::Idle)
                       ? items::lookup(item.getTypeName()) : nullptr;
    if (binding) grip = binding->grip;
    auto meshBank = !binding && !blockMain && cfg->showArms && !item.isNull() &&
                    (view.owner == Owner::Standalone || view.owner == Owner::Build || view.owner == Owner::Idle)
                    ? firstBank(item.getTypeName(),cfg->items3D) : nullptr;
    bool customModel = meshBank && (meshBank->contains(item.getTypeName()) ||
        (item.getTypeName()=="minecraft:lodestone_compass" && meshBank->contains("minecraft:compass")));
    auto attachment = localAttachment(ctx,item,meshBank.get());
    if (attachment) customModel = true;
    // Only replace idle special items where the local pack supplies a model.
    // Zoom, charged attacks and all other special uses keep the native pass.
    if (customModel && grip == Grip::Reserved && !busy) grip = Grip::General;
    auto secondary = other.isNull() ? Grip::Fist : gripFor(other.getTypeName());
    auto down = [&](int key, unsigned bit) {
        return key && ((pressed & bit) || (focused && (GetAsyncKeyState(key) & 0x8000)));
    };
    float emptyWeight{};
    Mobility::Pose world;
    bool lanternMain=customModel && !item.isNull() && third::lantern(item.getTypeName()) && bool(lanternMeshes.load());
    bool lanternOff=!blockOff && !other.isNull() && third::lantern(other.getTypeName()) && bool(lanternMeshes.load());
    BarePunch::Pose punch;
    Mining::Pose mine;
    StrikePlayback::Pose hit;
    SpecialPlayback::Pose special;
    uses::Dispatch::Frame useFrame;
    auto const& use=useFrame.pose;
    bool blocking = actor->isBlocking();
    Swing swing;
    Inspection inspect;
    MotionInput input{};
    auto const& delta = actor->getPosDelta();
    input.vertical = delta.y;
    input.swimming = actor->isSwimming();
    input.crawling = actor->isCrawling() && !input.swimming;
    input.climbing = !input.swimming && actor->onClimbableBlock();
    bool grounded = actor->isOnGround();
    // AirMotion owns falling. Leave the procedural fallback disabled.
    auto const& position = actor->getPosition();
    float distance{};
    bool sprint = actor->isSprinting();
    bool riding = actor->getVehicle() != nullptr;
    Pose right{}, left{};
    glm::mat4 travel{1}, offTravel{1};
    Traversal::Layer stroke[2]{};
    CrawlPose low[2]{};
    auto findEquip = [&](char const* name) -> clips::Clip const* {
        if (!bankForEquip) return nullptr;
        auto it = bankForEquip->clips.find(name);
        return it == bankForEquip->clips.end() || !it->second.renderable ? nullptr : &it->second;
    };
    auto out = findEquip("hand_out"), in = findEquip("hand_in");
    clips::Clip const* playing{};
    float clipTime{};
    bool animate;
    {
        std::lock_guard lock(swingMutex);
        auto& state = slots[slot];
        animate = state.enter(view.owner, key, tick);
        state.syncSpeed(cfg->animationSpeed);
        auto carried = selection(*actor,actor->getCarriedItem());
        state.recharge.observe(carried,tick);
        inspect = state.inspection.update(view.owner, key, other.isNull() ? -1 : int(other.getId()), tick,
            blockMain ? Grip::Fist : grip, blockOff ? Grip::Fist : secondary,
            down(cfg->inspectKey, 1), down(cfg->inspectOldKey, 2),
            !busy && !blocking && focused && !actor->mAttackAnim && !actor->mOAttackAnim, down(cfg->inspectReworkKey, 4),
            grip == Grip::General ? item.getTypeName() : "",
            secondary == Grip::General ? other.getTypeName() : "");
        // Use the actual active hand and duration, including controller and touch.
        // The renderer can show a previous hotbar selection for several frames.
        if (!consume.active && animate && cfg->showArms && bankForEquip && !blockMain && !blockOff && !binding &&
            !inspect.actor && key == carried && !actor->mDestroyingBlock &&
            !(state.attackEvent && state.swing.actor == key.actor && state.swing.tick >= tick-1)) {
            auto const& held = actor->getCarriedItem();
            auto const& off = actor->getOffhandSlot();
            auto const& id = held.getTypeName();
            auto const& offId = off.getTypeName();
            SpecialRoute::Input route;
            route.key = key;
            route.id = held.isNull() ? std::string_view{} : std::string_view{id};
            route.off = off.isNull() ? std::string_view{} : std::string_view{offId};
            route.offId = off.isNull() ? -1 : int(off.getId());
            route.blocked = route.offId != (other.isNull() ? -1 : int(other.getId())) ||
                (grip == Grip::Reserved && !SpecialRoute::supports(id) && id != "minecraft:spyglass") ||
                (secondary == Grip::Reserved && offId != "minecraft:shield");
            route.blocking = blocking;
            route.sneaking = actor->isSneaking();
            route.usingItem = remaining > 0;
            if (route.usingItem) {
                auto const& active = *actor->mItemInUse;
                route.offUse = active.mSlot->mContainerId == ContainerID::Offhand;
                auto const& stack = route.offUse ? off : held;
                route.blocked |= stack.isNull() || active.mItem->isNull() || stack.getId()!=active.mItem->getId();
                if (!route.blocked) route.elapsed = active.getUsedDuration(actor->getEntityContext());
            }
            if (id == "minecraft:fishing_rod" && held.mItem)
                route.cast = held.mItem->getAnimationFrameFor(actor,false,&held,true) == 1;
            if (id == "minecraft:crossbow") {
                route.charged = held.mChargedItem && !held.mChargedItem->isNull();
                if (route.usingItem) route.quickCharge = EnchantUtils::getEnchantLevel(Enchant::Type::QuickCharge,held);
            }
            if (id == "minecraft:trident" && route.usingItem) {
                route.loyalty = EnchantUtils::hasEnchant(Enchant::Type::Loyalty,held);
                route.riptide = EnchantUtils::hasEnchant(Enchant::Type::Riptide,held);
            }
            special = state.special.update(bankForEquip.get(),route,tick,ctx.mFrameAlpha,
                                           motion_detail::tuning(*cfg,false).rate);
        } else state.special.cancel();
        auto const& selected=actor->getCarriedItem();
        auto const& secondaryStack=actor->getOffhandSlot();
        auto aux=[](ItemStack const& stack) {return stack.isNull()?-1:int(stack.getAuxValue());};
        bool attackingNow=state.swing.actor==key.actor && state.swing.tick>=tick-1 &&
                          (state.swing.action==Action::Swing || state.swing.action==Action::Mine);
        // Consume pending notifications even on a declined frame. Otherwise
        // a refused owner can leak an old use into the next view.
        useFrame=state.use.update(bankForEquip.get(),slot,view.owner,tick,ctx.mFrameAlpha,
            motion_detail::tuning(*cfg,false).rate,
            {carried,key,aux(selected)},
            {selection(*actor,secondaryStack),selection(*actor,other),aux(secondaryStack)},
            animate && cfg->showArms && !busy && !consume.suppressUse && !blocking &&
            !special.active && !special.hideHands && !blockMain && !blockOff && !binding &&
            grip!=Grip::Reserved && secondary!=Grip::Reserved && ctx.mClientInstance.isInGameInputEnabled() &&
            !actor->mDestroyingBlock && !attackingNow);
        if (use.active) {
            state.inspection.cancel();
            inspect={};
            state.equip={};
            state.swing={};
            state.attackEvent=false;
        }
        if (special.active) {
            if (grip == Grip::Reserved) grip = Grip::General;
            if (secondary == Grip::Reserved) secondary = Grip::General;
        }
        float dx = position.x-state.stride.x, dz = position.z-state.stride.z;
        distance = state.stride.sample(tick,position.x,position.z);
        if (distance == 0) dx = dz = 0;
        using Clock = std::chrono::steady_clock;
        auto now = Clock::now();
        auto dt = std::chrono::duration<float>(now-state.lastFrame).count();
        state.lastFrame = now;
        auto movement = actor->getEntityContext().tryGetComponent<::MoveInputComponent>();
        bool jump = movement && movement->mInputState->mFlagValues->test(unsigned(::MoveInputState::Flag::JumpDown));
        float fall = actor->getFallDistance();
        bool immersed = actor->isImmersedInWater();
        bool overlay = animate && bankForEquip && cfg->showArms && !riding && !actor->isGliding() &&
                       !inspect.actor && grip != Grip::Reserved && secondary != Grip::Reserved;
        if (!overlay) {
            state.traversal = {};
            state.crawl = {};
        }
        bool airAllowed = view.sway && animate && !riding && !actor->isGliding() &&
                          !input.climbing && !input.crawling && !input.swimming && !immersed;
        if (!airAllowed || state.motionTick < 0 || tick - state.motionTick > 4) state.air = {};
        if (airAllowed) {
            if (state.motionTick != tick && (!grounded || !state.air.grounded)) {
                auto feet = actor->getFeetPos();
                ::BlockPos below{int(std::floor(feet.x)),int(std::floor(feet.y))-1,int(std::floor(feet.z))};
                auto const& id = actor->getDimensionBlockSource().getBlock(below).getTypeName();
                state.slime = id == "minecraft:slime" || id == "minecraft:slime_block";
            }
            state.air.frame(dt,grounded,state.slime,jump,delta.y,fall);
        }
        if (state.motionTick != tick) {
            auto const& rot = actor->getRotation();
            float side{}, forward{};
            if (movement) {
                auto const& axes = *movement->mMove;
                side = std::clamp(axes.x, -1.f, 1.f);
                forward = std::clamp(axes.y, -1.f, 1.f);
            }
            int count = tick - state.motionTick;
            if (state.motionTick < 0 || count > 4 || count <= 0) {
                state.look = {};
                state.gait = {};
                state.traversal = {};
                state.crawl = {};
                count = 1;
            }
            bool allowed = !input.swimming && !input.crawling && !input.climbing && !riding &&
                           !actor->isSneaking() && !actor->isGliding() && !actor->isInWater() && !busy;
            bool wet = overlay && cfg->enableSwimAnimation && actor->isInWater();
            bool support = wet && supportedInWater(*actor);
            if (animate && bankForEquip && cfg->showArms) {
                sampleWorld(state,*actor,side,forward,wet,support,immersed,grounded,delta.y,fall,
                            input.swimming,cfg->enableSwimAnimation && overlay);
            } else state.environment={};
            Traversal::Input motionInput{
                forward,side,delta.y,grounded,jump,input.climbing && cfg->enableClimbAnimation,
                wet,immersed && cfg->enableSwimAnimation,support,input.swimming,sprint,
                blockMain || busy || bool(actor->mAttackAnim) || bool(actor->mOAttackAnim),
                blockOff
            };
            auto tune = motion_detail::tuning(*cfg, false);
            auto tilt = [](ItemStack const& stack, Grip kind) {
                return stack.isNull() || (!stack.mBlock && kind != Grip::Blade &&
                                          stack.getTypeName() != "minecraft:fishing_rod");
            };
            std::array<bool,2> lateral{tilt(item,grip),tilt(other,secondary)};
            for (int n=0; n<count; ++n) {
                if (overlay) {
                    state.traversal.step(*bankForEquip,motionInput,tune.rate);
                    state.crawl.step(bankForEquip.get(),input.crawling && cfg->enableCrawlAnimation,
                                     grounded,forward,side,dx/count,dz/count,rot.y,item.isNull(),other.isNull());
                }
                state.look.step(rot.y, rot.x, std::hypot(1.5f*side,1.6f*forward));
                state.gait.step(side, forward, distance, sprint, grounded || (airAllowed && state.air.retainStride()),
                                allowed, tune, lateral);
                state.air.step(airAllowed && !grounded && cfg->enableFallArmAnimation, delta.y, fall);
            }
            state.motionTick = tick;
        }
        if (overlay) {
            for (int i=0; i!=2; ++i) {
                stroke[i] = state.traversal.sample(*bankForEquip,ctx.mFrameAlpha,i!=0);
                low[i] = state.crawl.sample(ctx.mFrameAlpha,i!=0);
            }
        }
        if (view.sway && !riding && !busy && animate) {
            auto pose = [&](bool off) {
                auto p = state.look.sample(ctx.mFrameAlpha,cfg->enableSway,!cfg->disableArmPhysics,off);
                if (airAllowed) {
                    auto gait = state.gait.sample(ctx.mFrameAlpha,off);
                    (off ? offTravel : travel) = state.air.travel(gait,ctx.mFrameAlpha,off);
                }
                return p;
            };
            if (!blockMain) right = pose(false);
            if (!blockOff && (!other.isNull() || stroke[1].weight > 0 || low[1].active)) left = pose(true);
        }
        if (busy || blockMain || special.active || use.active) state.swing = {};
        swing = state.swing;
        bool bare = animate && !use.active && !special.active && !blockMain && !busy && item.isNull() && !inspect.actor;
        punch = state.punch.update(bankForEquip.get(),bare ? swing : Swing{},key.actor,tick,
                                   ctx.mFrameAlpha,motion_detail::tuning(*cfg,false).rate);
        // Bedrock emits repeated Mine swings during one destruction gesture.
        // Only the visual track is routed here. Native attacks keep priority.
        bool digging = focused && actor->mDestroyingBlock;
        bool miningEvent = swing.actor == key.actor && swing.action == Action::Mine;
        bool attacking = state.attackEvent && swing.actor == key.actor && swing.action == Action::Swing;
        bool canMine = animate && !use.active && !special.active && focused && !blockMain && !busy && !inspect.actor &&
                       (item.isNull() || cfg->showArms) && grip != Grip::Reserved &&
                       secondary != Grip::Reserved && (miningEvent || digging || (attacking && grip == Grip::Blade) ||
                           ((state.mining.playing() || state.strike.playing()) && !swing.actor)) &&
                       !actor->isSpectator();
        int strikeTick = attacking ? swing.tick : -1;
        bool strikeCritical = attacking && state.critical;
        bool swordMining = false;
        if (canMine) {
            auto id = item.isNull() ? std::string{} : item.getTypeName();
            swordMining = MiningInput::disabled(id);
            // Destruction works across control schemes. A mouse hold bridges
            // short gaps between blocks only for the keyboard/mouse scheme.
            bool held = digging || (ctx.mClientInstance.currentInputModeIsMouseAndKeyboard() &&
                                    (GetAsyncKeyState(VK_LBUTTON) & 0x8000));
            auto const& target = ctx.mClientInstance.getLatestHitResult();
            bool tile = target.mType == HitResultType::Tile &&
                        !actor->getDimensionBlockSource().getBlock(target.mBlock).isAir();
            auto events = state.miningInput.update(key,tick,now,
                {miningEvent ? swing.tick : -1,strikeTick,held,digging,tile,swordMining});
            if (swordMining) {
                state.mining = {};
                if (events.strike >= 0 && key == carried) {
                    strikeTick = events.strike;
                    StrikeSelection::Conditions conditions{};
                    if (!grounded && fall > 0) {
                        bool lava = Actor::isInLiquid(SharedTypes::v1_26_20::MaterialType::Lava,
                                                      actor->getDimensionBlockSource(),actor->getAABB(),{});
                        conditions = {0.f,fall,false,actor->isInWater(),lava,actor->onClimbableBlock(),
                                      riding,sprint,actor->getEffect(15u)!=nullptr,actor->isGliding()};
                    }
                    strikeCritical = state.recharge.accept(key,id,strikeTick,conditions);
                }
            } else {
                bool cube = !item.isNull() && item.mBlock && item.mBlock->mDirectData->mIsFullBlock;
                mine = state.mining.update(bankForEquip.get(),key,id,
                    tick,ctx.mFrameAlpha,motion_detail::tuning(*cfg,false).rate,
                    {events.start,held,digging,tile,cube,events.recentTarget,events.recentChain});
                if (mine.active) state.punch = {};
            }
        } else {
            state.miningInput = {};
            state.mining = {};
        }
        if (!use.active && !special.active && ((attacking && !digging) || swordMining) && animate && !blockMain && !busy && !inspect.actor &&
            !mine.active && cfg->showArms && !item.isNull() && item.mItem &&
            secondary != Grip::Reserved && strikeItem(item.getTypeName()) &&
            key == carried) {
            bool cube = item.mBlock && item.mBlock->mDirectData->mIsFullBlock;
            hit = state.strike.update(bankForEquip.get(),key,item.getTypeName(),tick,ctx.mFrameAlpha,
                motion_detail::tuning(*cfg,false).rate,{strikeTick,strikeCritical,cube,false,grounded});
            if (hit.active && grip == Grip::Reserved) grip = Grip::General;
        } else state.strike.cancel();
        if (out && in) {
            auto const& selected = actor->getCarriedItem();
            bool allowed = animate && !use.active && !special.active && !blockMain && cfg->showArms && !busy && !inspect.actor &&
                !hit.active && !actor->mAttackAnim && !actor->mOAttackAnim && grip != Grip::Reserved &&
                secondary != Grip::Reserved && !item.isNull() && (binding || item.getTypeName().starts_with("minecraft:"));
            clipTime = state.equip.update(tick, ctx.mFrameAlpha, key.slot, key.item,
                selected.isNull() ? -1 : int(selected.getId()), motion_detail::tuning(*cfg,false).rate,
                allowed, out->speed, in->speed, out->length, in->length);
            if (state.equip.phase != Equip::Idle)
                playing = state.equip.phase == Equip::Lower ? out : in;
        } else state.equip = {};
        // Explicit actions own their hands. Keep the background movement
        // clocks current so finishing an action does not restart a stroke.
        bool available=animate && cfg->showArms && !binding && grip!=Grip::Reserved && secondary!=Grip::Reserved;
        bool occupied=busy || playing || inspect.actor || special.active || use.active ||
                      hit.active || mine.active || punch.active || actor->mAttackAnim || actor->mOAttackAnim;
        auto q=state.environment;
        q.dt=dt;
        q.lanternMain=lanternMain;
        q.lanternOff=lanternOff;
        q.disablePhysics=cfg->disableArmPhysics;
        q.water.mainBusy=q.ride.mainBusy=blockMain || occupied || low[0].active;
        q.water.offBusy=q.ride.offBusy=blockOff || occupied || low[1].active;
        q.water.offItem=q.ride.offItem=!other.isNull();
        q.ride.mainItem=!item.isNull();
        auto const mainType=item.isNull()?std::string{}:item.getTypeName();
        q.water.mainId=mainType;
        auto const offType=other.isNull()?std::string{}:other.getTypeName();
        q.water.offId=offType;
        q.dive=state.traversal.current.mode==Traversal::Dive;
        q.flight.swimTrack=q.dive;
        q.flight.suppressWalkSway=!view.sway || riding;
        if (Traversal::water(state.traversal.current.mode)) {
            if (WaterPlayback::suppressSwim(q.water.mainId)) stroke[0]={};
            if (WaterPlayback::suppressSwim(q.water.offId)) stroke[1]={};
        }
        if (lanternMain || lanternOff) {
            auto const& rot=actor->getRotation();
            q.motion.yaw=rot.y;
            q.motion.pitch=rot.x;
            q.motion.jump=state.air.height;
            auto offset=state.gait.sample(ctx.mFrameAlpha,false)*armFrame()[3]-armFrame()[3];
            q.motion.lateral=offset.x;
            q.motion.forward=offset.z;
        }
        ReactionPlayback::Input edge;
        edge.primaryBusy=occupied || !available || blockMain || blockOff;
        edge.offItem=!other.isNull();
        auto reaction=reactions[slot].sample(bankForEquip.get(),tick,ctx.mFrameAlpha,edge);
        world=state.mobility.update(available?bankForEquip.get():nullptr,key,
            other.isNull()?-1:int(other.getId()),tick,ctx.mFrameAlpha,q,stroke,reaction);
        if (bare && !riding && !actor->isGliding() && !immersed &&
            !input.swimming && !input.crawling && !input.climbing && !low[0].active)
            emptyWeight=state.gait.emptyWeight(ctx.mFrameAlpha)*(1.f-stroke[0].weight);
    }
    if (!animate || special.hideHands || (blocking && !special.active) ||
        (!blocking && *actor->mSwingingHand==HandSlot::Offhand &&
         !(use.active && useFrame.left) && !(consume.active && consume.left))) return draw();
    auto profilesNow = profiles::read();
    profiles::Pose tuned{}, tunedOff{};
    if (profilesNow && !profilesNow->empty()) {
        if (!blockMain) tuned = editor::resolve(*profilesNow,item,false);
        if (!blockOff) tunedOff = editor::resolve(*profilesNow,other,true);
    }
    if (secondary == Grip::Reserved || grip == Grip::Reserved) {
        if (busy || (tuned == profiles::Pose{} && tunedOff == profiles::Pose{})) return draw();
        // Unrecognised items keep their own native renderer and grip.
        // Apply only the adjustments explicitly selected in the editor.
        Pass native{actor,*screen.camera.worldMatrixStack,{},item.isNull()?-1:int(item.getId()),false,{},0,{},false};
        native.travel = editor::delta(tuned.arm,{});
        native.itemTravel = native.travel * editor::delta(tuned.item,{});
        native.offTravel = editor::delta(tunedOff.arm,{}) * editor::delta(tunedOff.item,{});
        struct Clear { ~Clear() { current=nullptr; } } clearPass;
        current=&native;
        return draw();
    }
    if (bankForEquip && cfg->showArms) {
        input.climbing = input.swimming = input.crawling = false;
    }
    Frame frame{
        tick, ctx.mFrameAlpha, distance, sprint,
        grip, swing.forFrame(key.actor, tick),
        actor->mOAttackAnim, actor->mAttackAnim, main.mPreviousHeight, main.mHeight, view.sway
    };
    if (playing) frame.previousHeight = frame.height = 1.f;
    Pose motion{}, offMotion{};
    float brace{};
    if (special.active || use.active) {
        motion = right;
        offMotion = left;
    } else if (consume.active) {
        if (consume.left ? blockOff : blockMain) return draw();
    } else if (remaining > 0) {
        if (blockMain) return draw();
        auto const& held = actor->getCarriedItem();
        if (item.isNull() || !item.mItem || held.isNull() || item.getId() != held.getId()) return draw();
        using Animation = SharedTypes::Legacy::UseAnimation;
        auto animation = item.mItem->mUseAnim;
        auto fallbackUse = animation == Animation::Drink ? Use::Drink :
                   (animation == Animation::Eat || item.mItem->isFood()) ? Use::Eat : Use::None;
        if (fallbackUse == Use::None) return draw();
        motion = sampleUse(fallbackUse, item.mItem->getMaxUseDuration(&item), remaining, frame.partial,
                           motion_detail::tuning(*cfg, false).rate);
    } else {
        if (!blockMain) motion = sampleHand(frame, swing, key.actor, *cfg, input, inspect, false, false, &right);
        if (!blockOff && (!other.isNull() || (inspect.actor && cfg->showArms))) {
            auto const& off = hands[HandSlot::Offhand];
            Frame support = frame;
            support.grip = secondary;
            support.previousHeight = off.mPreviousHeight;
            support.height = off.mHeight;
            support.swing = support.previousSwing = 0;
            offMotion = sampleHand(support, {}, key.actor, *cfg, input, inspect, true, true, &left);
            if (other.isNull() && swordInspection(inspect.style)) {
                float u = inspect.progress(frame, motion_detail::tuning(*cfg, false).rate);
                if (u < 1.f)
                    brace = smooth(-motion_detail::inspectPose(inspect.style, u, true).x / .12f);
            }
        }
    }
    Pass pass{actor, *screen.camera.worldMatrixStack, motion, item.isNull() ? -1 : int(item.getId()), !blockMain && cfg->showArms && !item.isNull(), offMotion, brace,
        {{}, brace > 0 ? supportOffset(motion, brace) : glm::vec3{0.f}},
        grip == Grip::Blade || grip == Grip::Pick || grip == Grip::Hammer || grip == Grip::Shovel};
    if (pass.show && item.mItem && (binding || item.getTypeName().starts_with("minecraft:"))) {
        pass.mount = grip == Grip::Blade ? Mount::Sword :
                    pass.sprite || item.mItem->isHandEquipped() ? Mount::Handle :
                    item.mBlock ? Mount::Block : Mount::Flat;
    }
    pass.binding = std::move(binding);
    pass.modelsEnabled = customModel && pass.show;
    if (pass.modelsEnabled) pass.drawBank=meshBank;
    if (attachment && pass.modelsEnabled) {
        pass.attachment = &item;
        pass.attachmentModel = attachment;
        pass.context = &ctx;
    }
    if (remaining > 0 && !item.isNull()) {
        auto const& use = *actor->mItemInUse;
        if (use.mSlot->mContainerId != ContainerID::Offhand && !use.mItem->isNull() &&
            use.mItem->getId() == item.getId() && use.mItem->getAuxValue() == item.getAuxValue()) {
            pass.useTicks = remaining;
            pass.elapsedUse = float(use.getUsedDuration(actor->getEntityContext())) + ctx.mFrameAlpha;
        }
    }
    if (consume.active) {
        pass.consumeVisual=consumption.visual.get();
        pass.consumeLeft=consume.left;
        if (!consume.left && consumption.completed) {
            pass.useTicks=0;
            pass.elapsedUse=item.getTypeName()=="minecraft:honey_bottle" ? 40.f : 32.f;
        }
    }
    pass.actor = key.actor;
    pass.subclient = slot;
    pass.tick = tick;
    // Only after the owning provider has released both hands. Inspections
    // stop immediately on a swing, slot change, item use or ownership change.
    if (inspect.actor && inspect.actor == key.actor && !inspect.offhand && other.isNull() &&
        !busy && !frame.previousSwing && !frame.swing) {
        auto bank = library.load();
        auto u = inspect.progress(frame, motion_detail::tuning(*cfg, false).rate);
        if (bank && u < 1.f) {
            auto clip = bank->clips.find(inspect.clipName());
            if (clip != bank->clips.end() && clip->second.renderable) {
                auto const time = u * clip->second.length;
                if (pass.modelsEnabled) {
                    // Keep the same shoulder, item profile and projection as idle.
                    // The clip already includes the entire motion of both arms.
                    pass.inspectMesh = true;
                    pass.motion = {};
                    auto mainPose = inspection::at(clip->second,time,false);
                    travel = mainPose.arm;
                    pass.itemTravel = mainPose.item;
                    pass.brace = brace = 0.f;
                    if (inspect.usesSupport(time)) {
                        auto id = inspect.prop(time);
                        bool ore = id == "minecraft:diamond_ore";
                        auto support = inspection::at(clip->second,time,true,ore);
                        pass.sleeve = travelSleeve(mainPose.arm,support.arm);
                        pass.brace = brace = 1.f;
                        if (!id.empty()) {
                            propScope.visible = true;
                            pass.prop = propScope.cache.get(*actor,id);
                            pass.context = &ctx;
                            pass.renderer = this;
                            pass.propPose = inspection::propFrame(support.item,ore);
                        }
                    }
                } else {
                    auto raw = clips::rebase(bank->sample(clip->second, time, false), bank->rig.sides[0], false);
                    pass.matrices = clips::frameInspection(raw);
                    pass.authored = true;
                    if (pass.show) pass.gripPose = clips::mountedPose(pass.matrices,pass.sprite);
                    if (pass.show && inspect.usesSupport(time)) {
                        auto off = clips::rebase(bank->sample(clip->second, time, true), bank->rig.sides[1], true);
                        auto support = clips::frameSupport(raw, pass.matrices, off);
                        pass.supportArm = support.arm;
                        pass.sleeve = clips::supportBonePose(pass.matrices.arm, clips::alignSupport(support.arm));
                        if (auto id = inspect.prop(time); support.itemVisible && !id.empty()) {
                            propScope.visible = true;
                            pass.prop = propScope.cache.get(*actor, id);
                            pass.context = &ctx;
                            pass.renderer = this;
                            pass.propPose = clips::supportProp(support, id == "minecraft:diamond_ore");
                        }
                        pass.brace = brace = 1.f;
                    } else pass.brace = brace = 0.f;
                }
            }
        }
    }
    pass.view = &*screen.camera.viewMatrixStack;
    pass.travel = travel;
    if (!pass.inspectMesh) pass.itemTravel = travel;
    pass.offTravel = offTravel;
    auto offArm = offTravel;
    pass.useArmFrame = pass.inspectMesh || (!pass.authored && !blockMain && !brace &&
                       (pass.mount != Mount::Native || item.isNull()));
    if (playing && pass.useArmFrame && !pass.inspectMesh) {
        auto outgoing = equipFrame(bankForEquip->sample(*playing,clipTime,false),palmPosition(armModelFrame()));
        pass.travel = travel * outgoing.arm;
        pass.itemTravel = travel * outgoing.item;
    }
    if (pass.useArmFrame && special.active) {
        pass.special = special;
        auto const& hand = special.hand;
        if (special.left) {
            offArm = offTravel * hand.arm;
            pass.offTravel = offTravel * SpecialRoute::itemFrame(special,other.getTypeName(),false);
            pass.sleeve = travelSleeve(wristMatrix(right)*pass.travel,wristMatrix(left,true)*offArm);
            pass.brace = brace = special.weight;
        } else {
            pass.travel = travel * hand.arm;
            pass.itemTravel = travel * (item.isNull() ? hand.item :
                SpecialRoute::itemFrame(special,item.getTypeName(),customModel));
            if (special.dual && other.isNull()) {
                offArm = offTravel * special.support.arm;
                pass.offTravel = offTravel * special.support.item;
                pass.sleeve = travelSleeve(wristMatrix(right)*pass.travel,wristMatrix(left,true)*offArm);
                pass.brace = brace = special.weight;
                if (!special.supportItem.empty()) {
                    propScope.visible = true;
                    pass.prop = propScope.cache.get(*actor,special.supportItem);
                    pass.context = &ctx;
                    pass.renderer = this;
                    // Stock 3.2d ARROW left-display profile. The native
                    // extruded sprite has a top-left origin.
                    static auto const arrow = offhand::attach({1,.14999999f,-.13999997f,.059999995f,
                        -132,-89,1,.06999999f,.089999974f,-.059999995f});
                    auto arrowGrip = Traversal::pivotGrip(special.support,{-.06999999f,.089999974f,-.059999995f},true);
                    auto model = wristMatrix(left,true) * offTravel * arrowGrip * arrow;
                    pass.propPose = glm::translate(glm::scale(model,glm::vec3{-.6f,-.7f,.6f}),{-8,8,0});
                }
            }
        }
    } else if (pass.useArmFrame && use.active) {
        pass.use=use;
        if (useFrame.left) {
            offArm=offTravel*use.hand.arm;
            pass.offTravel=offTravel*(other.isNull()?use.hand.item:
                Traversal::strikeGrip(use.hand,other.getTypeName(),false,true));
            if (use.dual && item.isNull() && !blockMain) {
                pass.travel=travel*use.support.arm;
                pass.itemTravel=travel*use.support.item;
            }
            if (other.isNull()) {
                pass.sleeve=travelSleeve(wristMatrix(right)*pass.travel,wristMatrix(left,true)*offArm);
                pass.brace=brace=use.weight;
            }
        } else {
            pass.travel=travel*use.hand.arm;
            pass.itemTravel=travel*(item.isNull()?use.hand.item:
                Traversal::strikeGrip(use.hand,item.getTypeName(),customModel));
            if (use.dual && other.isNull() && !blockOff) {
                offArm=offTravel*use.support.arm;
                pass.offTravel=offTravel*use.support.item;
                pass.sleeve=travelSleeve(wristMatrix(right)*pass.travel,wristMatrix(left,true)*offArm);
                pass.brace=brace=use.weight;
                if (!use.supportItem.empty()) {
                    propScope.visible=true;
                    pass.context=&ctx;
                    pass.renderer=this;
                    pass.prop=propScope.cache.get(*actor,use.supportItem);
                    pass.propPose=flintPose(wristMatrix(left,true)*pass.offTravel);
                }
            }
        }
    } else if (pass.useArmFrame && !busy && !inspect.actor) {
        if (mine.active) {
            pass.motion = right;
            pass.travel = travel * mine.hand.arm;
            pass.itemTravel = travel * (item.isNull() || customModel ? mine.hand.item :
                Traversal::toolGrip(mine.hand,item.getTypeName()));
            if (mine.brace > 0 && other.isNull() && !blockOff) {
                pass.sleeve = travelSleeve(wristMatrix(right)*pass.travel,
                                           wristMatrix(left,true)*offTravel*mine.support.arm);
                pass.brace = brace = mine.brace;
            }
        } else if (hit.active) {
            pass.motion = right;
            pass.travel = travel * hit.hand.arm;
            pass.itemTravel = travel * Traversal::strikeGrip(hit.hand,item.getTypeName(),customModel);
            if (hit.dual && other.isNull() && !blockOff) {
                pass.sleeve = travelSleeve(wristMatrix(right)*pass.travel,
                                           wristMatrix(left,true)*offTravel*hit.support.arm);
                pass.brace = brace = hit.weight;
            }
        } else if (punch.active) {
            pass.motion = right;
            pass.travel = travel * punch.travel;
        }
        bool free = !hit.active && !mine.active && !punch.active && !playing && !frame.swing && !frame.previousSwing;
        if (free && low[0].active && stroke[0].weight == 0) {
            pass.travel = pass.itemTravel = armFrame() * low[0].arm * glm::inverse(armFrame());
        } else if (free && stroke[0].weight > 0) {
            auto const& gripFrame = stroke[0].hand;
            pass.travel = Traversal::blend(travel,gripFrame.arm,stroke[0].weight);
            pass.itemTravel = Traversal::blend(travel,gripFrame.item,stroke[0].weight);
            // Rotation blending changes the translation needed to keep the wrist fixed.
            auto contact = glm::vec4(palmPosition(armModelFrame()),1.f);
            pass.itemTravel[3] += pass.travel*contact - pass.itemTravel*contact;
        }
        if (!hit.active && low[1].active && stroke[1].weight == 0 && !blockOff) {
            offArm = pass.offTravel = armFrame(true) * low[1].arm * glm::inverse(armFrame(true));
            if (other.isNull()) {
                pass.offTravel[3].y -= low[1].drop/16.f;
                pass.sleeve = travelSleeve(wristMatrix(pass.motion)*pass.travel,wristMatrix(left,true)*pass.offTravel);
                pass.brace = brace = 1.f;
            }
        } else if (!hit.active && stroke[1].weight > 0 && !blockOff) {
            auto const& gripFrame = stroke[1].hand;
            auto support = Traversal::blend(offTravel,gripFrame.arm,stroke[1].weight);
            offArm = support;
            pass.offTravel = Traversal::blend(offTravel,gripFrame.item,stroke[1].weight);
            if (other.isNull()) {
                support[3].y -= 1.f-stroke[1].weight;
                pass.sleeve = travelSleeve(wristMatrix(pass.motion)*pass.travel,wristMatrix(left,true)*support);
                pass.brace = brace = 1.f;
            }
        }
    }
    if (consume.active && pass.useArmFrame) {
        if (consume.left) {
            offArm=consume.hand.arm;
            pass.offTravel=consume.hand.item;
        }
        else {
            pass.travel=consume.hand.arm;
            pass.itemTravel=consume.hand.item;
        }
    }
    if (pass.useArmFrame && emptyWeight > 0)
        pass.travel = emptyArmTravel(pass.travel,emptyWeight);
    if (pass.useArmFrame && !pass.authored && !pass.inspectMesh && !inspect.actor && !pass.binding) {
        pass.hideMain=world.hideMain;
        pass.hideOff=world.hideOff;
        if (lanternMain) {
            LanternMotion::apply(pass.travel,pass.itemTravel,world.lantern[0],false,world.tuning[0]);
            if (brace>0 && other.isNull() && stroke[1].weight>0) {
                auto support=offArm;
                support[3].y-=1.f-stroke[1].weight;
                pass.sleeve=travelSleeve(wristMatrix(pass.motion)*pass.travel,wristMatrix(left,true)*support);
            }
        }
        if (lanternOff)
            LanternMotion::apply(offArm,pass.offTravel,world.lantern[1],true,world.tuning[1]);
        if (world.hideOff && !other.isNull() && stroke[1].weight>0 && !brace) {
            pass.sleeve=travelSleeve(wristMatrix(pass.motion)*pass.travel,wristMatrix(left,true)*offArm);
            pass.brace=brace=1.f;
        }
    }
    if (tuned != profiles::Pose{}) {
        auto arm = editor::delta(tuned.arm,glm::vec3{armFrame()[3]});
        auto itemAdjust = editor::delta(tuned.item,palmPosition(armModelFrame()));
        if (pass.authored) {
            pass.matrices.arm = arm * pass.matrices.arm;
            pass.matrices.item = arm * pass.matrices.item * itemAdjust;
        } else {
            pass.travel = arm * pass.travel;
            pass.itemTravel = arm * pass.itemTravel * itemAdjust;
        }
    }
    if (tunedOff != profiles::Pose{}) {
        auto adjustment = editor::delta(tunedOff.arm,glm::vec3{armFrame(true)[3]});
        pass.offTravel = adjustment * pass.offTravel * editor::delta(tunedOff.item,{});
        offArm = adjustment * offArm;
    }
    if (pass.useArmFrame && !other.isNull() && (!busy || consume.active) && !inspect.actor && !blockOff &&
        cfg->showArms && !pass.authored && !pass.binding && !pass.brace) {
        auto id = other.getTypeName();
        auto banks = thirdBank(id,cfg->items3D);
        if (id=="minecraft:lodestone_compass") id="minecraft:compass";
        if (banks && third::allowed(cfg->enableMod,true,view.owner,false,bool(items::lookup(id)),id)) {
            auto profile = banks->profiles.find(id);
            if (profile != banks->profiles.end()) {
                auto off = wristMatrix(pass.other,true);
                pass.sleeve = travelSleeve(wristMatrix(pass.motion)*pass.travel,off*offArm);
                pass.brace = brace = 1.f;
                pass.offId = other.getId();
                pass.offAux = other.getAuxValue();
                pass.offModel = off * pass.offTravel * profile->second;
                pass.offBank = std::move(banks);
            }
        }
    }
    // The first-person controller can hide even an empty slot. Request
    // the skin and sleeve explicitly after held-item transforms are set.
    if (item.isNull() && !blockMain) pass.show = true;
    // The baked mesh and the skin already share the sampled wrist motion.
    // Keep Bedrock's additional attack rotation out of this draw alone.
    pass.ownsAttack = pass.useArmFrame && (hit.active || mine.active || punch.active || special.active || use.active || consume.active);
    ArmVisibility playerVisible(*actor->mMolangVariables, pass.show, brace, pass.sleeve, pass.gripPose, pass.ownsAttack);
    struct Reset {
        ~Reset() { current = nullptr; }
    } reset;
    pass.playerVisibility=&playerVisible;
    current = &pass;
    draw();
    // A last bite can empty the inventory slot before the end clip.
    // Only supply a missing first-person draw if the arm rendered and the
    // native main-hand item callback did not run. Never change the slot.
    if (pass.consumeVisual && !pass.consumeLeft && !pass.consumeDrawn && pass.hasPalm &&
        !pass.consumeVisual->isNull() && main.mItem->isNull())
        renderItem(ctx,*actor,*pass.consumeVisual,false,ItemContextFlags::FirstPersonPass,false,true);
}

bool drawLeftProp(BaseActorRenderContext& ctx,int tick,std::string_view id);

LL_TYPE_INSTANCE_HOOK(ArmModel, ll::memory::HookPriority::Normal, DataDrivenModel,
    &DataDrivenModel::render, void, std::shared_ptr<::DataDrivenRenderer> renderer,
    ::ActorRenderData& data, ::Vec3 const& position, ::Vec3 const& camera) {
    third::Scope uiScope(third::ui,data.mIsInUI);
    auto draw = [&] { origin(std::move(renderer), data, position, camera); };
    if (!current || data.mIsInUI || current->applied) return draw();
    bool isItem = bool(data.mItemStack);
    if (isItem) {
        if ((data.mActor && data.mActor != current->player) || data.mItemStack->isNull() ||
            data.mItemStack->getId() != current->mainId) return draw();
    } else if (data.mActor != current->player) return draw();
    if (!isItem && current->mount != Mount::Native && !current->stack.stack->empty()) {
        current->palm = palmPosition(current->useArmFrame ? armModelFrame() : *current->stack.getTop()._m);
        current->hasPalm = true;
    }
    bool separate = !isItem && &data.mVariables != &*current->player->mMolangVariables;
    auto itemPose = separate ? current->gripPose : clips::ItemBonePose{};
    auto sleeve = current->sleeve;
    if (separate && current->show && current->authored && !current->stack.stack->empty()) {
        // A separate player variable map can use the actual pre-animation
        // model orientation, including the current view's idle sway.
        auto const& frame = *current->stack.getTop()._m;
        auto model = glm::mat3(frame);
        if (glm::determinant(model) > 1.e-7f) {
            for (int axis = 0; axis != 3; ++axis) model[axis] = glm::normalize(model[axis]);
            itemPose = clips::mountedPose(current->matrices,current->sprite,model);
            if (current->brace > 0) {
                auto off = clips::alignSupport(current->supportArm, model, glm::vec3(frame[3]));
                sleeve = clips::supportBonePose(current->matrices.arm, off, model, glm::vec3(frame[3]));
            }
        }
    }
    ArmVisibility visible(data.mVariables, separate && current->show, separate ? current->brace : 0.f,
                          sleeve, itemPose, separate && current->ownsAttack);
    if (current->authored) {
        drawWithMatrix(current->stack, isItem ? current->matrices.item : current->matrices.arm,
                       current->applied, draw);
        // Keep the first-person projection active and draw at most once.
        // No writes to the actor, either hand slot or the hotbar.
        if (!isItem && current->prop && !current->stack.stack->empty()) {
            auto const* prop = std::exchange(current->prop, nullptr);
            auto scope = current->stack.push(false);
            *current->stack.getTop()._m = current->propPose;
            current->applied = true;
            current->renderer->renderItem(*current->context, *current->player, *prop, true,
                ItemContextFlags::FirstPersonPass, true, false);
            current->applied = false;
        }
        return;
    }
    auto motion = wristMatrix(current->motion) * current->travel;
    if (!isItem && current->useArmFrame && !current->stack.stack->empty()) {
        auto scope = current->stack.push(false);
        current->cameraFrame = current->view->stack->empty() ? cameraOrigin() :
                               armToWorld(*current->view->getTop()._m);
        *current->stack.getTop()._m = current->cameraFrame * motion * armModelFrame();
        struct Reset { ~Reset() { current->applied = false; } } reset;
        current->applied = true;
        // This client batches attachables into the player draw. Let the
        // original show through whenever the wrist replacement is unavailable.
        if (current->attachment && drawAttachment(*current)) {
            current->playerVisibility->replaceAttachment();
            if (separate) visible.replaceAttachment();
        }
        draw();
        if ((current->inspectMesh || current->special.active || current->use.active) && current->prop) {
            auto const* prop = std::exchange(current->prop,nullptr);
            auto propScope = current->stack.push(false);
            auto& frame = *current->stack.getTop()._m;
            frame = current->cameraFrame * current->propPose;
            auto id = prop->getTypeName();
            if (id == "minecraft:diamond" || id == "minecraft:flint") {
                if ((current->modelsEnabled || id=="minecraft:diamond") &&
                    drawLeftProp(*current->context,current->tick,id)) return;
                // A native extruded sprite has its origin at the top left.
                frame = glm::translate(glm::scale(frame,glm::vec3{-.6f,-.7f,.6f}),{-8,8,0});
            }
            current->renderer->renderItem(*current->context,*current->player,*prop,true,
                ItemContextFlags::FirstPersonPass,true,false);
        }
        return;
    }
    drawWithMatrix(current->stack, motion, current->applied, draw);
}


bool drawLeftProp(BaseActorRenderContext& ctx,int tick,std::string_view id) {
    auto banks = thirdMeshes.load();
    if (!banks) return false;
    auto gem = banks->left.find(id);
    return gem != banks->left.end() && models::draw(ctx,gem->second,tick);
}

LL_TYPE_INSTANCE_HOOK(HeldItem, ll::memory::HookPriority::Normal, ItemInHandRenderer,
    &ItemInHandRenderer::renderItem, void, ::BaseActorRenderContext& ctx, ::Actor& actor,
    ::ItemStack const& incoming, bool json, ::ItemContextFlags flags, bool asIs, bool main) {
    third::Scope itemScope(third::item);
    if (!current && (!asIs || (json && main && !incoming.isNull() && third::spear(incoming.getTypeName()))) &&
        drawThird(ctx,actor,incoming,flags,main,itemScope.outer)) return;
    if (!current || current->applied || &actor != current->player ||
        (unsigned(flags) & unsigned(ItemContextFlags::UIPass)) ||
        &*ctx.mScreenContext.camera.worldMatrixStack != &current->stack)
        return origin(ctx, actor, incoming, json, flags, asIs, main);
    if (itemScope.outer && (main ? current->hideMain : current->hideOff)) return;
    bool replacement=current->consumeVisual && main!=current->consumeLeft && itemScope.outer;
    auto const& item=replacement?*current->consumeVisual:incoming;
    if (replacement) {
        current->consumeDrawn=true;
        if (item.isNull()) return;
    }
    auto draw = [&] { origin(ctx, actor, item, json, flags, asIs, main); };
    if (!main && itemScope.outer && current->offBank && !item.isNull() &&
        item.getId()==current->offId && item.getAuxValue()==current->offAux &&
        !(unsigned(flags)&unsigned(ItemContextFlags::Glint)) &&
        !current->stack.stack->empty() && !current->view->stack->empty()) {
        auto const& bank = current->offBank->left;
        auto id = item.getTypeName();
        if (id=="minecraft:lodestone_compass") id="minecraft:compass";
        auto model = bank.find(id);
        if (model!=bank.end()) {
            auto camera = armToWorld(*current->view->getTop()._m);
            if (drawDisplay(ctx,actor,item,bank,model,id,false,0,camera*current->offModel)) return;
        }
    }
    if (main && !item.isNull() && item.getId() == current->mainId) {
        if (current->special.hideItem && !current->special.left) return;
        auto motion = current->authored ? current->matrices.item : wristMatrix(current->motion) * current->itemTravel;
        if (current->useArmFrame) motion = current->cameraFrame * motion;
        if (current->hasPalm && !current->stack.stack->empty()) {
            auto scope = current->stack.push(false);
            auto& frame = *current->stack.getTop()._m;
            if (current->useArmFrame && current->modelsEnabled && !current->view->stack->empty()) {
                if (auto const& bank = current->drawBank) {
                    std::string id(item.getTypeName());
                    if (id=="minecraft:lodestone_compass") id="minecraft:compass";
                    auto it = bank->find(id);
                    if (it != bank->end()) {
                        models::VariantState state;
                        state.remaining=current->useTicks;
                        state.elapsed=current->elapsedUse;
                        if (id=="minecraft:axolotl_bucket") state.axolotlVariant=models::axolotlVariant(item);
                        bool potion=id=="minecraft:potion" || id=="minecraft:splash_potion" ||
                                    id=="minecraft:lingering_potion";
                        if (potion || id=="minecraft:bed" || id=="minecraft:banner" || id=="minecraft:suspicious_stew")
                            state.aux=item.getAuxValue();
                        if (item.mItem && (id=="minecraft:compass" || id=="minecraft:recovery_compass"))
                            state.compassFrame=item.mItem->getAnimationFrameFor(current->player,false,&item,true);
                        if (item.mItem && id=="minecraft:fishing_rod")
                            state.cast=item.mItem->getAnimationFrameFor(current->player,false,&item,true)==1;
                        if (auto key=models::variantKey(id,state,*bank); !key.empty()) {
                            auto variant=bank->find(key);
                            if (variant!=bank->end()) it=variant;
                        }
                        // The local item display and profile are baked in model pixels.
                        static auto const hand = glm::translate(
                            Traversal::gripFrame(false),glm::vec3{.04f,.14f,-.11f}*16.f);
                        frame = motion * hand;
                        auto tint=potion ? models::potionRgb(state.aux) : 0xffffffu;
                        if (models::draw(ctx,it->second,current->tick,tint)) {
                            if (id=="minecraft:mace" && item.isEnchanted()) {
                                auto layer=[&](char const* key) {
                                    auto entry=bank->find(key);
                                    if (entry!=bank->end()) models::draw(ctx,entry->second,current->tick);
                                };
                                layer("minecraft:mace#mace_other_enchanted_3d");
                                if (EnchantUtils::hasEnchant(Enchant::Type::Density,item))
                                    layer("minecraft:mace#mace_density_3d");
                                if (EnchantUtils::hasEnchant(Enchant::Type::Breach,item))
                                    layer("minecraft:mace#mace_breach_3d");
                                if (EnchantUtils::hasEnchant(Enchant::Type::WindBurst,item))
                                    layer("minecraft:mace#mace_wind_burst_3d");
                            }
                            return;
                        }
                    }
                }
            }
            if (current->useArmFrame && current->mount == Mount::Flat && !json && !asIs) {
                frame = motion * legacySpriteFrame();
            } else {
                frame = heldFrame(motion, current->palm, current->mount);
                if (current->useArmFrame && current->mount == Mount::Flat && json && asIs && item.mItem) {
                    auto transform = item.mItem->getItemTransform(ItemTransformType::FirstPersonRightHand,1.f);
                    frame = componentFrame(motion, *transform._m, frame);
                }
            }
            struct Reset { ~Reset() { current->applied = false; } } reset;
            current->applied = true;
            if (auto const& b = current->binding; b && b->id == item.getTypeName()) {
                auto socket = glm::translate(motion,current->palm);
                // A custom renderer may replace the normal draw. Leave the
                // native frame intact if it declines or has already unloaded.
                items::Draw pose(*b,current->subclient,current->actor,current->tick,
                                 current->authored,socket,socket * b->transform);
                return draw();
            }
            return draw();
        }
        return drawWithMatrix(current->stack, motion, current->applied, draw);
    }
    auto pose = main ? current->motion : current->other;
    drawWithMatrix(current->stack, wristMatrix(pose,!main) * (main ? current->travel : current->offTravel),
                   current->applied, draw);
}

class Mod {
    uses::Hooks useHooks;
    bool swing{}, arm{}, held{}, first{}, environment{};
public:
    static Mod& instance() {
        static Mod mod;
        return mod;
    }
    bool load() {
        ll::mod::NativeMod::current()->getLogger().info("fABsPunchy " PUNCHY_BUILD " | Starting first-person animations");
        return true;
    }
    bool enable() {
        if (enabled) return true;
        if (!settings::start(ll::mod::NativeMod::current()->getConfigDir()))
            ll::mod::NativeMod::current()->getLogger().warn("Some settings are unavailable");
        auto& mod = *ll::mod::NativeMod::current();
        try {
            auto path = mod.getConfigDir() / "first";
            if (std::filesystem::exists(path / "index.json")) {
                auto bank = std::make_shared<clips::Bank>(clips::Bank::read(path));
                mod.getLogger().info("Loaded {} first-person clips, {} keys", bank->clips.size(), bank->keys);
                library.store(std::move(bank));
            }
        } catch (std::exception const& e) {
            mod.getLogger().warn("Animation cache unavailable. Keeping built-in motion. {}", e.what());
        }
        try {
            auto path = mod.getConfigDir() / "held.bin";
            if (std::filesystem::exists(path)) {
                auto data = std::make_shared<models::Library>(models::read(path));
                mod.getLogger().info("Loaded {} held item models", data->size());
                meshes.store(std::move(data));
            }
        } catch (std::exception const& e) {
            mod.getLogger().warn("Keeping native item models. {}",e.what());
        }
        loadThird(mod);
        loadLanterns(mod);
        if (epicOwner() == Owner::Legacy) {
            ll::mod::NativeMod::current()->getLogger().info(
                "First-person motion paused. This Epic Fight version does not report combat mode.");
        }
        if (editor::start(mod.getConfigDir()) && useHooks.enable() &&
            (swing = swing || ObserveSwing::hook() >= 0) &&
            (environment = environment || ObserveEnvironment::hook() >= 0) &&
            (arm = arm || ArmModel::hook() >= 0) &&
            (held = held || HeldItem::hook() >= 0) &&
            (first = first || FirstPerson::hook() >= 0)) {
            keyboard = ll::event::EventBus::getInstance().emplaceListener<ll::event::KeyInputEvent>(onKey);
            enabled = true;
            return true;
        }
        bool clean = disable();
        ll::mod::NativeMod::current()->getLogger().error("First-person hooks failed. Rollback complete = {}", clean);
        return false;
    }
    bool disable() {
        enabled = false;
        bool usesStopped=useHooks.disable();
        library.store(nullptr);
        meshes.store(nullptr);
        thirdMeshes.store(nullptr);
        lanternMeshes.store(nullptr);
        listening = false;
        taps = 0;
        if (keyboard && ll::event::EventBus::getInstance().removeListener(keyboard)) keyboard.reset();
        if (first && FirstPerson::unhook()) first = false;
        if (held && HeldItem::unhook()) held = false;
        if (arm && ArmModel::unhook()) arm = false;
        if (environment && ObserveEnvironment::unhook()) environment = false;
        if (swing && ObserveSwing::unhook()) swing = false;
        std::lock_guard lock(swingMutex);
        slots = {};
        reactions = {};
        for (auto& prop : props) prop.clear();
        bool editorStopped = editor::stop();
        return settings::stop() && usesStopped && editorStopped && !keyboard && !first && !held && !arm && !swing && !environment;
    }
};
} // namespace client
} // namespace punchy

LL_REGISTER_MOD(punchy::client::Mod, punchy::client::Mod::instance());
