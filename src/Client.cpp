#include "Transform.h"
#include "ClipView.h"
#include "ActionClips.h"
#include <memory>
#include "Providers.h"
#include "Timeline.h"
#include "Settings.h"
#include "Gesture.h"
#include "GroundMotion.h"
#include "AirMotion.h"
#include <chrono>
#include "mc/world/level/BlockSource.h"
#include "mc/world/level/block/Block.h"
#include "Equip.h"
#include "Traversal.h"
#include "Crawl.h"
#include "BarePunch.h"
#include "Mining.h"
#include "ItemBridge.h"
#include "HeldModels.h"
#include "ThirdPerson.h"
#include "mc/client/world/actor/animation/ClientAnimationComponent.h"
#include "mc/world/actor/animation/BoneOrientation.h"
#include "mc/world/actor/SkeletalHierarchyIndex.h"
#include "ItemVariants.h"
#include "ItemAppearance.h"
#include "mc/world/item/enchanting/EnchantUtils.h"
#include "StrikePlayback.h"
#include "mc/deps/shared_types/v1_26_20/block/MaterialType.h"
#include "mc/world/phys/HitResult.h"
#include "LookMotion.h"
#include "InspectProp.h"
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
    Crawl crawl{};
    BarePunch punch{};
    Mining mining{};
    MiningInput miningInput{};
    StrikePlayback strike{};
    StrikeRecharge recharge{};
    bool attackEvent{}, critical{};
    std::chrono::steady_clock::time_point lastFrame{};
    bool slime{};
    Equip equip{};
    int motionTick{-1};
    float animationSpeed{};
    void syncSpeed(float speed) {
        if (animationSpeed == speed) return;
        animationSpeed = speed;
        inspection.cancel();
        strike.cancel();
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
    ~ArmVisibility() {
        for (auto id : {attackPose, grip, support, x, y, z, lx, ly, lz, rx, ry, rz, dx, dy, dz}) {
            if (id != MolangVariableIndex::Unknown) variables.setMolangVariable(id, MolangScriptArg(0.f));
        }
    }
};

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
    bool ownsAttack{};
    MatrixStack* view{};
    glm::mat4 cameraFrame{1};
    items::Handle binding{};
    bool modelsEnabled{};
    int useTicks{-1};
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
        actor->isSpectator() || actor->isBlocking() || *actor->mSwingingHand == HandSlot::Offhand) {
        std::lock_guard lock(swingMutex);
        slots[slot] = {};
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
    };
    if (!cfg->enableMod) { clear(); return draw(); }
    auto const& hands = *mHandAnimationState;
    auto const& main = hands[HandSlot::Mainhand];
    auto const& other = *hands[HandSlot::Offhand].mItem;
    auto const& item = *main.mItem;
    using Scope = settings::Config::Scope;
    auto rule = item.isNull() ? Scope::None : cfg->exclusion(item.getTypeName());
    auto offRule = other.isNull() ? Scope::None : cfg->exclusion(other.getTypeName());
    bool blockMain = rule != Scope::None;
    bool blockOff = offRule != Scope::None;
    if (rule == Scope::Both || offRule == Scope::Both || (blockMain && (blockOff || other.isNull()))) {
        clear();
        return draw();
    }
    auto key = selection(*actor, item);
    int tick = actor->mTickCount;
    auto view = viewFor(slot, key.actor, tick);
    int remaining = actor->getItemUseDuration();
    auto grip = item.isNull() ? Grip::Fist : gripFor(item.getTypeName());
    auto binding = cfg->items3D && !blockMain && !item.isNull() && cfg->showArms &&
                   (view.owner == Owner::Standalone || view.owner == Owner::Build || view.owner == Owner::Idle)
                       ? items::lookup(item.getTypeName()) : nullptr;
    if (binding) grip = binding->grip;
    auto meshBank = cfg->items3D && !binding && !blockMain && cfg->showArms && !item.isNull() &&
                    (view.owner == Owner::Standalone || view.owner == Owner::Build || view.owner == Owner::Idle)
                    ? meshes.load() : nullptr;
    bool customModel = meshBank && (meshBank->contains(item.getTypeName()) ||
        (item.getTypeName()=="minecraft:lodestone_compass" && meshBank->contains("minecraft:compass")));
    // Only replace idle special items where the local pack supplies a model.
    // Zoom, charged attacks and all other special uses keep the native pass.
    if (customModel && grip == Grip::Reserved && !remaining) grip = Grip::General;
    auto secondary = other.isNull() ? Grip::Fist : gripFor(other.getTypeName());
    auto down = [&](int key, unsigned bit) {
        return key && ((pressed & bit) || (focused && (GetAsyncKeyState(key) & 0x8000)));
    };
    float emptyWeight{};
    BarePunch::Pose punch;
    Mining::Pose mine;
    StrikePlayback::Pose hit;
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
    auto bankForEquip = library.load();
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
        if (state.selected.actor != key.actor || state.selected.dimension != key.dimension || tick < state.lastTick)
            state = {};
        animate = state.enter(view.owner, key, tick);
        state.syncSpeed(cfg->animationSpeed);
        auto carried = selection(*actor,actor->getCarriedItem());
        state.recharge.observe(carried,tick);
        inspect = state.inspection.update(view.owner, key, other.isNull() ? -1 : int(other.getId()), tick,
            blockMain ? Grip::Fist : grip, blockOff ? Grip::Fist : secondary,
            down(cfg->inspectKey, 1), down(cfg->inspectOldKey, 2),
            !remaining && focused && !actor->mAttackAnim && !actor->mOAttackAnim, down(cfg->inspectReworkKey, 4),
            grip == Grip::General ? item.getTypeName() : "",
            secondary == Grip::General ? other.getTypeName() : "");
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
                           !actor->isSneaking() && !actor->isGliding() && !actor->isInWater() && !remaining;
            bool wet = overlay && cfg->enableSwimAnimation && actor->isInWater();
            bool support = wet && supportedInWater(*actor);
            Traversal::Input motionInput{
                forward,side,delta.y,grounded,jump,input.climbing && cfg->enableClimbAnimation,
                wet,immersed && cfg->enableSwimAnimation,support,input.swimming,sprint,
                blockMain || remaining > 0 || bool(actor->mAttackAnim) || bool(actor->mOAttackAnim),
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
        if (view.sway && !riding && !remaining && animate) {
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
        if (remaining > 0 || blockMain) state.swing = {};
        swing = state.swing;
        bool bare = animate && !blockMain && !remaining && item.isNull() && !inspect.actor;
        if (bare && !riding && !actor->isGliding() && !immersed &&
            !input.swimming && !input.crawling && !input.climbing && !low[0].active) {
            emptyWeight = state.gait.emptyWeight(ctx.mFrameAlpha) * (1.f - stroke[0].weight);
        }
        punch = state.punch.update(bankForEquip.get(),bare ? swing : Swing{},key.actor,tick,
                                   ctx.mFrameAlpha,motion_detail::tuning(*cfg,false).rate);
        // Bedrock emits repeated Mine swings during one destruction gesture.
        // Only the visual track is routed here. Native attacks keep priority.
        bool digging = focused && actor->mDestroyingBlock;
        bool miningEvent = swing.actor == key.actor && swing.action == Action::Mine;
        bool attacking = state.attackEvent && swing.actor == key.actor && swing.action == Action::Swing;
        bool canMine = animate && focused && !blockMain && !remaining && !inspect.actor &&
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
        if (((attacking && !digging) || swordMining) && animate && !blockMain && !remaining && !inspect.actor &&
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
            bool allowed = animate && !blockMain && cfg->showArms && !remaining && !inspect.actor &&
                !hit.active && !actor->mAttackAnim && !actor->mOAttackAnim && grip != Grip::Reserved &&
                secondary != Grip::Reserved && !item.isNull() && (binding || item.getTypeName().starts_with("minecraft:"));
            clipTime = state.equip.update(tick, ctx.mFrameAlpha, key.slot, key.item,
                selected.isNull() ? -1 : int(selected.getId()), motion_detail::tuning(*cfg,false).rate,
                allowed, out->speed, in->speed, out->length, in->length);
            if (state.equip.phase != Equip::Idle)
                playing = state.equip.phase == Equip::Lower ? out : in;
        } else state.equip = {};
    }
    if (!animate) return draw();
    auto profilesNow = profiles::read();
    profiles::Pose tuned{}, tunedOff{};
    if (profilesNow && !profilesNow->empty()) {
        if (!blockMain) tuned = editor::resolve(*profilesNow,item,false);
        if (!blockOff) tunedOff = editor::resolve(*profilesNow,other,true);
    }
    if (secondary == Grip::Reserved || grip == Grip::Reserved) {
        if (remaining || (tuned == profiles::Pose{} && tunedOff == profiles::Pose{})) return draw();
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
    if (remaining > 0) {
        if (blockMain) return draw();
        auto const& held = actor->getCarriedItem();
        if (item.isNull() || !item.mItem || held.isNull() || item.getId() != held.getId()) return draw();
        using Animation = SharedTypes::Legacy::UseAnimation;
        auto animation = item.mItem->mUseAnim;
        auto use = animation == Animation::Drink ? Use::Drink :
                   (animation == Animation::Eat || item.mItem->isFood()) ? Use::Eat : Use::None;
        if (use == Use::None) return draw();
        motion = sampleUse(use, item.mItem->getMaxUseDuration(&item), remaining, frame.partial,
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
    if (remaining > 0) pass.useTicks = remaining;
    pass.actor = key.actor;
    pass.subclient = slot;
    pass.tick = tick;
    // Only after the owning provider has released both hands. Inspections
    // stop immediately on a swing, slot change, item use or ownership change.
    if (inspect.actor && inspect.actor == key.actor && !inspect.offhand && other.isNull() &&
        !remaining && !frame.previousSwing && !frame.swing) {
        auto bank = library.load();
        auto u = inspect.progress(frame, motion_detail::tuning(*cfg, false).rate);
        if (bank && u < 1.f) {
            auto clip = bank->clips.find(inspect.clipName());
            if (clip != bank->clips.end() && clip->second.renderable) {
                auto const time = u * clip->second.length;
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
    pass.view = &*screen.camera.viewMatrixStack;
    pass.itemTravel = pass.travel = travel;
    pass.offTravel = offTravel;
    pass.useArmFrame = !pass.authored && !blockMain && !brace &&
                       (pass.mount != Mount::Native || item.isNull());
    if (playing && pass.useArmFrame) {
        auto outgoing = equipFrame(bankForEquip->sample(*playing,clipTime,false),palmPosition(armModelFrame()));
        pass.travel = travel * outgoing.arm;
        pass.itemTravel = travel * outgoing.item;
    }
    if (pass.useArmFrame && !remaining && !inspect.actor) {
        if (mine.active) {
            pass.motion = right;
            pass.travel = travel * mine.hand.arm;
            pass.itemTravel = travel * (item.isNull() || customModel ? mine.hand.item :
                Traversal::toolGrip(mine.hand,item.getTypeName()));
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
            pass.offTravel = armFrame(true) * low[1].arm * glm::inverse(armFrame(true));
            if (other.isNull()) {
                pass.offTravel[3].y -= low[1].drop/16.f;
                pass.sleeve = travelSleeve(wristMatrix(pass.motion)*pass.travel,wristMatrix(left,true)*pass.offTravel);
                pass.brace = brace = 1.f;
            }
        } else if (!hit.active && stroke[1].weight > 0 && !blockOff) {
            auto const& gripFrame = stroke[1].hand;
            auto support = Traversal::blend(offTravel,gripFrame.arm,stroke[1].weight);
            pass.offTravel = Traversal::blend(offTravel,gripFrame.item,stroke[1].weight);
            if (other.isNull()) {
                support[3].y -= 1.f-stroke[1].weight;
                pass.sleeve = travelSleeve(wristMatrix(pass.motion)*pass.travel,wristMatrix(left,true)*support);
                pass.brace = brace = 1.f;
            }
        }
    }
    if (pass.useArmFrame && emptyWeight > 0)
        pass.travel = emptyArmTravel(pass.travel,emptyWeight);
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
        pass.offTravel = editor::delta(tunedOff.arm,glm::vec3{armFrame(true)[3]}) *
                         pass.offTravel * editor::delta(tunedOff.item,{});
    }
    // The first-person controller can hide even an empty slot. Request
    // the skin and sleeve explicitly after held-item transforms are set.
    if (item.isNull() && !blockMain) pass.show = true;
    // The baked mesh and the skin already share the sampled wrist motion.
    // Keep Bedrock's additional attack rotation out of this draw alone.
    pass.ownsAttack = pass.useArmFrame && (hit.active || mine.active || punch.active);
    ArmVisibility playerVisible(*actor->mMolangVariables, pass.show, brace, pass.sleeve, pass.gripPose, pass.ownsAttack);
    struct Reset {
        ~Reset() { current = nullptr; }
    } reset;
    current = &pass;
    draw();
}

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
        return draw();
    }
    drawWithMatrix(current->stack, motion, current->applied, draw);
}

#include "ThirdPerson.inl"

LL_TYPE_INSTANCE_HOOK(HeldItem, ll::memory::HookPriority::Normal, ItemInHandRenderer,
    &ItemInHandRenderer::renderItem, void, ::BaseActorRenderContext& ctx, ::Actor& actor,
    ::ItemStack const& item, bool json, ::ItemContextFlags flags, bool asIs, bool main) {
    third::Scope itemScope(third::item);
    if (!current && !asIs && drawThird(ctx,actor,item,flags,main,itemScope.outer)) return;
    auto draw = [&] { origin(ctx, actor, item, json, flags, asIs, main); };
    if (!current || current->applied || &actor != current->player ||
        (unsigned(flags) & unsigned(ItemContextFlags::UIPass)) ||
        &*ctx.mScreenContext.camera.worldMatrixStack != &current->stack) return draw();
    if (main && !item.isNull() && item.getId() == current->mainId) {
        auto motion = current->authored ? current->matrices.item : wristMatrix(current->motion) * current->itemTravel;
        if (current->useArmFrame) motion = current->cameraFrame * motion;
        if (current->hasPalm && !current->stack.stack->empty()) {
            auto scope = current->stack.push(false);
            auto& frame = *current->stack.getTop()._m;
            if (current->useArmFrame && current->modelsEnabled && !current->view->stack->empty()) {
                if (auto bank = meshes.load()) {
                    std::string id(item.getTypeName());
                    if (id=="minecraft:lodestone_compass") id="minecraft:compass";
                    auto it = bank->find(id);
                    if (it != bank->end()) {
                        models::VariantState state;
                        state.remaining=current->useTicks;
                        if (id=="minecraft:axolotl_bucket") state.axolotlVariant=models::axolotlVariant(item);
                        bool potion=id=="minecraft:potion" || id=="minecraft:splash_potion" ||
                                    id=="minecraft:lingering_potion";
                        if (potion || id=="minecraft:bed" || id=="minecraft:banner" || id=="minecraft:suspicious_stew")
                            state.aux=item.getAuxValue();
                        if (item.mItem && (id=="minecraft:compass" || id=="minecraft:recovery_compass"))
                            state.compassFrame=item.mItem->getAnimationFrameFor(current->player,false,&item,true);
                        if (item.mItem && id=="minecraft:fishing_rod")
                            state.cast=item.mItem->getAnimationFrameFor(current->player,false,&item,true)==1;
                        if (auto key=models::variantKey(id,state); !key.empty()) {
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
    bool swing{}, arm{}, held{}, first{};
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
        if (epicOwner() == Owner::Legacy) {
            ll::mod::NativeMod::current()->getLogger().info(
                "First-person motion paused. This Epic Fight version does not report combat mode.");
        }
        if (editor::start(mod.getConfigDir()) &&
            (swing = swing || ObserveSwing::hook() >= 0) &&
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
        library.store(nullptr);
        meshes.store(nullptr);
        thirdMeshes.store(nullptr);
        listening = false;
        taps = 0;
        if (keyboard && ll::event::EventBus::getInstance().removeListener(keyboard)) keyboard.reset();
        if (first && FirstPerson::unhook()) first = false;
        if (held && HeldItem::unhook()) held = false;
        if (arm && ArmModel::unhook()) arm = false;
        if (swing && ObserveSwing::unhook()) swing = false;
        std::lock_guard lock(swingMutex);
        slots = {};
        for (auto& prop : props) prop.clear();
        bool editorStopped = editor::stop();
        return settings::stop() && editorStopped && !keyboard && !first && !held && !arm && !swing;
    }
};
} // namespace client
} // namespace punchy

LL_REGISTER_MOD(punchy::client::Mod, punchy::client::Mod::instance());
