#include "Transform.h"
#include "PaddleFrame.h"
#include "PaddleBinding.h"
#include "mc/client/model/geom/Cube.h"
#include "mc/client/model/geom/ModelPart.h"
#include "mc/client/model/models/SkinnedMesh.h"
#include "mc/deps/minecraft_renderer/resources/MERSUniformData.h"
#include "mc/client/renderer/actor/ActorRenderDispatcher.h"
#include "mc/deps/core/math/Matrix.h"
#include "ClipView.h"
#include "ActionClips.h"
#include <memory>
#include "Providers.h"
#include "Timeline.h"
#include "ConsumeDisplay.h"
#include "mc/client/input/ClientInputHandler.h"
#include "Settings.h"
#include "UseDispatch.h"
#include "mc/client/network/LegacyClientNetworkHandler.h"
#include "mc/network/packet/AddActorPacket.h"
#include "mc/world/level/Level.h"
#include "mc/world/item/ItemUseMethod.h"
#include "mc/world/gamemode/GameMode.h"
#include "mc/world/gamemode/SurvivalMode.h"
#include "mc/world/gamemode/InteractionResult.h"
#include "mc/world/actor/ActorFlags.h"
#include "mc/deps/shared_types/legacy/actor/ArmorSlot.h"
#include "Gesture.h"
#include "InspectionAudio.h"
#include "mc/client/sound/SoundEngine.h"
#include "mc/deps/audio/ServerSoundHandle.h"
#include "GroundMotion.h"
#include "PackMovement.h"
#include "AirMotion.h"
#include "AnimationMixLoader.h"
#include "HeldMaterialMotion.h"
#include <chrono>
#include "mc/world/level/BlockSource.h"
#include "mc/world/level/block/Block.h"
#include "mc/world/level/block/VanillaStates.h"
#include "Change.h"
#include "NativeTransfer.h"
#include "RangedLoad.h"
#include <variant>
#include "SwitchDisplay.h"
#include "Traversal.h"
#include "Mobility.h"
#include "ArmEffects.h"
#include "ArmFlames.h"
#include "ArmArmorTrimLoader.h"
#include "FlameOverlay.h"
#include "mc/client/gui/screens/InGamePlayScreen.h"
#include "MountCamera.h"
#include "mc/entity/components/FreezingComponent.h"
#include "mc/entity/components/SynchedActorDataComponent.h"
#include "mc/world/actor/ActorDataIDs.h"
#include "mc/world/actor/DataItem.h"
#include "mc/world/actor/player/SerializedSkinImpl.h"
#include "mc/world/actor/player/SerializedSkinRef.h"
#include "Crawl.h"
#include "BarePunch.h"
#include "Mining.h"
#include "ItemBridge.h"
#include "HeldModels.h"
#include "HeldPoseIntegrity.h"
#include "HeldWorldModels.h"
#include "HeldGlyphs.h"
#include "AttachableLoader.h"

#include "ThirdPerson.h"
#include "OffhandCache.h"
#include "BowThird.h"
#include "mc/world/actor/RenderParams.h"
#include "mc/client/options/IOptionRegistry.h"
#include "mc/client/input/KeyboardRemappingLayout.h"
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
#include "ll/api/service/TargetedBedrock.h"
#include "mc/client/game/ClientInstance.h"
#include "mc/deps/input/HIDController.h"
#include "ShortcutInput.h"

#include "ll/api/memory/Hook.h"
#include "ll/api/mod/RegisterHelper.h"
#include "mc/client/game/IClientInstance.h"
#include "mc/client/gui/screens/ScreenContext.h"
#include "mc/client/model/models/DataDrivenModel.h"
#include "mc/client/player/LocalPlayer.h"
#include "mc/client/renderer/BaseActorRenderContext.h"
#include "mc/client/renderer/actor/ActorRenderData.h"
#include "mc/client/renderer/actor/v2/GameplayRelatedRenderData.h"
#include "mc/client/renderer/actor/v2/RequestedDataDrivenRender.h"
#include "mc/client/renderer/actor/v2/DataDrivenRendererV2.h"
#include "mc/client/renderer/game/ItemInHandRenderer.h"
#include "mc/client/renderer/actor/ItemRenderer.h"
#include "mc/client/gui/controls/renderers/InventoryItemRenderer.h"
#include "mc/world/item/HumanoidArmorItem.h"
#include "mc/world/item/ResolvedItemIconInfo.h"
#include "mc/client/renderer/game/LevelRendererPlayer.h"
#include "mc/deps/renderer/Camera.h"
#include "mc/legacy/ActorRuntimeID.h"
#include "mc/entity/components/MoveInputComponent.h"
#include "mc/deps/shared_types/legacy/Side.h"
#include "mc/world/item/Item.h"
#include "mc/util/MolangVariableMap.h"
#include <array>
#include <atomic>
#include <mutex>

#include "mc/client/renderer/Tessellator.h"
#include "mc/client/renderer/TessellatorQuadInfo.h"
#include "mc/deps/core/renderer/RenderMaterialInfo.h"
#include "mc/deps/minecraft_renderer/resources/ClientTexture.h"
#include "mc/deps/minecraft_renderer/resources/ServerTexture.h"
#include "mc/deps/minecraft_renderer/resources/OffscreenCaptureDescription.h"
#include "mc/client/renderer/SupplementaryFieldAutoGenerationMode.h"
#include "mc/deps/minecraft_renderer/renderer/Mesh.h"
#include "mc/deps/minecraft_renderer/renderer/MeshData.h"
#include "FishingLine.h"
#include "MapPose.h"
#include "HandEditor.h"
#include "ItemParticles.h"
#include "ItemGlow.h"
#include "ReplayClient.h"
#include "ModelParts.h"

#ifndef LL_PLAT_C
#error fABsPunchy requires the LeviLamina client SDK
#endif

namespace punchy {
namespace client {
std::atomic_bool enabled{};
std::atomic_bool hasInspectionAudio{};
std::atomic<std::shared_ptr<clips::Bank const>> library{};
std::atomic<std::shared_ptr<mix::Catalog const>> firstPersonMix{};
std::atomic<std::shared_ptr<models::Library const>> meshes{};
std::mutex swingMutex;
struct PlayerSlot : HandState {
    Gesture inspection{};
    InspectionAudio audio{};
    LookMotion look{};
    GroundMotion gait{};
    PackMovement packMovement{};
    StrideDistance stride{};
    AirMotion air{};
    heldMaterial::Mace mace{};
    heldMaterial::Hand materialHands[2]{};
    Traversal traversal{};
    Mobility mobility{};
    Mobility::Input environment{};
    RidePlayback::Boarding boarding{};
    float walkSpeed{},walkPhase{};
    parts::Clock partsClock{};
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
    Change equip{};
    transfer::NativeReady nativeTransfer{};
    RangedLoad ranged{};
    RangedLoad worldLoads[2]{};
    SwitchDisplay display{};
    potions::Ready ready[2]{};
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
        swing = {};
    }
};
std::array<PlayerSlot, 4> slots{};
std::array<InspectProp, 4> props{};
ShortcutInput shortcuts;
ll::event::ListenerPtr keyboard;
ShortcutInput::Keys shortcutKeys(settings::Config const& cfg) {
    ShortcutInput::Keys keys{cfg.inspectKey,cfg.inspectOldKey,cfg.inspectReworkKey,cfg.editorKey};
    static_assert(mix::MaxTriggers+4==keys.size());
    std::copy(cfg.triggerKeys.begin(),cfg.triggerKeys.end(),keys.begin()+4);
    return keys;
}
bool shortcutModified(bool event) {
    for (int code : {VK_CONTROL,VK_MENU,VK_SHIFT,VK_LWIN,VK_RWIN})
        if ((GetAsyncKeyState(code)&0x8000) || (event && (GetKeyState(code)&0x8000))) return true;
    return false;
}
void onKey(ll::event::KeyInputEvent& event) {
    if (!enabled) return;
    auto cfg=settings::read();
    int key=event.keyCode();
    bool down=event.isDown(),modal=editor::dialog.load()!=nullptr;
    bool foreign=down && (event.isCancelled() || event.controller().mTextboxIsFocused ||
                          (modal && !editor::ownsInput()));
    bool rejected=foreign || (down && (!cfg->enableMod || shortcutModified(true)));
    auto bindings=shortcutKeys(*cfg);
    // The last rendered owner can still be present behind a paused menu.
    // Keep releases and the editor's own controls independent of gameplay.
    if (down && !modal && !rejected && ShortcutInput::bit(bindings,key)) {
        auto client=ll::service::getClientInstance();
        rejected=!client || !client->getMouseGrabbed() || !client->isInGameInputEnabled() || epicModal();
    }
    bool toggle=shortcuts.event(bindings,key,down,rejected,modal);
    // Always deliver releases so a modifier pressed before a screen
    // change cannot stick when the editor receives focus again.
    if (!foreign && editor::key(key,down,toggle?cfg->editorKey:0)) { event.cancel(); return; }
    if (toggle && !modal && editor::available) {
        editor::requested=true;
        event.cancel();
    }
}

// Read-only. 1 attack, 2 active mining, 3 bow draw. The returned start
// is a signed Playback timeline tick, possibly before recording began.
extern "C" __declspec(dllexport) std::uint32_t Punchy_ReplayActionV1(
    std::uint64_t actor,std::uint64_t gen,std::int64_t tick,char const* main,std::int64_t* start
) noexcept try {
    if (!enabled || !main || !start || !motion_stream::running || !settings::read()->enableMod) return 0;
    auto s=motion_stream::state();
    return motion_stream::channel.action(s,actor,gen,tick,main,*start,library.load().get());
} catch (...) { return 0; }

extern "C" __declspec(dllexport) int32_t Punchy_EpicModeV1() noexcept {
    auto owner = epicOwner();
    if (owner == Owner::Legacy) return PunchyEpicUnknown;
    return owner == Owner::Combat ? PunchyEpicActive : PunchyEpicInactive;
}

extern "C" __declspec(dllexport) int Punchy_AutoPerspectiveV1() noexcept {
    auto cfg = settings::read();
    return enabled && cfg->enableMod && cfg->autoPerspective && cfg->providerEnabled("punchy/epicfight");
}

// Called on the Epic Fight player tick before it publishes a handoff.
// Avoid recursive lookups and decline items with custom render paths.
extern "C" __declspec(dllexport) int Punchy_AcceptsViewV1(char const* main, char const* off) noexcept {
    if (!enabled || !main || !off) return 0;
    auto cfg = settings::read();
    return cfg->enableMod && cfg->providerEnabled("punchy/epicfight") && !cfg->blockedHand(main, off) &&
           acceptsEpicHands(cfg->showArms, gripFor(main), gripFor(off));
}

int rangedStackId(ItemStack const& item) {
    auto const* server=std::get_if<::ItemStackNetId>(&*item.mNetIdVariant->mVariant);
    return server ? server->mRawId : 0;
}

bool liveRangedUse(LocalPlayer const& player,ItemStack const& held,PlayerItemInUse const& use) {
    return !held.isNull() && !use.mItem->isNull() && SpecialRoute::sameRangedUse(
        player.getSelectedItemSlot(),use.mSlot->mSlot,rangedStackId(held),
        rangedStackId(*use.mItem),held.getId()==use.mItem->getId());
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
                // The new accepted action takes precedence over any
                // uncompleted visual switch. No input or inventory edits.
                auto& changing=slots[slot].equip;
                if(changing.mainPlaying() || changing.mainChanged(key,Equip::token(getCarriedItem())))changing={};
                slots[slot].accept(event);
                slots[slot].attackEvent = attack;
                slots[slot].critical = attack && slots[slot].recharge.accept(
                    key,getCarriedItem().getTypeName(),event.tick,conditions);
            }
        }
    }
    return accepted;
}

// Already on Playback's client tick. A rear camera may hide the entire
// first-person pass until halfway through the spear's attack. Preserve
// its start for seeking without touching the rendered hand or input.
void recordSpear(PlaybackState const& stream) {
    if(!enabled)return;
    auto client=ll::service::getClientInstance();
    auto* actor=client ? client->getLocalPlayer() : nullptr;
    if(!actor || !actor->hasRuntimeID() || unsigned(actor->getClientSubId())!=0)return;
    auto const& held=actor->getCarriedItem();
    if(held.isNull())return;
    auto main=held.getTypeName();
    if(!main.starts_with("minecraft:") || !main.ends_with("_spear") ||
       actor->getItemUseDuration()>0 || actor->isBlocking() || actor->mDestroyingBlock ||
       actor->isSpectator() || actor->isSleeping())return;
    auto key=selection(*actor,held);
    int tick=actor->mTickCount;
    auto const& other=actor->getOffhandSlot();
    auto off=other.isNull() ? std::string{} : other.getTypeName();
    auto cfg=settings::read();
    if(!cfg->enableMod || !cfg->showArms || cfg->blockedHand(main,off) ||
       gripFor(off)==Grip::Reserved || (cfg->items3D && items::lookup(main)))return;
    auto view=viewFor(0,key.actor,tick);
    StrikePlayback preview;
    Swing accepted{};
    bool critical{};
    {
        std::lock_guard lock(swingMutex);
        auto const& slot=slots[0];
        if(!slot.attackEvent || slot.selected!=key || slot.owner!=view.owner ||
           slot.animationSpeed!=cfg->animationSpeed || slot.swing.actor!=key.actor)return;
        preview=slot.strike;
        accepted=slot.swing;
        critical=slot.critical;
    }
    auto bank=library.load();
    auto packs=firstPersonMix.load();
    mix::Scope mixScope(packs.get(),cfg->animationMix,bank.get());
    if(packs){
        mixScope.use(main,false,false);
        mixScope.use(off,true,!other.isNull() && other.mBlock && other.mBlock->mDirectData->mIsFullBlock);
    }
    auto p=motion_stream::Access::spear(preview,bank.get(),key,main,view.owner,tick,
        accepted,critical,actor->isOnGround(),motion_detail::tuning(*cfg,false).rate);
    if(p.kind==motion_stream::strike)
        motion_stream::channel.capture(stream,std::int64_t(key.actor),tick,p,main,off,true);
}

// Scope each grip to its own equipped map. Both the raster and
// player arm keep their native render passes and resource bindings.
struct Pass;
struct MapGrip {
    Pass* layers{};
    static inline thread_local MapGrip* active{};
    static inline std::atomic_bool ready{};
    MapGrip* previous{active};
    Actor* actor;
    MolangVariableMap& variables;
    BaseActorRenderContext& ctx;
    maps::Hands hands;
    MolangVariableIndex id{MolangVariableIndex::Unknown},leftId{MolangVariableIndex::Unknown};

    MapGrip(Actor* player,MolangVariableMap& map,BaseActorRenderContext& context,maps::Hands pose)
        : actor(player),variables(map),ctx(context),hands(pose) {
        auto index=[](HashedString const& full,HashedString const& key) {
            auto i=MolangVariable::getVariableIndex(full.getHash());
            return i==MolangVariableIndex::Unknown ? MolangVariable::getVariableIndex(key.getHash()) : i;
        };
        if (hands.main) {
            static const HashedString full("variable.fabs_punchy_map_grip"), key("fabs_punchy_map_grip");
            id=index(full,key);
            if (id==MolangVariableIndex::Unknown) hands.main.reset();
            else variables.setMolangVariable(id,MolangScriptArg(hands.emptyOff ? 1.f : 2.f));
        }
        if (hands.off) {
            static const HashedString full("variable.fabs_punchy_map_left"), key("fabs_punchy_map_left");
            leftId=index(full,key);
            if (leftId==MolangVariableIndex::Unknown) hands.off.reset();
            // The stock swap controller skips the offhand map. One means
            // fully lowered, two fully raised. Zero keeps the native pose.
            else variables.setMolangVariable(leftId,MolangScriptArg(1.f+*hands.off));
        }
        if (hands.main || hands.off) active=this;
    }
    MapGrip(MapGrip const&)=delete;
    ~MapGrip() {
        active=previous;
        if (id!=MolangVariableIndex::Unknown) variables.setMolangVariable(id,MolangScriptArg(0.f));
        if (leftId!=MolangVariableIndex::Unknown) variables.setMolangVariable(leftId,MolangScriptArg(0.f));
    }
};

// Never set the map flag, which can switch both arms into the map pose.
class ArmVisibility {
    MolangVariableMap& variables;
    MolangVariableIndex attackPose{MolangVariableIndex::Unknown};
    MolangVariableIndex sizeR{MolangVariableIndex::Unknown}, sizeL{MolangVariableIndex::Unknown};
    MolangVariableIndex sleeveSize{MolangVariableIndex::Unknown};
    MolangVariableIndex ox{MolangVariableIndex::Unknown}, oy{MolangVariableIndex::Unknown}, oz{MolangVariableIndex::Unknown};
    MolangVariableIndex orx{MolangVariableIndex::Unknown}, ory{MolangVariableIndex::Unknown}, orz{MolangVariableIndex::Unknown};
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
                           clips::ItemBonePose sleeve, clips::ItemBonePose item, bool ownsAttack,
                           clips::ItemBonePose offItem = {}) : variables(map) {
        if (item.scale!=1.f || offItem.scale!=1.f || sleeve.scale!=1.f) {
            static const HashedString r("variable.fabs_punchy_item_size"), sr("fabs_punchy_item_size");
            static const HashedString l("variable.fabs_punchy_off_size"), sl("fabs_punchy_off_size");
            static const HashedString s("variable.fabs_punchy_left_size"), ss("fabs_punchy_left_size");
            set(sizeR,r,sr,item.scale-1.f);
            set(sizeL,l,sl,offItem.scale-1.f);
            if (brace>0.f) set(sleeveSize,s,ss,sleeve.scale-1.f);
        }
        if (offItem.shift!=glm::vec3{} || offItem.turn!=glm::vec3{}) {
            static const HashedString px("variable.fabs_punchy_off_x"), spx("fabs_punchy_off_x");
            static const HashedString py("variable.fabs_punchy_off_y"), spy("fabs_punchy_off_y");
            static const HashedString pz("variable.fabs_punchy_off_z"), spz("fabs_punchy_off_z");
            static const HashedString tx("variable.fabs_punchy_off_rx"), stx("fabs_punchy_off_rx");
            static const HashedString ty("variable.fabs_punchy_off_ry"), sty("fabs_punchy_off_ry");
            static const HashedString tz("variable.fabs_punchy_off_rz"), stz("fabs_punchy_off_rz");
            set(ox,px,spx,offItem.shift.x);
            set(oy,py,spy,offItem.shift.y);
            set(oz,pz,spz,offItem.shift.z);
            set(orx,tx,stx,offItem.turn.x);
            set(ory,ty,sty,offItem.turn.y);
            set(orz,tz,stz,offItem.turn.z);
        }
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
    static MolangVariableIndex attachmentIndex(bool off) {
        static const HashedString full("variable.fabs_punchy_attachment"), shortName("fabs_punchy_attachment");
        static const HashedString left("variable.fabs_punchy_off_attachment"), shortLeft("fabs_punchy_off_attachment");
        auto id=MolangVariable::getVariableIndex((off?left:full).getHash());
        return id!=MolangVariableIndex::Unknown ? id :
            MolangVariable::getVariableIndex((off?shortLeft:shortName).getHash());
    }
    void replaceAttachment(bool off,MolangVariableIndex id) {
        (off ? offAttachment : attachment)=id;
        variables.setMolangVariable(id,MolangScriptArg(1.f));
    }
    MolangVariableIndex attachment{MolangVariableIndex::Unknown}, offAttachment{MolangVariableIndex::Unknown};
    ~ArmVisibility() {
        for (auto id : {attachment, offAttachment, attackPose, grip, support, x, y, z, lx, ly, lz, rx, ry, rz, dx, dy, dz,
                        sizeR, sizeL, sleeveSize, ox, oy, oz, orx, ory, orz}) {
            if (id != MolangVariableIndex::Unknown) variables.setMolangVariable(id, MolangScriptArg(0.f));
        }
    }
};

struct ThirdBanks;
struct TransferModel;
namespace paddlePass { struct Capture; }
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
    clips::ItemBonePose gripPose{}, offGripPose{};
    glm::mat4 supportArm{1};
    ItemInHandRenderer* renderer{};
    BaseActorRenderContext* context{};
    ItemStack const* prop{};
    bool propMain{};
    glm::mat4 propPose{1};
    Mount mount{Mount::Native};
    glm::vec3 palm{};
    bool hasPalm{};
    glm::mat4 travel{1}, offTravel{1}, itemTravel{1};
    bool useArmFrame{};
    bool mapSupport{};
    bool nativeEmpty{};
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
    bool modelsEnabled{}, heldWorld{};
    ItemStack const* attachment{};
    models::Model const* attachmentModel{};
    models::Model const* attachmentFallback{};
    bool attachmentDrawn{},rangedNative{};
    ItemStack const* offAttachment{};
    OffhandCache<ItemStack> offCache{};
    models::Model const* offAttachmentModel{};
    bool offAttachmentDrawn{}, offAttachmentNative{}, flatOff{}, companion{};
    ArmVisibility* playerVisibility{};
    ArmEffects::Pose effects{};
    struct Armor {
        flames::Draw hands{};
        armor::Material material{};
        uint32_t tint{};
        bool slim{},glint{};
        armor::Trim trim{};
    } plate{};
    flames::Draw flame{};
    punchy::mount::Applied mountView{};
    glm::mat4 armCamera() const { return mountView.toWorld(*view->getTop()._m); }
    BaseActorRenderContext* effectContext{};
    paddlePass::Capture* rowing{};
    std::shared_ptr<models::Library const> drawBank{};
    int useTicks{-1};
    float elapsedUse{-1.f};
    int offUseTicks{};
    bool offCompleted{};
    ItemStack const* transfer{};
    glm::mat4 transferPose{1};
    std::shared_ptr<ThirdBanks const> transferBank{};
    ItemStack const* consumeVisual{};
    bool consumeLeft{}, consumeDrawn{};
    ItemStack const* switchVisual{};
    bool switchDrawn{};
    TransferModel* handoff{};
    Equip::Token nativeShown{-1};
    bool changingMain{},changingOff{};
    uint64_t actor{};
    uint32_t subclient{};
    int32_t tick{};
    struct Cast {
        glm::mat4 world;
        glm::vec3 hook,tip;
        std::optional<glm::vec3> anchor;
        bool submitted{},native{};
        Tessellator* own{};
    };
    Cast* cast{};
    std::shared_ptr<glow::Library const> lights{};
    bool litGlow{}, darkGlow{}, lightDone[2]{};
    std::array<bool,2> glowHands{};
    parts::Input partInput{};
    profiles::Values partLine{profiles::identity};
};
thread_local Pass* current{};

// A batched player can submit the original rocket directly, with no
// renderItem hand flag. Only claim the exact stack after our mesh drew.
bool replacedRocket(Actor const* actor,ItemStack const& item,bool offhandKnown=false) {
    if (!current || !current->offBank || !current->offAttachmentDrawn || current->handoff ||
        actor!=current->player || third::first!=1 || third::ui || item.isNull() ||
        item.getId()!=current->offId || item.getAuxValue()!=current->offAux) return false;
    auto id=item.getTypeName();
    return (id=="minecraft:firework_rocket" || id=="minecraft:fireworks") &&
        (offhandKnown || current->mainId!=item.getId()) &&
        third::equipped(current->player->getOffhandSlot(),item);
}

// Let Physics Pro's normal-priority hook shape the strip before pinning
// the hand end. No nested draw and no stored entity or renderer pointers.
LL_TYPE_INSTANCE_HOOK(RodLine,ll::memory::HookPriority::Low,Tessellator,&Tessellator::end,mce::Mesh,
    ::Tessellator::UploadMode upload,std::string_view name,::SupplementaryFieldAutoGenerationMode extra) {
    if (current && current->cast && !current->cast->submitted &&
        mMeshData->mMode==mce::PrimitiveMode::LineStrip &&
        name=="Untagged Tessellator Mesh" && mMeshData->mPositions->size()==17) {
        auto& cast=*current->cast;
        if (cast.own==this && cast.anchor) {
            cast.submitted=fishing::pin(*mMeshData->mPositions,*cast.anchor);
        } else {
            // A native item pass may submit the strip before the palm.
            // Never add a second strip in that pass.
            cast.native=true;
            if (cast.anchor) cast.submitted=fishing::align(*mMeshData->mPositions,cast.hook,
                *cast.anchor,GetModuleHandleW(L"fABsPhysicsPro.dll")!=nullptr);
        }
    }
    return origin(upload,name,extra);
}

bool lineMaterial(ItemInHandRenderer& renderer) {
    auto const& info=renderer.mMatFishingLine->mRenderMaterialInfoPtr.get();
    return info && info->mPtr;
}
void restoreLine(ScreenContext& screen,ItemInHandRenderer& renderer,Pass::Cast& cast) {
    if (!cast.anchor || cast.submitted || cast.native || !lineMaterial(renderer)) return;
    auto& camera=screen.camera;
    auto service=screen.tessellator.mBufferResourceService.lock();
    if (!service || camera.viewMatrixStack->stack->empty() ||
        camera.projectionMatrixStack->stack->empty() || camera.worldMatrixStack->stack->empty()) return;
    bool simulated=GetModuleHandleW(L"fABsPhysicsPro.dll")!=nullptr;
    auto points=fishing::missing(cast.submitted,cast.native,cast.anchor,cast.hook,simulated);
    if (!points) return;
    auto view=*camera.viewMatrixStack->top()._m;
    if (!(std::abs(glm::determinant(view))>=1.e-8f)) return;
    // The held item callback used the hand FOV. Draw camera-relative
    // endpoints with the restored world projection, once per local pass.
    auto world=camera.worldMatrixStack->push(false);
    *camera.worldMatrixStack->getTop()._m=glm::inverse(view)*glm::mat4(glm::mat3(view));
    auto projection=camera.projectionMatrixStack->push(false);
    *camera.projectionMatrixStack->getTop()._m=cast.world;
    Tessellator local(service);
    local.begin({},mce::PrimitiveMode::LineStrip,17,false);
    for (auto p:*points) {
        local.color(0.f,0.f,0.f,1.f);
        local.vertex(p.x,p.y,p.z);
    }
    cast.own=&local;
    auto mesh=local.end(Tessellator::UploadMode::Buffered,"Untagged Tessellator Mesh",
                        SupplementaryFieldAutoGenerationMode::None);
    cast.own=nullptr;
    mesh.renderMesh(screen,*renderer.mMatFishingLine,gsl::span<mce::ClientTexture const*>{},
                    0,17,OffscreenCaptureDescription{},nullptr);
    cast.submitted=true;
}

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

#include "ItemGlowClient.inl"
// The optional physics provider samples native draws itself. A custom
// first-person mesh bypasses renderItem. Send only a successful draw of
// the equipped, damageable item while the provider remains loaded.
void recordBreakPose(Actor& actor,ItemStack const& item,bool main,models::Model const& model,glm::mat4 const& root) {
    if (model.empty() || !actor.isLocalPlayer() || !actor.hasRuntimeID() ||
        item.isNull() || !item.isDamageableItem()) return;
    auto const& equipped=main?actor.getCarriedItem():actor.getOffhandSlot();
    if (equipped.isNull() || equipped.getId()!=item.getId()) return;
    auto const& f=model.front().display;
    if (!(f[0] || f[1] || f[2])) return;
    HMODULE owner{};
    if (!GetModuleHandleExW(0,L"fABsPhysicsPro.dll",&owner)) return;
    auto release=gsl::finally([&]{FreeLibrary(owner);});
    using Observe=int(*)(uint64_t,unsigned,char const*,float const*) noexcept;
    auto submit=reinterpret_cast<Observe>(GetProcAddress(owner,"fABsPhysicsPro_ObserveHeldV1"));
    if (!submit) return;
    glm::mat4 display{1.f};
    for (int i=0;i<4;++i) for (int j=0;j<3;++j) display[i][j]=f[i*3+j];
    auto frame=root*display;
    submit(uint64_t(actor.getRuntimeID().rawID),!main,item.getTypeName().c_str(),&frame[0][0]);
}

#include "ModelPartsClient.inl"
#include "ThirdPerson.inl"
#include "BowThird.inl"
#include "FlameOverlay.inl"
#include "ArmEffects.inl"
#include "MountCamera.inl"
#include "WorldMotion.inl"
#include "HeldWorldClient.inl"
#include "ItemParticlesClient.inl"

bool potionModel(std::string_view id,bool left) {
    if (items::lookup(id)) return false;
    if (left) {
        auto pair=thirdMeshes.load();
        return pair && pair->profiles.contains(id) && potions::matched(pair->left,id);
    }
    auto first=meshes.load();
    return first && potions::matched(*first,id);
}

#include "AttachablePass.inl"
#include "ChangeRender.inl"
#include "MapRender.inl"
#include "PaddlePass.inl"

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
    auto& particlesView=particleViews[slot];
    auto const stream=slot==0 && third::first==1 ? motion_stream::state() : PlaybackState{};
    bool const replay=motion_stream::active(stream);
    bool const writing=motion_stream::recording(stream);
    // Recording is live. Playing or seeking a recording must not dispatch
    // local effects from the same pose a second time.
    bool const audioPass=third::first==1 && !third::ui && !screen.isDrawingUI &&
        !screen.isDrawingPersistentUIElement && !ctx.mIsRenderingOnMap &&
        !(unsigned(flags)&unsigned(ItemContextFlags::WorldPass));
    bool const liveAudio=audioPass && !replay;
    static thread_local std::array<ClipVoices,4> playingCues;
    auto& voices=playingCues[slot];
    motion_stream::Packet observed{};
    if(paddlePass::previous[slot].last.vehicle)paddlePass::previous[slot]={};
    struct PropScope {
        InspectProp& cache;
        bool visible{};
        ~PropScope() { if (!visible) cache.clear(); }
    } propScope{props[slot]};
    auto* actor = ctx.mClientInstance.getLocalPlayer();
#ifdef PUNCHY_REPLAY_DIAGNOSTICS
    if (replay || writing) {
        static thread_local PlaybackState before{};
        if (before.flags!=stream.flags || before.cameraMode!=stream.cameraMode ||
            before.seekGeneration!=stream.seekGeneration || before.followedActorRuntimeId!=stream.followedActorRuntimeId) {
            auto* cameraActor=ctx.mClientInstance.getCameraActor();
            if (!cameraActor)cameraActor=ctx.mClientInstance.getCameraTargetActor();
            motion_stream::diagnostic().info(
                "PUNCHY_REPLAY view tick={} flags={} camera={} gen={} followed={} recorded={} local={} target={} spectator={}",
                stream.currentTick,stream.flags,stream.cameraMode,stream.seekGeneration,
                stream.followedActorRuntimeId,stream.recordedPlayerRuntimeId,
                actor&&actor->hasRuntimeID()?std::int64_t(actor->getRuntimeID().rawID):0,
                cameraActor&&cameraActor->hasRuntimeID()?std::int64_t(cameraActor->getRuntimeID().rawID):0,
                actor&&actor->isSpectator());
            before=stream;
        }
    }
#endif
    auto reconcile=[&](ClipVoices::Playback next={}) {
        if (!audioPass) return;
        if (!actor) { voices={}; return; }
        double now=double(actor->mTickCount)+ctx.mFrameAlpha;
        voices.reconcile(actor->mLevel,now,next,[&](void const* previous,std::uint64_t handle) {
            try {
                auto engine=ctx.mClientInstance.getSoundEngine();
                if (engine.operator->()==previous) engine->stop(handle);
            } catch (...) {} // An unloaded optional sound must not abort the draw.
        });
    };
    if (!actor || !actor->hasRuntimeID() || !actor->isAlive() || actor->isSleeping() ||
        actor->isSpectator()) {
        reconcile();
        std::lock_guard lock(swingMutex);
        slots[slot] = {};
        uses::mailbox.discard(slot);
        actor = nullptr;
    }
    if (!actor) {
        if (!slot) shortcuts.frame({},0,0,false);
        return draw();
    }
    auto cfg = settings::read();
    bool focused = !replay && slot == 0 && ctx.mClientInstance.getMouseGrabbed() &&
                   ctx.mClientInstance.isInGameInputEnabled();
    unsigned pressed{};
    if (!slot) {
        auto keys=shortcutKeys(*cfg);
        unsigned physical{};
        for (unsigned i=0;i<keys.size();++i)
            if (!replay && keys[i] && (GetAsyncKeyState(keys[i])&0x8000)) physical|=1u<<i;
        auto owner=focused && cfg->enableMod ? std::uint64_t(actor->getRuntimeID().rawID) : 0;
        bool keyboardLook=false;
        if (owner && ShortcutInput::hasLookKey(keys)) {
            auto layout=ctx.mClientInstance.getOptions().getCurrentKeyboardRemapping();
            keyboardLook=layout && layout->mKeyboardType==::KeyboardType::FullKeyboard;
        }
        pressed=shortcuts.frame(keys,owner,physical,physical && shortcutModified(false),keyboardLook);
        // A selector can open after a key-down but before its first frame.
        if (pressed && epicModal()) {
            shortcuts.frame({},0,0,false);
            pressed=0;
        }
    }
    auto clear = [&] {
        reconcile();
        std::lock_guard lock(swingMutex);
        slots[slot] = {};
        uses::mailbox.discard(slot);
    };
    if (!cfg->enableMod || !cfg->enableParticles) particlesView.clear();
    if (!cfg->enableMod) { clear(); return draw(); }
    if (replay && stream.cameraMode==PLAYBACK_CAMERA_FIRST_PERSON &&
        stream.followedActorRuntimeId && stream.followedActorRuntimeId==stream.recordedPlayerRuntimeId) {
        LoadedModule epic(L"fABsEpicFight.dll");
        using Query=int (*)(char const*,char const*);
        if (auto owns=epic.find<Query>("EpicFight_ReplayViewV1"); owns &&
            owns(actor->getCarriedItem().getTypeName().c_str(),actor->getOffhandSlot().getTypeName().c_str())==1) {
            clear();
            particlesView.clear();
            return draw();
        }
    }
    if (cfg->showArms) {
        prepareLanterns(ctx,*actor);
        prepareRanged(ctx,*actor,cfg->items3D);
    }
    auto const& hands = *mHandAnimationState;
    auto const& main = hands[HandSlot::Mainhand];
    auto key = selection(*actor,*main.mItem);
    int tick = actor->mTickCount;
    auto view = viewFor(slot,key.actor,tick);
    int remaining = actor->getItemUseDuration();
    // The camera and the renderer's copy of a hotbar slot can change on
    // different frames. Keep both phases of native spyglass zoom intact.
    if (SpecialRoute::nativeZoom(actor->isScoping(),
            remaining>0 && !actor->mItemInUse->mItem->isNull()
                ? std::string_view{actor->mItemInUse->mItem->getTypeName()} : std::string_view{})) {
        clear();
        return draw();
    }
    bool rangedUse{};
    if (remaining>0 && displacedConsume(*actor,key.slot)) remaining=0;
    if (remaining>0) {
        auto const& active=*actor->mItemInUse;
        // A previous slot's use can outlive a hotbar change by a few ticks.
        // Ignore it only for this render, including the mesh and equip tracks.
        if (active.mSlot->mContainerId==ContainerID::Inventory && !active.mItem->isNull() &&
            attachable::ranged(active.mItem->getTypeName())) {
            rangedUse=liveRangedUse(*actor,actor->getCarriedItem(),active);
            if (!rangedUse) remaining=0;
        }
    }
    auto bankForEquip = library.load();
    auto packs=firstPersonMix.load();
    mix::Scope animationMix(packs.get(),cfg->animationMix,bankForEquip.get());
    auto mixHand=[&](ItemStack const& held,bool left) {
        if (!packs) return;
        animationMix.use(held.isNull()?std::string_view{}:std::string_view(held.getTypeName()),left,
            !held.isNull() && held.mBlock && held.mBlock->mDirectData->mIsFullBlock);
    };
    mixHand(actor->getCarriedItem(),false);
    mixHand(actor->getOffhandSlot(),true);
    int potionTicks=-1;
    if (remaining>0 && cfg->items3D && cfg->showArms) {
        auto const& active=*actor->mItemInUse;
        bool off=active.mSlot->mContainerId==ContainerID::Offhand;
        if (!active.mItem->isNull()) {
            auto const& id=active.mItem->getTypeName();
            if (!potions::drink(id,off).empty() && potionModel(id,off))
                potionTicks=active.getUsedDuration(actor->getEntityContext());
        }
    }
    ConsumeState::Frame consumption;
    auto const& actual=actor->getCarriedItem();
    bool selectedVisual{};
    {
        std::lock_guard lock(swingMutex);
        auto& state=slots[slot];
        if (state.selected.actor != key.actor || state.selected.dimension != key.dimension || tick < state.lastTick)
            state = {};
        consumption=sampleConsumption(state.consume,*actor,ctx.mClientInstance,bankForEquip.get(),
                                      *cfg,view.owner,key,tick,ctx.mFrameAlpha,remaining,potionTicks);
        if (consumption.pose.active || consumption.pose.sync) {
            state.inspection.cancel();
            state.swing={};
        }
        auto heldKey=selection(*actor,actual);
        bool interrupted=state.selected==heldKey && state.swing.actor==heldKey.actor &&
            state.swing.tick<=tick && tick-state.swing.tick<=1 &&
            (state.swing.action==Action::Swing || state.swing.action==Action::Mine);
        // Shield use, trident release and active consumables retain their
        // own draw decisions. Don't claim unknown attachables or UI draws.
        auto supported=[&](ItemStack const& stack) {
            if (stack.isNull()) return true;
            auto id=stack.getTypeName();
            return handItem(id) && !cfg->blocked(id) &&
                   (gripFor(id)!=Grip::Reserved || Change::kind(id)!=Change::Kind::Ordinary);
        };
        // An actual draw on the incoming weapon can precede the renderer's
        // stack copy. Start it now, without replaying the old item first.
        bool drawing=rangedUse && !items::lookup(actual.getTypeName());
        bool eligible=bankForEquip && cfg->showArms && (!remaining || drawing) && !consumption.visual &&
            !consumption.pose.active && !consumption.pose.sync && !actor->isBlocking() &&
            supported(actual) && supported(*main.mItem) &&
            !(actual.isNull() && main.mItem->getTypeName()=="minecraft:trident");
        selectedVisual=state.display.select(heldKey,Equip::token(actual),Equip::token(*main.mItem),
                                            tick,actor->mLevel,view.owner,interrupted || drawing,eligible);
    }
    auto const& consume=consumption.pose;
    bool busy=remaining>0 || consume.active;
    auto const& other = consumption.visual && consume.left ? *consumption.visual : *hands[HandSlot::Offhand].mItem;
    auto const& item = consumption.visual && !consume.left ? *consumption.visual :
                       selectedVisual ? actual : *main.mItem;
    key=selection(*actor,item);
    mixHand(item,false);
    mixHand(other,true);
    using Scope = settings::Config::Scope;
    auto rule = item.isNull() ? Scope::None : cfg->exclusion(item.getTypeName());
    auto offRule = other.isNull() ? Scope::None : cfg->exclusion(other.getTypeName());
    bool blockMain = rule != Scope::None;
    bool blockOff = offRule != Scope::None;
    bool vanillaEmpty=cfg->emptyHandVanilla && item.isNull() && actual.isNull();
    bool vanillaLeft=cfg->emptyHandVanilla && !cfg->showEmptyOffhand && other.isNull();
    if (rule == Scope::Both || offRule == Scope::Both || (blockMain && (blockOff || other.isNull()))) {
        clear();
        return draw();
    }
    auto grip = item.isNull() ? Grip::Fist : gripFor(item.getTypeName());
    auto binding = cfg->items3D && !blockMain && !item.isNull() && cfg->showArms &&
                   (view.owner == Owner::Standalone || view.owner == Owner::Build || view.owner == Owner::Idle)
                       ? items::lookup(item.getTypeName()) : nullptr;
    if (binding) grip = binding->grip;
    bool const allowLocal = !binding && !blockMain && cfg->showArms && !item.isNull() &&
        (view.owner == Owner::Standalone || view.owner == Owner::Build || view.owner == Owner::Idle);
    std::optional<MapGrip> mapGrip;
    bool rightMap=allowLocal && item.getTypeName()=="minecraft:filled_map";
    bool leftMap=cfg->showArms && !blockOff && !binding && !other.isNull() &&
        other.getTypeName()=="minecraft:filled_map" &&
        (view.owner==Owner::Standalone || view.owner==Owner::Build || view.owner==Owner::Idle) &&
        (!cfg->items3D || !items::lookup(other.getTypeName()));
    if ((rightMap || leftMap) && third::first==1 && !third::ui && !ctx.mIsRenderingOnMap &&
        !screen.isDrawingUI && !screen.isDrawingPersistentUIElement && MapGrip::ready.load() &&
        !ctx.mClientInstance.isSplitScreenActive() && actor->mLevel) {
        auto loaded=[&](ItemStack const& held,ItemStack const& drawn) {
            return third::equipped(held,drawn) && held.mUserData &&
                   actor->getLevel().getMapSavedData(held.mUserData.get());
        };
        auto const& off=hands[HandSlot::Offhand];
        auto const& equippedOff=actor->getOffhandSlot();
        maps::Hands pose;
        pose.emptyOff=other.isNull() && equippedOff.isNull();
        if (rightMap && loaded(actual,item))
            pose.main=maps::Hands::height(main.mPreviousHeight,main.mHeight,ctx.mFrameAlpha);
        if (leftMap && loaded(equippedOff,other))
            pose.off=maps::Hands::height(off.mPreviousHeight,off.mHeight,ctx.mFrameAlpha);
        if (pose.main || pose.off) mapGrip.emplace(actor,*actor->mMolangVariables,ctx,pose);
    }
    // A loaded map owns a native paper pass and a visible right arm.
    // Sampling its skin layers must not enable the ordinary tool animation.
    bool const mapArm=mapGrip && mapGrip->hands.main && mapGrip->hands.emptyOff &&
        !(unsigned(flags)&unsigned(ItemContextFlags::WorldPass)) && !actor->getStatusFlag(ActorFlags::Invisible);
    // Resolve the incoming mesh while the previous stack is lowering.
    // Bedrock normally submits the new stack three ticks later. Waiting
    // for that draw can expose its flat fallback for one or two frames.
    if (cfg->items3D && !blockMain && cfg->showArms && bankForEquip && !actual.isNull() &&
        (view.owner==Owner::Standalone || view.owner==Owner::Build || view.owner==Owner::Idle) &&
        Equip::token(actual)!=Equip::token(*main.mItem)) {
        static thread_local std::array<int,4> requestedTick{-1,-1,-1,-1};
        static thread_local std::array<Equip::Token,4> requestedItem{};
        auto token=Equip::token(actual);
        if(requestedTick[slot]!=tick || requestedItem[slot]!=token) {
            requestedTick[slot]=tick;
            requestedItem[slot]=token;
            auto id=actual.getTypeName();
            if (id=="minecraft:lodestone_compass") id="minecraft:compass";
            if (auto incoming=firstBank(id,true)) {
                auto found=incoming->find(id);
                if(found!=incoming->end()) {
                    models::VariantState variant;
                    variant.aux=actual.getAuxValue();
                    if(auto name=models::variantKey(id,variant,*incoming); !name.empty()) {
                        auto model=incoming->find(name);
                        if(model!=incoming->end())found=model;
                    }
                    models::requestTextures(ctx,found->second);
                }
            }
        }
    }
    auto meshBank = allowLocal ? firstBank(item.getTypeName(),cfg->items3D) : nullptr;
    std::shared_ptr<glm::vec3 const> nativeTip;
    if (allowLocal && grip==Grip::Reserved) {
        auto const id=item.getTypeName();
        if ((id=="minecraft:spyglass" || (id==fishing::rod && fishing::lineHookReady.load())) &&
            (!meshBank || !meshBank->contains(id))) {
            auto tool=attachable::nativeTool(ctx.mClientInstance,id);
            meshBank=std::move(tool.models);
            nativeTip=std::move(tool.line);
        }
        if (!busy && id=="minecraft:empty_map") grip=Grip::General;
    }
    bool customModel = meshBank && (meshBank->contains(item.getTypeName()) ||
        (item.getTypeName()=="minecraft:lodestone_compass" && meshBank->contains("minecraft:compass")));
    auto attachment = allowLocal ? localAttachment(ctx,item,meshBank.get()) : nullptr;
    auto heldModel = allowLocal && !attachment ? heldWorldModel(ctx,*actor,slot,false,item.getTypeName(),*cfg,liveAudio) : nullptr;
    if (heldModel) attachment=heldModel;
    models::Model const* toolFallback{};
    if (allowLocal && (view.owner==Owner::Build || view.owner==Owner::Idle) &&
        (attachable::handheld(item.getTypeName()) ||
         (editor::nativeWeapon(item.getTypeName(),false) && !items::lookup(item.getTypeName())))) {
        // Epic Fight's pack can bypass the ordinary held-item callback even
        // when it has released the arms. Replace that pass only if present.
        auto const id=item.getTypeName();
        if (auto native=attachable::nativeModel(ctx.mClientInstance,id)) {
            attachment=customModel ? &meshBank->at(id) : native;
            if (customModel) toolFallback=native;
        }
    }
    if (!attachment && !busy && customModel && meshBank && item.getTypeName()=="minecraft:spyglass")
        attachment=&meshBank->at("minecraft:spyglass");
    bool rangedWeapon=allowLocal && attachable::ranged(item.getTypeName());
    if (attachment || rangedWeapon) customModel = true;
    // Only replace idle special items where the local pack supplies a model.
    // Zoom, charged attacks and all other special uses keep the native pass.
    if (customModel && grip == Grip::Reserved && !busy) grip = Grip::General;
    auto secondary = other.isNull() ? Grip::Fist : gripFor(other.getTypeName());
    bool const leftHook=!other.isNull() && other.getTypeName()==attachable::grappleId && !busy && !binding &&
        cfg->showArms && !blockMain && !blockOff && !actor->isBlocking() &&
        attachable::flatOwner(view.owner,bool(items::lookup(other.getTypeName())),
                              third::equipped(actor->getOffhandSlot(),other)) &&
        attachable::nativeModel(ctx.mClientInstance,attachable::grappleId);
    if (leftHook) secondary=Grip::General;
    bool const rightHook=heldModel && item.getTypeName()==attachable::grappleId;
    // A scoped spyglass and maps with live pixels keep Bedrock's camera
    // and map renderer. At rest only admit a paired, equipped left model.
    std::shared_ptr<ThirdBanks const> idleOff;
    if (secondary==Grip::Reserved && !busy && !binding && !blockMain && !blockOff &&
        cfg->items3D && cfg->showArms && !actor->isBlocking()) {
        auto id=other.getTypeName();
        if ((id=="minecraft:spyglass" || id=="minecraft:empty_map") &&
            !SpecialRoute::liveMap(actual.getTypeName()) && !SpecialRoute::liveMap(item.getTypeName()) &&
            third::allowed(cfg->enableMod,true,view.owner,false,bool(items::lookup(id)),id) &&
            third::equipped(actor->getOffhandSlot(),other)) {
            auto bank=thirdBank(id,true);
            if (bank && bank->profiles.contains(id)) {
                auto model=bank->left.find(id);
                if (model!=bank->left.end() && !model->second.empty()) {
                    idleOff=std::move(bank);
                    secondary=Grip::General;
                }
            }
        }
    }
    auto streamFrame=replay && (view.owner==Owner::Build || view.owner==Owner::Standalone) && !binding ?
        motion_stream::channel.resolve(stream,ctx.mFrameAlpha,
            item.isNull()?"":item.getTypeName(),other.isNull()?"":other.getTypeName()) :
        motion_stream::Playback{};
    bool const freeLeft=cfg->showEmptyOffhand && cfg->showArms && !blockMain && !blockOff &&
        !binding && other.isNull() && actor->getOffhandSlot().isNull() &&
        (view.owner==Owner::Standalone || view.owner==Owner::Build || view.owner==Owner::Idle);
    float emptyWeight{},emptyLeftWeight{};
    Mobility::Pose world;
    std::optional<paddlePass::Capture> row;
    ArmEffects::Pose overlays{};
    bool lanternMain=customModel && !item.isNull() && third::lantern(item.getTypeName());
    bool lanternOff=!blockOff && !other.isNull() && third::lantern(other.getTypeName());
    auto lights=(lanternMain || lanternOff)?lanternMeshes.load():nullptr;
    if (!lights)lanternMain=lanternOff=false;
    BarePunch::Pose punch;
    Mining::Pose mine;
    StrikePlayback::Pose hit;
    SpecialPlayback::Pose special;
    particles::Input emission;
    heldMaterial::Pose materialPose[2]{};
    uses::Dispatch::Frame useFrame;
    auto const& use=useFrame.pose;
    potions::Ready::Pose ready;
    std::shared_ptr<ThirdBanks const> bottleHands;
    bool blocking = actor->isBlocking();
    Swing swing;
    Inspection inspect;
    InspectionAudio::Batch inspectionSounds{};
    clips::Clip const* inspectClip{};
    clips::Clip const* offhandClip{};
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
    Change::Pose change;
    std::string projectile;
    bool finalPull{};
    int retainedPull=-2;
    TransferModel handoff;
    bool playing{};
    parts::Input partInput{};
    bool animate;
    bool mapSupport{};
    {
        std::lock_guard lock(swingMutex);
        auto& state = slots[slot];
        animate = state.enter(view.owner, key, tick);
        state.syncSpeed(cfg->animationSpeed);
        auto carried = selection(*actor,actor->getCarriedItem());
        state.recharge.observe(carried,tick);
        // Both shield models can follow the authored arm.
        bool offShield = secondary == Grip::Reserved && bankForEquip && cfg->showArms && cfg->items3D &&
            other.getTypeName() == "minecraft:shield" && !items::lookup("minecraft:shield");
        auto drawState = key != carried || state.equip.mainChanged(carried,Equip::token(actor->getCarriedItem())) ?
                         Gesture::Draw::Lower :
                         state.equip.mainPlaying() ? Gesture::Draw::Raise : Gesture::Draw::Ready;
        TriggerPress custom{};
        if ((pressed>>4) && packs && !replay && !blockMain && !blockOff && cfg->showArms && !binding &&
            (item.isNull() || handItem(item.getTypeName())))
            custom=inspect_timing::choose(bankForEquip.get(),packs->triggers,pressed>>4,!item.isNull(),!other.isNull());
        inspect = state.inspection.update(view.owner, key, other.isNull() ? -1 : int(other.getId()), tick,
            blockMain ? Grip::Fist : grip, blockOff ? Grip::Fist : offShield ? Grip::General : secondary,
            pressed & ShortcutInput::inspect, pressed & ShortcutInput::classic,
            !busy && !blocking && focused && !actor->mAttackAnim && !actor->mOAttackAnim, pressed & ShortcutInput::rework,
            grip == Grip::General ? item.getTypeName() : "",
            secondary == Grip::General ? other.getTypeName() : "",
            ctx.mFrameAlpha, motion_detail::tuning(*cfg,false).rate,drawState,custom);
        if (streamFrame.packet.kind==motion_stream::inspection && animate && key==carried &&
            !busy && !blocking && !blockMain && !blockOff && cfg->showArms) {
            inspect=streamFrame.inspect(key.actor,grip,offShield?Grip::General:secondary,
                item.isNull()?"":item.getTypeName(),other.isNull()?"":other.getTypeName(),
                packs?bankForEquip.get():nullptr);
        }
        if (inspect.actor && !inspect.offhand && !blockMain && (other.isNull() || !blockOff))
            inspectClip=inspection::findClip(bankForEquip.get(),inspect.clipName(),false,inspect.trigger);
        if (inspect.offhandClip() && !blockMain && !blockOff && !other.isNull() && cfg->showArms &&
            (item.isNull() || (!binding && handItem(item.getTypeName()))))
            offhandClip=inspection::findClip(bankForEquip.get(),inspect.clipName(),true,inspect.trigger);
        if (inspect.actor && !inspect.playable(offhandClip || (inspectClip && cfg->showArms && !item.isNull() &&
                                                !binding && handItem(item.getTypeName())))) {
            state.inspection.cancel();
            inspect={};
            inspectClip=nullptr;
            offhandClip=nullptr;
        }
        if (inspect.actor && inspect.replayProgress<0.f && packs && bankForEquip) {
            if (auto chosen=inspect.offhand?offhandClip:inspectClip)
                inspect=inspection::bindReplacement(state.inspection,inspect,*bankForEquip,*chosen);
        }
        if (inspect.actor && offShield) secondary = Grip::General;
        // Use the actual active hand and duration, including controller and touch.
        // The renderer can show a previous hotbar selection for several frames.
        auto const& selected=actor->getCarriedItem();
        auto const& secondaryStack=actor->getOffhandSlot();
        bool offUsing=remaining>0 && actor->mItemInUse->mSlot->mContainerId==ContainerID::Offhand;
        bool mainGuard=selected.getTypeName()=="minecraft:shield" && key==carried &&
            (remaining>0 ? !offUsing : blocking);
        bool offGuard=secondaryStack.getTypeName()=="minecraft:shield" && !other.isNull() &&
            secondaryStack.getId()==other.getId() && (remaining>0 ? offUsing : blocking && !mainGuard);
        bool released=selected.isNull() && item.getTypeName()=="minecraft:trident" && !remaining;
        auto* interaction=ctx.mClientInstance.getInput();
        bool useHeld=!replay && interaction && interaction->mInteractActive;
        if (!consume.active && animate && cfg->showArms && bankForEquip && !blockMain && !blockOff && !binding &&
            !inspect.actor && (key==carried || offGuard || released) && !actor->mDestroyingBlock &&
            !(state.attackEvent && state.swing.actor == key.actor && state.swing.tick >= tick-1)) {
            auto const& held = actor->getCarriedItem();
            auto const& off = actor->getOffhandSlot();
            auto const& id = held.getTypeName();
            auto const& offId = off.getTypeName();
            SpecialRoute::Input route;
            route.key = carried;
            route.id = held.isNull() ? std::string_view{} : std::string_view{id};
            route.off = off.isNull() ? std::string_view{} : std::string_view{offId};
            route.offId = off.isNull() ? -1 : int(off.getId());
            route.blocked = SpecialRoute::liveMap(item.getTypeName()) ||
                (!mainGuard && route.offId != (other.isNull() ? -1 : int(other.getId()))) ||
                (!offGuard && grip == Grip::Reserved && !SpecialRoute::supports(id) && id != "minecraft:spyglass") ||
                (secondary == Grip::Reserved && offId != "minecraft:shield");
            route.blocking = blocking;
            route.sneaking = actor->isSneaking();
            route.useHeld = useHeld && ctx.mClientInstance.isInGameInputEnabled();
            route.shieldPhysics=!cfg->disableArmPhysics && !cfg->disableNativeItemPhysics;
            if (route.shieldPhysics && (id=="minecraft:shield" || offId=="minecraft:shield"))
                route.shieldHit = actor->getStatusFlag(ActorFlags::BlockedUsingShield) ||
                                  actor->getStatusFlag(ActorFlags::BlockedUsingDamagedShield);
            route.usingItem = remaining > 0;
            if (route.usingItem) {
                auto const& active = *actor->mItemInUse;
                route.offUse = active.mSlot->mContainerId == ContainerID::Offhand;
                auto const& stack = route.offUse ? off : held;
                route.blocked |= stack.isNull() || active.mItem->isNull() || stack.getId()!=active.mItem->getId();
                // A charge from the previous slot can still be present
                // when the new slot holds another weapon of the same type.
                if (!route.blocked && !route.offUse && active.mSlot->mContainerId==ContainerID::Inventory &&
                    (id=="minecraft:trident" || SpecialPlayback::spearStage(id,0)) &&
                    !liveRangedUse(*actor,held,active)) route.blocked=true;
                if (!route.blocked) route.elapsed = active.getUsedDuration(actor->getEntityContext());
                if (!route.blocked && !route.offUse && !cfg->disableArmPhysics &&
                    SpecialPlayback::spearStage(id,route.elapsed)) {
                    // SpearStateMachine checks the crosshair on charge.
                    // This visual cue never reports or performs an attack.
                    auto const& aim=ctx.mClientInstance.getLatestHitResult();
                    bool tile=aim.mType==HitResultType::Tile;
                    float distanceSquared=-1;
                    if (tile) {
                        auto eye=actor->getEyePos();
                        float x=aim.mPos.x-eye.x,y=aim.mPos.y-eye.y,z=aim.mPos.z-eye.z;
                        distanceSquared=x*x+y*y+z*z;
                    }
                    route.spearHit=SpecialRoute::spearContact(aim.mType==HitResultType::Entity,
                                                            tile,distanceSquared);
                }
            }
            if (id == "minecraft:fishing_rod" && held.mItem)
                route.cast = held.mItem->getAnimationFrameFor(actor,false,&held,true) == 1;
            if (id == "minecraft:crossbow") {
                route.crossbowStack = rangedStackId(held);
                route.charged = held.mChargedItem && !held.mChargedItem->isNull();
                if (route.usingItem) route.quickCharge = EnchantUtils::getEnchantLevel(Enchant::Type::QuickCharge,held);
            }
            if (id == "minecraft:trident" && route.usingItem) {
                route.loyalty = EnchantUtils::hasEnchant(Enchant::Type::Loyalty,held);
                route.riptide = EnchantUtils::hasEnchant(Enchant::Type::Riptide,held);
            }
            if (streamFrame.packet.kind==motion_stream::bowDraw && id=="minecraft:bow" &&
                key==carried && !route.blocked && !route.offUse && !offGuard) {
                state.special.cancel();
                special=streamFrame.bow(bankForEquip.get());
                if (special.active) retainedPull=streamFrame.pull();
            } else {
                special = state.special.update(bankForEquip.get(),route,tick,ctx.mFrameAlpha,
                                               motion_detail::tuning(*cfg,false).rate);
                if(writing && special.active && special.action==SpecialPlayback::Action::Bow)
                    observed=motion_stream::Access::captureBow(state.special);
            }
        } else state.special.cancel();
        auto aux=[](ItemStack const& stack) {return stack.isNull()?-1:int(stack.getAuxValue());};
        bool attackingNow=state.swing.actor==key.actor && state.swing.tick>=tick-1 &&
                          (state.swing.action==Action::Swing || state.swing.action==Action::Mine);
        std::optional<bool> activeHornLeft;
        if (remaining>0 && !consume.active) {
            auto const& active=*actor->mItemInUse;
            auto const& hand=offUsing?secondaryStack:selected;
            if (!active.mItem->isNull() && !hand.isNull() && hand.getTypeName()=="minecraft:goat_horn" &&
                active.mItem->sameItemAndAuxAndBlockData(hand) && active.mItem->hasSameUserData(hand))
                activeHornLeft=offUsing;
        }
        bool hornShield=!blocking && secondary==Grip::Reserved && !other.isNull() && !secondaryStack.isNull() &&
            other.getTypeName()=="minecraft:shield" && other.getId()==secondaryStack.getId() &&
            !selected.isNull() && selected.getTypeName()=="minecraft:goat_horn";
        // Consume pending notifications even on a declined frame. Otherwise
        // a refused owner can leak an old use into the next view.
        useFrame=state.use.update(bankForEquip.get(),slot,view.owner,tick,ctx.mFrameAlpha,
            motion_detail::tuning(*cfg,false).rate,
            {carried,key,aux(selected)},
            {selection(*actor,secondaryStack),selection(*actor,other),aux(secondaryStack)},
            animate && cfg->showArms && (!busy || activeHornLeft) && !consume.suppressUse && !blocking &&
            !special.active && !special.hideHands && !blockMain && !blockOff && !binding &&
            grip!=Grip::Reserved && (secondary!=Grip::Reserved || hornShield) && ctx.mClientInstance.isInGameInputEnabled() &&
            !actor->mDestroyingBlock && !attackingNow,cfg->items3D ? potionModel : nullptr,
            activeHornLeft,useHeld,&state.ready[0],&animationMix);
        if (use.active) {
            auto const& event=state.use.source;
            if (cfg->enableParticles && event.accepted && event.input.kind==UseKind::Block &&
                event.input.triggerTick>=tick-2 && event.face<6) {
                auto type=particles::resolve(event.id);
                if (particles::placement(type))
                    emission.use={type,{event.hitX,event.hitY,event.hitZ},event.face,event.order};
            }
            if (hornShield && !useFrame.left && use.name=="use_horn") secondary=Grip::General;
            state.inspection.cancel();
            inspect={};
            state.swing={};
            state.attackEvent=false;
        }
        if (consume.active && !consume.left && !blocking && !other.isNull() && other.getTypeName()=="minecraft:shield" &&
            !secondaryStack.isNull() && secondaryStack.getId()==other.getId()) secondary=Grip::General;
        if (special.active) {
            if (grip == Grip::Reserved) grip = Grip::General;
            if (secondary == Grip::Reserved) secondary = Grip::General;
        } else if (animate && cfg->showArms && bankForEquip && !busy && !binding && !blockMain && !blockOff) {
            if (grip==Grip::Reserved && SpecialRoute::steadyGrip(item.getTypeName(),false)) grip=Grip::General;
            if (secondary==Grip::Reserved && SpecialRoute::steadyGrip(other.getTypeName(),true)) secondary=Grip::General;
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
        bool const materials=animate && cfg->showArms && !cfg->disableNativeItemPhysics &&
            !binding && (view.owner==Owner::Standalone || view.owner==Owner::Build || view.owner==Owner::Idle);
        for (int side=0;side<2;++side) {
            auto const& stack=side ? other : item;
            auto kind=materials && !(side ? blockOff : blockMain) && !stack.isNull()
                ? heldMaterial::identify(stack.getTypeName()) : heldMaterial::Kind::None;
            if (kind==heldMaterial::Kind::Mace && !(side ? third::equipped(secondaryStack,other) : carried==key))
                kind=heldMaterial::Kind::None;
            if (kind==heldMaterial::Kind::None) {
                state.materialHands[side]={};
                continue;
            }
            materialPose[side]=state.materialHands[side].pose(key,kind,state.mace,ctx.mFrameAlpha,
                dt,grounded,actor->isFlying(),delta.y,fall,jump);
        }
        if (cfg->enableParticles) {
            emission.sprint=sprint && (delta.x*delta.x+delta.z*delta.z>1.e-4f ||
                (movement && (movement->mMove->x!=0 || movement->mMove->y!=0)));
            emission.falling=!grounded && delta.y<-.03f && fall>0;
        }
        bool immersed = actor->isImmersedInWater();
        bool overlay = animate && bankForEquip && cfg->showArms && !riding && !actor->isGliding() &&
                       !inspect.actor && grip != Grip::Reserved && secondary != Grip::Reserved;
        if (!overlay) {
            state.traversal = {};
            state.crawl = {};
        }
        bool airAllowed = view.sway && animate && !riding && !actor->isGliding() &&
                          !input.climbing && !input.crawling && !input.swimming && !immersed;
        bool usePackMovement=!cfg->disableNewKeyframeMoves && airAllowed && bankForEquip &&
                             cfg->showArms && !actor->isInWater();
        if (!usePackMovement) state.packMovement.reset();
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
                state.packMovement.reset();
                state.traversal = {};
                state.crawl = {};
                count = 1;
            }
            bool crouch=actor->isSneaking() || (movement &&
                movement->mInputState->mFlagValues->test(unsigned(::MoveInputState::Flag::SneakInputCurrentlyDown)));
            bool allowed = !input.swimming && !input.crawling && !input.climbing && !riding &&
                           !actor->isSneaking() && !actor->isGliding() && !actor->isInWater() && !busy;
            bool wet = overlay && cfg->enableSwimAnimation && actor->isInWater();
            bool support = wet && supportedInWater(*actor);
            Traversal::Keys keys{};
            if (animate && bankForEquip && cfg->showArms) {
                sampleWorld(state,*actor,side,forward,wet,support,immersed,grounded,delta.y,fall,
                            input.swimming,cfg->enableSwimAnimation && overlay);
                // The four Java foot probes can still touch deep water at the
                // crest of a swim stroke after the native wet flag clears.
                // Preserve the original wet state for wading and drying.
                auto const& water=state.environment.water;
                if (water.needsStrokeSupport(state.environment.swimEnabled)) {
                    support=supportedInWater(*actor);
                    wet=true;
                }
                auto& ride=state.environment.ride;
                if (ride.kind==RidePlayback::Kind::Horse)
                    ride.mountedAt=mountClocks[slot].begin(key,ride.vehicle,tick);
                if (cfg->disableBoatFirstPersonAnimations) ride.disableRowing();
                bool waterInput=state.environment.swimEnabled && (wet || immersed || state.environment.water.shallow);
                if (movement && (ride.kind!=RidePlayback::Kind::None || waterInput)) {
                    if (ride.kind==RidePlayback::Kind::Boat) {
                        auto const& paddles=*movement->mIsPaddling;
                        ride.paddles(paddles[unsigned(SharedTypes::Side::Left)],
                                     paddles[unsigned(SharedTypes::Side::Right)]);
                    }
                    using F=::MoveInputState::Flag;
                    bool unlocked=ctx.mClientInstance.isInGameInputEnabled() &&
                        !movement->mFlagValues->test(unsigned(::MoveInputComponent::Flag::MoveInputStateLocked));
                    auto down=[&](F key) { return unlocked && movement->mInputState->mFlagValues->test(unsigned(key)); };
                    bool ul=down(F::UpLeft),ur=down(F::UpRight),dl=down(F::DownLeft),dr=down(F::DownRight);
                    keys={down(F::Up) || ul || ur,down(F::Down) || dl || dr,
                          down(F::Left) || ul || dl,down(F::Right) || ur || dr};
                    if (ride.kind!=RidePlayback::Kind::None)
                        ride.steer(keys.up,keys.down,keys.left,keys.right);
                }
            } else state.environment={};
            Traversal::Input motionInput{
                forward,side,delta.y,grounded,jump,input.climbing && cfg->enableClimbAnimation,
                wet,immersed && cfg->enableSwimAnimation,support,input.swimming,sprint,
                blockMain || busy || bool(actor->mAttackAnim) || bool(actor->mOAttackAnim),
                blockOff,keys
            };
            state.environment.water.moving=motionInput.waterIntent().any();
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
                state.air.sneak.step(airAllowed && crouch);
                if (usePackMovement) {
                    state.packMovement.step(*bankForEquip,{side,forward,std::hypot(delta.x,delta.z),
                        position.y,delta.y,sprint,grounded,actor->isFlying()});
                }
            }
            state.motionTick = tick;
        }
        if (state.boarding.retire(state.environment.ride,tick,state.use.source.input.triggerTick) &&
            use.name=="interact" && state.use.source.input.kind==UseKind::Entity) {
            state.use.cancel();
            useFrame={};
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
                    auto motion=state.air.travel(gait,ctx.mFrameAlpha,off,!cfg->disableArmPhysics);
                    if (usePackMovement && state.packMovement.active()) {
                        auto authored=state.packMovement.sample(*bankForEquip,ctx.mFrameAlpha,off);
                        motion=Traversal::blend(glm::mat4{1},motion,authored.procedural)*authored.transform(off);
                    }
                    (off ? offTravel : travel)=motion;
                }
                return p;
            };
            if (!blockMain) right = pose(false);
            if (!blockOff && (freeLeft || !other.isNull() || stroke[1].weight > 0 || low[1].active)) left = pose(true);
        }
        bool switching=animate && cfg->showArms && bankForEquip && !busy && !blockMain && !blockOff &&
            !special.active && !use.active && !inspect.actor &&
            (state.equip.mainPlaying() || state.equip.mainChanged(carried,Equip::token(selected)));
        if (switching) {
            state.miningInput={};
            state.mining={};
            state.punch={};
            state.strike.cancel();
            state.attackEvent=false;
        }
        if (busy || blockMain || special.active || use.active || switching) state.swing = {};
        swing = state.swing;
        bool bare = animate && !use.active && !special.active && !blockMain && !busy && item.isNull() &&
                    !vanillaEmpty && !inspect.actor;
        punch = state.punch.update(bankForEquip.get(),bare ? swing : Swing{},key.actor,tick,
                                   ctx.mFrameAlpha,motion_detail::tuning(*cfg,false).rate);
        // Bedrock emits repeated Mine swings during one destruction gesture.
        // Only the visual track is routed here. Native attacks keep priority.
        bool digging = focused && actor->mDestroyingBlock;
        bool miningEvent = swing.actor == key.actor && swing.action == Action::Mine;
        bool attacking = state.attackEvent && swing.actor == key.actor && swing.action == Action::Swing;
        if (cfg->enableParticles && animate && !busy && !switching && !use.active && !inspect.actor) {
            emission.mining=digging && ctx.mClientInstance.getLatestHitResult().mType==HitResultType::Tile;
            if (swing.tick>=tick-1) {
                if (miningEvent) emission.mine=swing.tick;
                if (attacking) emission.attack=swing.tick;
            }
        }
        bool mineGrip = grip != Grip::Reserved ||
            (!binding && !item.isNull() && Mining::spear(item.getTypeName()));
        bool canMine = animate && !vanillaEmpty && !switching && !use.active && !special.active && focused && !blockMain && !busy && !inspect.actor &&
                       (item.isNull() || cfg->showArms) && mineGrip &&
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
        if (streamFrame.packet.kind==motion_stream::strike && animate && key==carried && !busy &&
            !blocking && !blockMain && !inspect.actor && !mine.active && !use.active && !special.active &&
            !item.isNull() && cfg->showArms && secondary!=Grip::Reserved && strikeItem(item.getTypeName())) {
            hit=streamFrame.hit(bankForEquip.get());
            if (hit.active && grip==Grip::Reserved) grip=Grip::General;
        }
        if (streamFrame.packet.kind==motion_stream::bareStrike && bare && key==carried && !blocking)
            punch=streamFrame.punch(bankForEquip.get());
        if (streamFrame.packet.kind==motion_stream::miningStroke && animate && key==carried && !busy &&
            !blocking && !blockMain && !inspect.actor && !use.active && !special.active && !vanillaEmpty &&
            (item.isNull() || cfg->showArms) && mineGrip && secondary!=Grip::Reserved) {
            bool cube=!item.isNull() && item.mBlock && item.mBlock->mDirectData->mIsFullBlock;
            mine=streamFrame.mine(bankForEquip.get(),item.isNull()?"":item.getTypeName(),cube);
            if(mine.active){punch={};hit={};}
        }
        if(mine.active && grip==Grip::Reserved && mineGrip) grip=Grip::General;
        if(writing){
            if(mine.active)observed=motion_stream::Access::capture(state.mining);
            else if(hit.active)observed=motion_stream::Access::capture(state.strike);
            else if(punch.active)observed=motion_stream::Access::capture(state.punch);
        }
        auto weapon=Change::kind(item.getTypeName());
        auto offWeapon=Change::kind(other.getTypeName());
        // Keep the last observed hands through draws, charges and drinks.
        // A cancellation with consume.sync may itself be the slot change.
        auto hold=Change::occupation(special,remaining>0 || blocking,consume.active,
                                     use.active,consume.active?consume.left:useFrame.left);
        bool changesAllowed=animate && cfg->showArms && !special.hideHands && !inspect.actor &&
            !blockMain && !blockOff &&
            (grip!=Grip::Reserved || weapon!=Change::Kind::Ordinary) &&
            (secondary!=Grip::Reserved || offWeapon==Change::Kind::Shield) &&
            (item.isNull() || binding || rightHook || handItem(item.getTypeName()));
        Change::Hands held{Equip::token(selected),Equip::token(secondaryStack)};
        bool canPass=changesAllowed && hold==Change::Hold::Free && state.equip.wantsPass(held) &&
            !binding && !riding && !input.swimming && !input.climbing &&
            !input.crawling && !immersed && !actor->isGliding() && !stroke[0].weight && !stroke[1].weight &&
            !low[0].active && !low[1].active && !cfg->blockedHand(selected.getTypeName(),secondaryStack.getTypeName()) &&
            handoff.prepare(selected,secondaryStack,item,other,*cfg,
                !screen.isDrawingUI && !screen.isDrawingPersistentUIElement && !ctx.mIsRenderingOnMap &&
                !screen.camera.worldMatrixStack->stack->empty() && !screen.camera.viewMatrixStack->stack->empty() &&
                state.nativeTransfer.accepts(carried,actor->mLevel,held,tick));
        change=state.equip.update(bankForEquip.get(),carried,actor->mLevel,view.owner,tick,ctx.mFrameAlpha,
            motion_detail::tuning(*cfg,false).rate,held,
            {Equip::token(item),Equip::token(other)},changesAllowed,canPass,
            lanternMain && !selected.isNull() && third::lantern(selected.getTypeName()),
            lanternOff && !secondaryStack.isNull() && third::lantern(secondaryStack.getTypeName()),
            Change::kind(selected.getTypeName()),Change::kind(secondaryStack.getTypeName()),hold,
            selectedVisual && state.display.forced);
        if (rangedWeapon && item.getTypeName()=="minecraft:crossbow") {
            auto charge=[](ItemStack const& stack) {
                return stack.mChargedItem && !stack.mChargedItem->isNull() ?
                    stack.mChargedItem->getTypeName() : std::string{};
            };
            bool outgoing=(change.mainActive && !change.raising) || state.equip.mainChanged(carried,held.main);
            projectile=state.ranged.select(carried,item.getId(),outgoing,tick,charge(selected),charge(item));
            finalPull=state.ranged.finalPull(carried,rangedStackId(selected),tick,remaining,rangedUse,
                !outgoing && projectile.empty() && special.meshStarted &&
                special.action==SpecialPlayback::Action::Load);
        } else state.ranged={};
        if(changesAllowed && !change.mainActive && hold==Change::Hold::Free) {
            if(hit.active)state.equip.rememberAction({hit.hand.arm,
                Traversal::strikeGrip(hit.hand,item.getTypeName(),customModel)});
            else if(mine.active)state.equip.rememberAction({mine.hand.arm,
                item.isNull() || customModel?mine.hand.item:Traversal::toolGrip(mine.hand,item.getTypeName())});
            else if(punch.active)state.equip.rememberAction({punch.travel,punch.travel});
        }
        playing=change.mainActive || change.offActive;
        // The inventory already names the destination hand. During the
        // transfer both wrists need the same tuning until the catch.
        if (change.transfer && third::lantern(handoff.id)) {
            if (!lights) lights=lanternMeshes.load();
            lanternMain=lanternOff=bool(lights);
        }
        // Idle attachment handling is unchanged outside the equip window.
        if (playing && grip==Grip::Reserved && weapon!=Change::Kind::Ordinary) grip=Grip::General;
        if (playing && secondary==Grip::Reserved && offWeapon==Change::Kind::Shield) secondary=Grip::General;
        // A right-hand throw-ready pose passes the bottle from the empty
        // support hand. Never replace another stack for that gesture.
        bool availablePose=cfg->items3D && cfg->showArms && animate && bankForEquip && !binding &&
                           !blockMain && !blockOff && !actor->mRemoved;
        bool freePose=!busy && !special.active && !use.active && !inspect.actor && !hit.active &&
                      !mine.active && !punch.active && !blocking && !actor->mAttackAnim &&
                      !actor->mOAttackAnim && !actor->mDestroyingBlock;
        for (bool off : {false,true}) {
            auto const& source=off ? other : item;
            auto id=source.isNull() ? std::string{} : source.getTypeName();
            if (!availablePose || potions::equip(id,off).empty() || (!off && !other.isNull()) ||
                (!off && (!customModel || key!=carried || !potionModel(id,false))) ||
                !potions::readySource(source,off?secondaryStack:selected,secondaryStack,off) ||
                !potionModel(id,true)) {
                state.ready[off]={};
                continue;
            }
            bottleHands=thirdMeshes.load();
            if (!bottleHands || !bottleHands->profiles.contains(id)) continue;
            auto bottleKey=selection(*actor,source);
            if (off) bottleKey.slot=-1;
            ready=state.ready[off].update(bankForEquip.get(),bottleKey,aux(source),id,off,
                tick,ctx.mFrameAlpha,motion_detail::tuning(*cfg,false).rate,
                freePose && !change.transfer && (off || !change.mainActive || change.raising));
            if (ready.active) {
                if (off) change.offActive=false;
                else change.mainActive=change.offActive=false;
                playing=change.mainActive || change.offActive;
            }
        }
        // Only the offhand owns the live raster. Keep the ordinary primary
        // renderer and its wrist, even when no replacement pack is selected.
        if (animate && mapGrip && mapGrip->hands.off && !mapGrip->hands.main &&
            secondary==Grip::Reserved && allowLocal && !busy && !blocking && !rangedWeapon &&
            !inspect.actor && !playing && !selectedVisual && !special.active && !use.active &&
            !consume.sync && third::equipped(actual,item)) {
            auto const id=item.getTypeName();
            bool sameModel=attachment && meshBank && meshBank->contains(id) && attachment==&meshBank->at(id);
            mapSupport=maps::companion(id,sameModel) && (!attachment || sameModel || attachable::handheld(id));
        }
        bool mapLantern=mapSupport && lanternMain;
        // Explicit actions own their hands. Keep the background movement
        // clocks current so finishing an action does not restart a stroke.
        bool available=animate && cfg->showArms && !binding && grip!=Grip::Reserved && secondary!=Grip::Reserved;
        bool occupied=busy || playing || ready.active || inspect.actor || special.active || use.active ||
                      hit.active || mine.active || punch.active || actor->mAttackAnim || actor->mOAttackAnim;
        auto q=state.environment;
        q.dt=dt;
        q.water.jump=jump;
        q.lanternMain=lanternMain;
        q.lanternOff=lanternOff;
        q.disablePhysics=cfg->disableNativeItemPhysics;
        q.water.mainBusy=q.ride.mainBusy=blockMain || occupied || low[0].active;
        q.water.offBusy=q.ride.offBusy=blockOff || occupied || low[1].active;
        if (q.ride.kind!=RidePlayback::Kind::None && !inspect.actor && !hit.active && !mine.active &&
            !punch.active && !actor->mAttackAnim && !actor->mOAttackAnim) {
            auto& ride=q.ride;
            ride.mainBusy=blockMain || change.mainActive || change.transfer;
            ride.offBusy=blockOff || change.offActive || change.transfer;
            if (consume.active) ride.claim(consume.left,consume.dual,0.f);
            else if (special.active) ride.claim(special.left,special.dual,
                special.action==SpecialPlayback::Action::Guard ? 1.f-special.weight : 1.f);
            else if (use.active) ride.claim(useFrame.left,use.dual);
            else if (busy) ride.claim(offUsing);
            if (ready.active) ride.claim(ready.left,!ready.left);
        }
        if (mapLantern) q.water.offBusy=q.ride.offBusy=true;
        q.water.offItem=!other.isNull();
        auto const mainType=item.isNull()?std::string{}:item.getTypeName();
        q.water.mainId=mainType;
        auto const offType=other.isNull()?std::string{}:other.getTypeName();
        q.water.offId=offType;
        if ((available || (animate && mapArm)) && !blockMain &&
            (view.owner==Owner::Standalone || view.owner==Owner::Build ||
             view.owner==Owner::Idle)) {
            using Phase=ArmEffects::Equip;
            auto phase=change.name=="hand_in"?Phase::In:change.name=="hand_out"?Phase::Out:Phase::None;
            bool hotOff=!secondaryStack.isNull() && ArmEffects::hot(secondaryStack.getTypeName());
            auto otherPhase=change.offActive && !change.transfer ? (hotOff?Phase::In:Phase::Out) : Phase::None;
            overlays=effects::states[slot].sample(key,tick,ctx.mFrameAlpha,
                !actual.isNull() && ArmEffects::hot(actual.getTypeName()),hotOff,phase,otherPhase,
                {cfg->enableFreezeShake,cfg->enableFreezeArmOverlay,cfg->enableMud,cfg->enableBurn});
        }
        q.ride.mainItem=RidePlayback::Input::occupiesGrip(mainType);
        q.ride.offItem=RidePlayback::Input::occupiesGrip(offType);
        q.dive=state.traversal.current.mode==Traversal::Dive;
        q.flight.disabled=!cfg->enableElytraFlightAnimation;
        q.flight.swimTrack=q.dive;
        q.flight.offChanging=change.offActive;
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
        if (animate && cfg->showArms && cfg->items3D && !cfg->disableResourcePackModelParts && !binding &&
            (view.owner==Owner::Standalone || view.owner==Owner::Build || view.owner==Owner::Idle)) {
            parts::Input in{};
            in.actor=key.actor; in.dimension=key.dimension; in.tick=tick;
            in.active=!cfg->disableNativeItemPhysics;
            auto const& rot=actor->getRotation();
            auto offsets=state.gait.pendulumOffset();
            in.dt=dt; in.partial=ctx.mFrameAlpha; in.pitch=rot.x;
            in.lateral=offsets.x; in.forward=offsets.y; in.jump=state.air.height;
            in.walkSpeed=q.motion.walkSpeed; in.walkPhase=q.motion.walkPhase;
            in.vertical=q.motion.vertical; in.grounded=q.motion.grounded;
            partInput=state.partsClock.frame(in,rot.y,
                hit.active || mine.active || (special.active && !special.left) || (use.active && !useFrame.left),
                (special.active && special.left) || (use.active && useFrame.left));
        }
        ReactionPlayback::Input edge;
        edge.primaryBusy=occupied || !available || blockMain || blockOff;
        edge.offItem=!other.isNull();
        auto reaction=reactions[slot].sample(bankForEquip.get(),tick,ctx.mFrameAlpha,edge);
        // The independent lantern pack keeps its hook motion in both item modes.
        world=state.mobility.update((available || mapLantern)?bankForEquip.get():nullptr,key,
            other.isNull()?-1:int(other.getId()),tick,ctx.mFrameAlpha,q,stroke,reaction);
        if(paddlePass::installed && available && !reaction.active && !occupied && !change.transfer &&
           !change.mainActive && !change.offActive && q.ride.kind==RidePlayback::Kind::Boat &&
           !world.offDrop && bankForEquip && cfg->showArms &&
           (stroke[0].weight>=1 || stroke[1].weight>=1)) {
            row.emplace(paddlePass::Capture{state.mobility.ride,q.ride,key,
                other.isNull()?-1:int(other.getId()),view.owner,&ctx,bankForEquip.get()});
        }
        if (bare && !riding && !actor->isGliding() && !immersed &&
            !input.swimming && !input.crawling && !input.climbing && !low[0].active)
            emptyWeight=state.gait.emptyWeight(ctx.mFrameAlpha)*(1.f-stroke[0].weight);
        if (freeLeft) emptyLeftWeight=state.gait.emptyWeight(ctx.mFrameAlpha);
        // Consume cues once per local playback under the same lock as Gesture.
        // The sound engine is called outside the lock, after pose selection.
        if (liveAudio && inspect.actor && hasInspectionAudio.load()) {
            auto progress=inspect.progress(Frame{tick,ctx.mFrameAlpha},motion_detail::tuning(*cfg,false).rate);
            inspectionSounds=state.audio.sample(inspect,inspect.offhand ? offhandClip : inspectClip,
                                                progress,inspect.replayProgress>=0.f?0.f:cfg->inspectVolume);
        } else if (audioPass) state.audio={};
    }
    auto audible=liveAudio ? ClipVoices::inspection(inspect,motion_detail::tuning(*cfg,false).rate)
                          : ClipVoices::Playback{};
    if (liveAudio && special.bowStart>=0)
        audible={key.actor,special.bowStart,InspectStyle::None,special.left,0,special.bowEnd};
    reconcile(audible);
    if (!animate || special.hideHands || (blocking && !special.active) ||
        (!blocking && *actor->mSwingingHand==HandSlot::Offhand &&
         !(use.active && useFrame.left) && !(consume.active && consume.left))) return draw();
    auto profilesNow = profiles::read();
    profiles::Pose tuned{}, tunedOff{};
    if (profilesNow && !profilesNow->empty()) {
        if (change.transfer && handoff.held) {
            // The renderer's stack can switch before the hands actually meet.
            auto pose=[&](bool left) {
                auto held=editor::resolve(*profilesNow,*handoff.held,left);
                return editor::duringPass(*profilesNow,held,left,change.profile);
            };
            tuned=pose(false);
            tunedOff=pose(true);
        } else {
            if (!blockMain) tuned = editor::resolve(*profilesNow,item,false);
            if (!blockOff) tunedOff = editor::resolve(*profilesNow,other,true);
        }
    }
    if (mapSupport) secondary=Grip::General;
    bool const nativePaper=mapGrip && mapGrip->hands.main && !mapGrip->hands.off &&
        !other.isNull() && !blockOff && !busy && !blocking && !inspect.actor && !playing &&
        !selectedVisual && !special.active && !use.active && !consume.sync && !ready.active &&
        maps::leftCompanion(other.getTypeName(),third::equipped(actor->getOffhandSlot(),other),
                            bool(items::lookup(other.getTypeName())));
    if (nativePaper) grip=Grip::General;
    if (secondary == Grip::Reserved || grip == Grip::Reserved) {
        bool const edit=!busy && (tuned!=profiles::Pose{} || tunedOff!=profiles::Pose{});
        bool const layers=animate && mapArm && overlays.hands[0].visible();
        bool const fire=animate && mapArm && actor->isOnFire() && flames::enabled(*cfg,view.owner) &&
                        effects::skinType(*actor)!=ArmEffects::Skin::Unsupported;
        auto const plate=animate && mapArm && !blockMain
            ? effects::armorLayer(*actor,ctx,*cfg,view.owner,true,false) : Pass::Armor{};
        if (!edit && !layers && !fire && !plate.hands.context) return draw();
        Pass native{actor,*screen.camera.worldMatrixStack,{},item.isNull()?-1:int(item.getId()),false,{},0,{},false};
        auto clearPass=gsl::finally([&] {
            current=nullptr;
            if (mapGrip) mapGrip->layers=nullptr;
        });
        if (layers || fire || plate.hands.context) {
            native.plate=plate;
            native.tick=tick;
            native.effects=overlays;
            native.effects.hands[1]={};
            if (layers) native.effectContext=&ctx;
            if (fire) native.flame={&ctx,true,false};
            mapGrip->layers=&native;
        }
        // Keep unedited native paper and player draws entirely independent.
        if (edit) {
            native.travel=editor::delta(tuned.arm,{});
            native.itemTravel=native.travel*editor::delta(tuned.item,{});
            native.offTravel=editor::delta(tunedOff.arm,{})*editor::delta(tunedOff.item,{});
            current=&native;
        }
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
    bool const streamRod=replay && stream.cameraMode==PLAYBACK_CAMERA_FIRST_PERSON &&
        stream.followedActorRuntimeId && customModel && !binding && !item.isNull() &&
        item.getTypeName()==fishing::rod && !blockMain && !busy && !selectedVisual &&
        (frame.previousSwing || frame.swing) && !special.active;
    if(change.mainActive || inspect.replayProgress>=0.f || streamRod)frame.previousSwing=frame.swing=0.f;
    if (selectedVisual || change.mainActive || lanternMain || (ready.active && !ready.left)) frame.previousHeight = frame.height = 1.f;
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
        auto fallbackUse = consumeKind(item);
        if (fallbackUse == Use::None) return draw();
        motion = sampleUse(fallbackUse, item.mItem->getMaxUseDuration(&item), remaining, frame.partial,
                           motion_detail::tuning(*cfg, false).rate);
    } else {
        if (!blockMain) motion = sampleHand(frame, swing, key.actor, *cfg, input, inspect, false, false, &right);
        if (!blockOff && (freeLeft || !other.isNull() || (inspect.actor && cfg->showArms))) {
            auto const& off = hands[HandSlot::Offhand];
            Frame support = frame;
            support.grip = secondary;
            support.previousHeight = off.mPreviousHeight;
            support.height = off.mHeight;
            if(change.offActive || lanternOff || freeLeft)support.previousHeight=support.height=1.f;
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
    if (pass.show && item.mItem && (binding || rightHook || handItem(item.getTypeName()))) {
        pass.mount = grip == Grip::Blade ? Mount::Sword :
                    pass.sprite || item.mItem->isHandEquipped() ? Mount::Handle :
                    item.mBlock ? Mount::Block : Mount::Flat;
    }
    if (selectedVisual) pass.switchVisual=&item;
    pass.binding = std::move(binding);
    pass.modelsEnabled = customModel && pass.show;
    pass.companion=cfg->items3D && bool(meshes.load());
    if (pass.modelsEnabled) pass.drawBank=meshBank;
    pass.offUseTicks=remaining;
    RangedAttachment ranged;
    if (rangedWeapon && pass.modelsEnabled) {
        ranged=rangedAttachment(ctx,*actor,item,meshBank.get(),remaining,special.meshStarted,projectile,finalPull,retainedPull);
        attachment=ranged.model;
        // A missing draw stage belongs to the native attachable. The
        // ordinary item path only knows the unloaded standby model.
        if (!attachment) pass.drawBank.reset();
    }
    if (attachment && pass.modelsEnabled) {
        pass.attachment = &item;
        pass.attachmentModel = attachment;
        pass.heldWorld=heldModel && heldModel==attachment;
        pass.attachmentFallback = toolFallback ? toolFallback : ranged.fallback;
        if (pass.heldWorld && meshBank && meshBank->contains(item.getTypeName()))
            pass.attachmentFallback=&meshBank->at(item.getTypeName());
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
    if (retainedPull>=-1) {
        pass.useTicks=retainedPull<0 ? 0 : 1;
        pass.elapsedUse=float(retainedPull);
    }
    if (consume.active) {
        pass.consumeVisual=consumption.visual.get();
        pass.consumeLeft=consume.left;
        pass.offCompleted=consume.left && consumption.completed;
        if (!consume.left && consumption.completed) {
            pass.useTicks=0;
            pass.elapsedUse=item.getTypeName()=="minecraft:honey_bottle" ? 40.f : 32.f;
        }
    }
    pass.partInput=partInput;
    pass.mapSupport=mapSupport;
    pass.actor = key.actor;
    pass.subclient = slot;
    if (cfg->enableCameraAnimations && mountViews[slot].actor && mountViews[slot].matches(key,horseId(*actor),tick))
        pass.mountView=mountViews[slot];
    pass.tick = tick;
    // Only after the owning provider has released both hands. Inspections
    // stop immediately on a swing, slot change, item use or ownership change.
    clips::Hand inspectOff{glm::mat4{1},glm::mat4{1}};
    bool inspectDual{};
    if (offhandClip && inspect.actor == key.actor && (item.isNull() || pass.mount != Mount::Native) &&
        !busy && !frame.previousSwing && !frame.swing) {
        auto u = inspect.progress(frame, motion_detail::tuning(*cfg, false).rate);
        if (u < 1.f) {
            auto pose = inspection::offhand(*offhandClip,inspect,u,!item.isNull());
            pass.inspectMesh = true;
            pass.other = {};
            pass.hideOff = false;
            pass.brace = brace = 0.f;
            // The normal offhand draw below is the only owner of this
            // arm. It builds the sleeve and item from the same pose.
            inspectOff = pose.held;
            inspectDual = true;
            if (pose.movesMain) {
                pass.motion = {};
                travel = pose.main.arm;
                pass.itemTravel = pose.main.item;
                pass.hideMain = !item.isNull() && !pose.showsMain;
            } else {
                pass.itemTravel = travel;
                if (item.isNull()) emptyWeight = 1.f;
            }
            if (!pose.prop.empty()) {
                propScope.visible = true;
                pass.prop = propScope.cache.get(*actor,pose.prop);
                pass.context = &ctx;
                pass.renderer = this;
                pass.propMain = true;
                pass.propPose = inspection::propFrame(pose.main.item,pose.prop=="minecraft:diamond_ore",false);
            }
        }
    }
    if (inspectClip && inspect.actor == key.actor && (other.isNull() || cfg->showArms) &&
        !busy && !frame.previousSwing && !frame.swing) {
        auto u = inspect.progress(frame, motion_detail::tuning(*cfg, false).rate);
        if (u < 1.f) {
            auto const time = u * inspectClip->length;
            auto const supportCues=inspection::supportAt(inspect,*inspectClip,time);
            if (inspection::direct(pass.modelsEnabled,pass.show,bool(pass.binding),pass.mount,item.getTypeName())) {
                    // Keep the same shoulder, item profile and projection as idle.
                    // The clip already includes the entire motion of both arms.
                    pass.inspectMesh = true;
                    pass.motion = {};
                    auto const entered=u*inspect.seconds();
                    auto mainPose=inspection::enter(inspection::at(*inspectClip,time,false),entered,false);
                    travel = mainPose.arm;
                    pass.itemTravel = mainPose.item;
                    pass.brace = brace = 0.f;
                    bool const occupied = !other.isNull();
                    bool const itemShown = occupied && supportCues.visible;
                    if (occupied) {
                        pass.other = {};
                        pass.hideOff = !itemShown;
                    }
                    if (supportCues.moves(occupied)) {
                        auto id = supportCues.prop;
                        bool ore = id == "minecraft:diamond_ore";
                        auto support=inspection::enter(inspection::at(*inspectClip,time,true,ore),entered,true);
                        if (occupied) support = inspection::settle(support,(1.f-u)*inspect.seconds());
                        inspectOff = support;
                        inspectDual = occupied;
                        // A visible item sets its own sleeve below.
                        if (!itemShown) {
                            pass.sleeve = travelSleeve(mainPose.arm,support.arm);
                            pass.brace = brace = 1.f;
                        }
                        if (!id.empty()) {
                            propScope.visible = true;
                            pass.prop = propScope.cache.get(*actor,id);
                            pass.context = &ctx;
                            pass.renderer = this;
                            pass.propPose = inspection::propFrame(support.item,ore);
                        }
                    }
                } else if (other.isNull()) {
                    auto raw = clips::rebase(bankForEquip->sample(*inspectClip, time, false), bankForEquip->rig.sides[0], false);
                    pass.matrices = clips::frameInspection(raw);
                    pass.authored = true;
                    if (pass.show && supportCues.bare) {
                        auto off = clips::rebase(bankForEquip->sample(*inspectClip, time, true), bankForEquip->rig.sides[1], true);
                        auto support = clips::frameSupport(raw, pass.matrices, off);
                        pass.supportArm = support.arm;
                        pass.sleeve = clips::supportBonePose(pass.matrices.arm, clips::alignSupport(support.arm));
                        if (auto id = supportCues.prop; support.itemVisible && !id.empty()) {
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
    // McClipSounds applies 0.25 to file effects. Inspect volume is
    // specific to inspections and does not mute the draw of a bow.
    auto playCue=[&](char const* sound,float volume,float pitch) {
        try {
            auto engine=ctx.mClientInstance.getSoundEngine();
            auto handle=engine->playUI(sound,volume,pitch);
            voices.retain(engine.operator->(),actor->mLevel,audible,handle);
        } catch (...) {} // A missing optional sound must not affect use.
    };
    if (liveAudio && special.loadBow && hasInspectionAudio.load()) playCue("fabs_punchy.bow.load",.25f,1.f);
    if (liveAudio && inspectionSounds.count && (pass.inspectMesh || pass.authored))
        inspectionSounds.dispatch(playCue);
    pass.view = &*screen.camera.viewMatrixStack;
    pass.travel = travel;
    if (!pass.inspectMesh) pass.itemTravel = travel;
    pass.offTravel = offTravel;
    auto offArm = offTravel;
    if (inspectDual) {
        offArm = inspectOff.arm;
        pass.offTravel = inspectOff.item;
        pass.changingOff = true;
    }
    pass.useArmFrame = pass.inspectMesh || (!pass.authored && !blockMain && !brace &&
                       (pass.mount != Mount::Native || item.isNull()));
    if (playing && pass.useArmFrame && !pass.inspectMesh) {
        if (change.mainActive) {
            pass.changingMain=true;
            pass.travel=travel*change.main.arm;
            pass.itemTravel=travel*change.main.item;
        }
        if (change.offActive) {
            pass.changingOff=true;
            offArm=offTravel*change.off.arm;
            pass.offTravel=offTravel*change.off.item;
        }
        if (change.transfer) {
            if (handoff.worldRoute) {
                handoff.worldMesh=heldWorldModel(ctx,*actor,slot,change.left,handoff.id,*cfg,liveAudio);
                if (handoff.worldMesh) {
                    // Only the transfer owns this mesh until the catch. Keeping the
                    // stationary wrist attachment here would draw it a second time.
                    pass.attachment=nullptr;
                    pass.switchVisual=nullptr;
                }
            }
            if (!handoff.worldRoute || handoff.worldMesh) pass.handoff=&handoff;
        }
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
            }
            if (special.action==SpecialPlayback::Action::Bow && ranged.fallback && ranged.model) {
                auto t=std::clamp((special.time-.5f)/.9f,0.f,1.f);
                auto draw=t*t*(3.f-2.f*t)*special.weight;
                // Punchy 3.2d holds the drawn bow below the reticle. Compensate
                // for Bedrock's projection around the hand, preserving the grip.
                pass.motion.x-=.055f*draw;
                pass.motion.y+=.045f*draw;
                pass.motion.z-=.08f*draw;
                auto palm=glm::vec3(pass.travel*glm::vec4(palmPosition(armModelFrame()),1.f));
                auto pivot=glm::translate(glm::mat4{1},palm);
                pivot=glm::rotate(pivot,-.115f*draw,{0,0,1});
                pass.itemTravel=glm::translate(pivot,-palm)*pass.itemTravel;
                auto arm=glm::rotate(pivot,.36f*draw,{0,1,0});
                arm=glm::rotate(arm,-.31f*draw,{1,0,0});
                pass.travel=glm::translate(arm,-palm)*pass.travel;
                if (special.dual && other.isNull() && special.meshStarted) {
                    // The legacy bow pack puts its nock on the fourth corner
                    // of the upward arrow face. Follow the actual draw stage.
                    for (auto const& layer:*ranged.model) {
                        if (!layer.texture.ends_with("/arrow") || layer.quads.size()!=6) continue;
                        auto const& v=layer.quads[4][3];
                        auto arrow=wristMatrix(pass.motion)*pass.itemTravel*bowSocket()*glm::vec4(v.x,v.y,v.z,1.f);
                        auto hand=wristMatrix(pass.other,true)*offArm*armFrame(true)*glm::vec4(1,8,0,1);
                        auto amount=glm::smoothstep(.5f,.85f,special.time)*special.weight;
                        auto move=(glm::vec3(arrow-hand)+glm::vec3{.02f,-.085f,.01f})*amount;
                        pass.other.x-=move.x;
                        pass.other.y+=move.y;
                        pass.other.z-=move.z;
                        break;
                    }
                }
            }
            if (special.dual && other.isNull()) {
                pass.sleeve = travelSleeve(wristMatrix(pass.motion)*pass.travel,wristMatrix(pass.other,true)*offArm);
                // SpecialPlayback::fade already blends the full support transform.
                // A fractional brace would fade its yaw a second time in Molang.
                pass.brace = brace = 1.f;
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
        auto supportFlint=[&](bool main,glm::mat4 const& travel) {
            if (use.supportItem.empty())return;
            propScope.visible=true;
            pass.context=&ctx;
            pass.renderer=this;
            pass.prop=propScope.cache.get(*actor,use.supportItem);
            pass.propMain=main;
            pass.propPose=travel*UsePlayback::flintSocket(!main);
        };
        if (useFrame.left) {
            offArm=offTravel*use.hand.arm;
            pass.offTravel=offTravel*(other.isNull()?use.hand.item:
                Traversal::strikeGrip(use.hand,other.getTypeName(),false,true));
            if (use.dual && item.isNull() && !blockMain) {
                pass.travel=travel*use.support.arm;
                pass.itemTravel=travel*use.support.item;
                supportFlint(true,wristMatrix(right)*pass.itemTravel);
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
                supportFlint(false,wristMatrix(left,true)*pass.offTravel);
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
        if (!change.offActive && !hit.active && low[1].active && stroke[1].weight == 0 && !blockOff && !vanillaLeft) {
            offArm = pass.offTravel = armFrame(true) * low[1].arm * glm::inverse(armFrame(true));
            if (other.isNull()) {
                if (!freeLeft) pass.offTravel[3].y -= low[1].drop/16.f;
                pass.sleeve = travelSleeve(wristMatrix(pass.motion)*pass.travel,wristMatrix(left,true)*pass.offTravel);
                pass.brace = brace = 1.f;
            }
        } else if (!change.offActive && !hit.active && stroke[1].weight > 0 && !blockOff && !vanillaLeft) {
            auto const& gripFrame = stroke[1].hand;
            auto base=freeLeft ? emptyArmTravel(offTravel,emptyLeftWeight,true) : offTravel;
            auto support = Traversal::blend(base,gripFrame.arm,stroke[1].weight);
            offArm = support;
            pass.offTravel = Traversal::blend(offTravel,gripFrame.item,stroke[1].weight);
            if (other.isNull()) {
                if (!freeLeft) support[3].y -= 1.f-stroke[1].weight;
                pass.sleeve = travelSleeve(wristMatrix(pass.motion)*pass.travel,wristMatrix(left,true)*support);
                pass.brace = brace = 1.f;
            }
        }
    }
    if (consume.active && pass.useArmFrame) {
        if (consume.left) {
            offArm=consume.hand.arm;
            pass.offTravel=consume.hand.item;
            if (consume.dual && item.isNull() && !blockMain) {
                pass.travel=consume.support.arm;
                pass.itemTravel=consume.support.item;
            }
        }
        else {
            pass.travel=consume.hand.arm;
            pass.itemTravel=consume.hand.item;
            if (consume.dual && other.isNull() && !blockOff) {
                offArm=consume.support.arm;
                pass.sleeve=travelSleeve(pass.travel,offArm);
                pass.brace=brace=consume.weight;
            }
        }
    }
    if (pass.useArmFrame && !change.mainActive && emptyWeight > 0)
        pass.travel = emptyArmTravel(pass.travel,emptyWeight);
    if (pass.useArmFrame && !pass.authored && !pass.inspectMesh && !inspect.actor && !pass.binding) {
        // Single-hand use bypasses the ordinary traversal branch. Keep
        // the other wrist on its mount, including an empty support arm.
        if (world.mountedPartner[0]) {
            pass.travel=stroke[0].hand.arm;
            pass.itemTravel=stroke[0].hand.item;
        }
        if (world.mountedPartner[1]) {
            offArm=stroke[1].hand.arm;
            pass.offTravel=stroke[1].hand.item;
            if (other.isNull()) pass.brace=brace=1.f;
        }
        bool recoil=!cfg->disableArmPhysics && special.rootImpulse!=0;
        if (recoil) {
            auto mainRoot=SpecialRoute::impactRoot(special,false);
            auto offRoot=SpecialRoute::impactRoot(special,true);
            pass.travel=mainRoot*pass.travel;
            pass.itemTravel=mainRoot*pass.itemTravel;
            offArm=offRoot*offArm;
            pass.offTravel=offRoot*pass.offTravel;
        }
        if (brace>0 && (recoil || world.mountedPartner[0] || world.mountedPartner[1]))
            pass.sleeve=travelSleeve(wristMatrix(pass.motion)*pass.travel,wristMatrix(left,true)*offArm);
        pass.hideMain=world.hideMain;
        pass.hideOff=world.hideOff;
        if (world.offDrop>0) {
            offArm[3].y-=world.offDrop;
            pass.offTravel[3].y-=world.offDrop;
        }
        if (lanternMain) {
            auto const* pose=&lights->arms[0];
            if (change.mainActive) Change::pin(pass.travel,pass.itemTravel,LanternMotion::hook(false,pose));
            LanternMotion::apply(pass.travel,pass.itemTravel,world.lantern[0],false,world.tuning[0],pose);
            if (brace>0 && other.isNull() && stroke[1].weight>0) {
                auto support=offArm;
                if (!freeLeft) support[3].y-=1.f-stroke[1].weight;
                pass.sleeve=travelSleeve(wristMatrix(pass.motion)*pass.travel,wristMatrix(left,true)*support);
            }
        }
        if (lanternOff) {
            auto const* pose=&lights->arms[1];
            if (change.offActive) Change::pin(offArm,pass.offTravel,LanternMotion::hook(true,pose));
            LanternMotion::apply(offArm,pass.offTravel,world.lantern[1],true,world.tuning[1],pose);
        }
        if (world.hideOff && !other.isNull() && stroke[1].weight>0 && !brace) {
            pass.sleeve=travelSleeve(wristMatrix(pass.motion)*pass.travel,wristMatrix(left,true)*offArm);
            pass.brace=brace=1.f;
        }
    }
    if (ready.active && pass.useArmFrame && !pass.inspectMesh) {
        if (ready.left) {
            offArm=offTravel*ready.hand.arm;
            pass.offTravel=offTravel*ready.hand.item;
        } else {
            pass.travel=travel*ready.hand.arm;
            pass.itemTravel=travel*ready.hand.item;
            offArm=offTravel*ready.support.arm;
            pass.sleeve=travelSleeve(wristMatrix(pass.motion)*pass.travel,wristMatrix(pass.other,true)*offArm);
            pass.brace=brace=1.f;
            if (ready.transfer) {
                pass.hideMain=true;
                if (glm::all(glm::greaterThan(ready.supportScale,glm::vec3{.0001f}))) {
                    auto grip=potions::scaleItem(ready.support.item,ready.supportScale,true);
                    pass.transfer=&item;
                    pass.transferPose=wristMatrix(pass.other,true)*offTravel*grip*
                        bottleHands->profiles.at(item.getTypeName());
                    pass.transferBank=std::move(bottleHands);
                    pass.context=&ctx;
                }
            }
        }
    }
    if (pass.useArmFrame && (consume.active || use.active || ready.active)) {
        auto scale=consume.active ? consume.scale : use.active ? use.scale : ready.scale;
        if (scale!=glm::vec3{1}) {
            bool off=consume.active ? consume.left : use.active ? useFrame.left : ready.left;
            if (glm::any(glm::lessThanEqual(scale,glm::vec3{.0001f}))) {
                if (off) pass.hideOff=true;
                else pass.hideMain=true;
            } else {
                auto& matrix=off ? pass.offTravel : pass.itemTravel;
                matrix=potions::scaleItem(matrix,scale,off);
            }
        }
    }
    // Fill only an unclaimed empty sleeve. Authored support poses, swaps
    // and item transfers retain their original wrist and visibility.
    bool idleSleeve=freeLeft && pass.useArmFrame && !inspect.actor && !pass.authored &&
        !brace && !pass.changingOff && !pass.handoff && !pass.hideOff && !pass.transfer &&
        !(special.active && (special.left || special.dual)) &&
        !(use.active && (useFrame.left || use.dual)) &&
        !(consume.active && (consume.left || consume.dual)) && !ready.active;
    if (idleSleeve) offArm=emptyArmTravel(offArm,emptyLeftWeight,true);
    if (pass.useArmFrame && !pass.authored && !pass.handoff && !pass.transfer &&
        (materialPose[0].active() || materialPose[1].active())) {
        materialPose[0].apply(pass.travel,pass.itemTravel,false);
        materialPose[1].apply(offArm,pass.offTravel,true);
        if (pass.brace && (materialPose[0].kind==heldMaterial::Kind::Mace ||
                           materialPose[1].kind==heldMaterial::Kind::Mace))
            pass.sleeve=travelSleeve(wristMatrix(pass.motion)*pass.travel,wristMatrix(pass.other,true)*offArm);
    }
    // The flukes hang below the handle. Lift the entire wrist before
    // player edits so the hook stays seated through equip and motion.
    if ((rightHook || leftHook) && pass.useArmFrame && !pass.authored && !pass.handoff &&
        !pass.transfer && !pass.brace && !inspect.actor) {
        constexpr float rise=3.f/16.f;
        if (rightHook) pass.motion.y+=rise;
        if (leftHook) pass.other.y+=rise;
    }
    if (tuned != profiles::Pose{}) {
        auto arm = editor::delta(tuned.arm,glm::vec3{armFrame()[3]});
        auto itemAdjust = editor::itemDelta(tuned.item,false);
        if (pass.authored) {
            pass.matrices.arm = arm * pass.matrices.arm;
            pass.matrices.item = arm * pass.matrices.item * itemAdjust;
        } else {
            pass.travel = arm * pass.travel;
            pass.itemTravel = arm * pass.itemTravel * itemAdjust;
            // Both sleeves inherit the edited arm transform. The pickaxe
            // prop is submitted separately in camera space.
            if (pass.inspectMesh && pass.prop) pass.propPose = arm * pass.propPose;
        }
    }
    if (tunedOff != profiles::Pose{}) {
        auto adjustment = editor::delta(tunedOff.arm,glm::vec3{armFrame(true)[3]});
        pass.offTravel = adjustment * pass.offTravel * editor::itemDelta(tunedOff.item,true);
        offArm = adjustment * offArm;
    }
    if (pass.show && pass.authored)
        pass.gripPose=clips::mountedPose(pass.matrices,pass.sprite,clips::firstPersonFrame(),tuned.item[6]);
    if (pass.useArmFrame && pass.show && !pass.binding && !pass.handoff && !pass.modelsEnabled &&
        editor::nativeWeapon(item.getTypeName(),false) && tuned.item!=profiles::identity)
        pass.gripPose=editor::nativeGrip(pass.travel,pass.itemTravel,false);
    // The controller can hide an empty slot. Establish visibility before
    // preparing mud, frost and freeze motion for the bare hand.
    if (item.isNull() && !blockMain) pass.show = true;
    effects::prepare(pass,ctx,overlays,offArm,blockOff);
    if (idleSleeve) {
        pass.sleeve=travelSleeve(wristMatrix(pass.motion)*pass.travel,wristMatrix(pass.other,true)*offArm);
        pass.brace=brace=1.f;
    }
    if (pass.handoff) {
        auto rightFrame=wristMatrix(pass.motion);
        auto leftFrame=wristMatrix(pass.other,true);
        pass.sleeve=travelSleeve(rightFrame*pass.travel,leftFrame*offArm);
        pass.brace=brace=1.f;
        handoff.place(change,rightFrame*pass.itemTravel,leftFrame*pass.offTravel,
                      lights && third::lantern(handoff.id) ? &lights->arms : nullptr);
    }
    // Shield guarding and the following idle frames use the same wrist.
    // Draw after the hand editor, so the sleeve and shield share its offset.
    if (pass.useArmFrame && !other.isNull() && other.getTypeName()=="minecraft:shield" &&
        cfg->showArms && !blockOff && !pass.binding && !pass.authored && (!inspect.actor || pass.inspectMesh) &&
        !pass.handoff && !items::lookup("minecraft:shield")) {
        if (auto model=localAttachment(ctx,other,nullptr)) {
            pass.offAttachment=&other;
            pass.offAttachmentModel=model;
            pass.context=&ctx;
            pass.sleeve=travelSleeve(wristMatrix(pass.motion)*pass.travel,wristMatrix(pass.other,true)*offArm);
            pass.brace=brace=1.f;
        }
    }
    bool offHorn=use.active && useFrame.left && use.name=="use_horn";
    // Drawing a trident only occupies its own arm. Keep the same left
    // display model while charging as before use and during recovery.
    bool const independentLeft=offHorn || change.offActive || !busy ||
        (special.active && !special.left && !special.dual &&
         special.action==SpecialPlayback::Action::Aim && !other.isNull() &&
         third::equipped(actor->getOffhandSlot(),other));
    if (pass.useArmFrame && !other.isNull() && independentLeft && (!inspect.actor || pass.inspectMesh) &&
        !blockOff && cfg->showArms && !pass.authored && !pass.binding && !pass.brace && !pass.offAttachment &&
        !pass.handoff && !pass.hideOff && !pass.transfer && (!pass.prop || pass.propMain) &&
        attachable::flatOwner(view.owner,bool(items::lookup(other.getTypeName())),
                              third::equipped(actor->getOffhandSlot(),other))) {
        if (auto model=heldWorldModel(ctx,*actor,slot,true,other.getTypeName(),*cfg,liveAudio)) {
            pass.flatOff=true;
            pass.offAttachment=&other;
            pass.offAttachmentModel=model;
            pass.context=&ctx;
            pass.sleeve=travelSleeve(wristMatrix(pass.motion)*pass.travel,wristMatrix(pass.other,true)*offArm);
            pass.brace=brace=1.f;
        }
    }
    if (pass.useArmFrame && !other.isNull() && (independentLeft || consume.active) && (!inspect.actor || pass.inspectMesh) && !blockOff &&
        cfg->showArms && !pass.authored && !pass.binding && !pass.brace) {
        auto id = other.getTypeName();
        auto banks = idleOff ? std::move(idleOff) : thirdBank(id,cfg->items3D);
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
                // Bedrock can submit the offhand inside the player draw and
                // skip renderItem entirely. Use the sampled grip in either path.
                if (!pass.handoff && !pass.hideOff && !pass.offAttachment &&
                    third::equipped(actor->getOffhandSlot(),other)) {
                    auto model=pass.offBank->left.find(id);
                    if (model!=pass.offBank->left.end()) {
                        pass.offAttachment=&other;
                        pass.offAttachmentModel=&model->second;
                        pass.context=&ctx;
                    }
                }
            }
        }
    }
    // Flat items can have no standalone left-hand render callback. Use
    // the real equipped texture after the 3D bank and any other owner.
    if (pass.useArmFrame && !other.isNull() && !blockOff && cfg->showArms &&
        !pass.binding && !pass.authored && !pass.brace && !pass.offAttachment && !pass.offBank &&
        !pass.handoff && !pass.hideOff && (!pass.prop || pass.propMain) && !pass.transfer &&
        (!inspect.actor || pass.inspectMesh) && independentLeft &&
        attachable::flatLeft(other.getTypeName(),other.getAuxValue()) &&
        attachable::flatOwner(view.owner,bool(items::lookup(other.getTypeName())),
                              third::equipped(actor->getOffhandSlot(),other))) {
        auto key=std::string{other.getTypeName()}+std::string{attachable::leftKey};
        if (auto model=attachable::nativeModel(ctx.mClientInstance,key)) {
            pass.flatOff=true;
            pass.offAttachment=&other;
            pass.offAttachmentModel=model;
            pass.context=&ctx;
            pass.sleeve=travelSleeve(wristMatrix(pass.motion)*pass.travel,wristMatrix(pass.other,true)*offArm);
            pass.brace=brace=1.f;
        }
    }
    if ((pass.changingOff || (pass.useArmFrame && ((consume.active && consume.left) || offHorn))) &&
        !pass.brace && !other.isNull()) {
        pass.sleeve=travelSleeve(wristMatrix(pass.motion)*pass.travel,wristMatrix(pass.other,true)*offArm);
        pass.brace=brace=1.f;
    }
    // Only the paired dagger is supported on the left. Leave the active
    // support arm and unrecognised attachables with their current renderer.
    if (pass.useArmFrame && cfg->showArms && !blockOff && !other.isNull() && !busy && !inspect.actor &&
        !pass.binding && !pass.offBank && !pass.handoff && !pass.hideOff && (!pass.brace || pass.changingOff) &&
        !special.active && !use.active && !ready.active && !items::lookup(other.getTypeName()) &&
        editor::nativeWeapon(other.getTypeName(),true)) {
        auto mainWrist=wristMatrix(pass.motion)*pass.travel;
        auto offWrist=wristMatrix(pass.other,true)*offArm;
        pass.sleeve=travelSleeve(mainWrist,offWrist);
        pass.sleeve.scale=glm::length(glm::vec3(offWrist[0]))/std::max(.0001f,glm::length(glm::vec3(mainWrist[0])));
        if ((view.owner==Owner::Build || view.owner==Owner::Idle) &&
            third::equipped(actor->getOffhandSlot(),other)) {
            if (auto model=attachable::nativeModel(ctx.mClientInstance,other.getTypeName())) {
                pass.offAttachment=&other;
                pass.offAttachmentModel=model;
                pass.context=&ctx;
            }
        }
        if (!pass.offAttachment) pass.offGripPose=editor::nativeGrip(offArm,pass.offTravel,true);
        pass.brace=brace=1.f;
    }
    // The baked mesh and the skin already share the sampled wrist motion.
    // Keep Bedrock's additional attack rotation out of this draw alone.
    pass.ownsAttack = pass.useArmFrame && (change.mainActive || hit.active || mine.active || punch.active ||
        special.active || use.active || consume.active || streamRod || inspect.replayProgress>=0.f);
#ifdef PUNCHY_REPLAY_DIAGNOSTICS
    if (writing || replay) {
        static thread_local std::int64_t previousTick=-1;
        bool rod=!item.isNull() && item.getTypeName()==fishing::rod;
        if(previousTick!=stream.currentTick && (rod || inspect.actor || hit.active || streamFrame.packet.kind!=motion_stream::idle)){
            motion_stream::diagnostic().info(
                "PUNCHY_REPLAY draw tick={} item={} owner={} layer={} inspect={} strike={} rod={} swing={} prior={} owns={} special={} models={} punch={} mining={}",
                stream.currentTick,item.isNull()?"":item.getTypeName(),unsigned(view.owner),unsigned(streamFrame.packet.kind),
                unsigned(inspect.style),hit.active,rod,float(actor->mAttackAnim),float(actor->mOAttackAnim),pass.ownsAttack,
                unsigned(special.action),pass.modelsEnabled,punch.active,mine.active);
            previousTick=stream.currentTick;
        }
    }
#endif
    if(writing && !screen.isDrawingUI && !screen.isDrawingPersistentUIElement && !ctx.mIsRenderingOnMap){
        if(inspect.actor)observed=motion_stream::Access::capture(inspect,motion_detail::tuning(*cfg,false).rate);
        if((view.owner!=Owner::Build && view.owner!=Owner::Standalone) || pass.binding)observed={};
        motion_stream::channel.capture(stream,std::int64_t(key.actor),tick,observed,
            item.isNull()?"":item.getTypeName(),other.isNull()?"":other.getTypeName());
    }
    // The literal air exclusion keeps empty-hand punches and idle native.
    // Dedicated two-hand actions and handovers still own both wrists.
    if ((vanillaEmpty || nativePaper) && !pass.authored && !inspect.actor && !pass.handoff && !pass.changingMain &&
        !pass.transfer && !pass.consumeVisual && !pass.prop && !ready.active &&
        !(use.active && use.dual) && !(special.active && special.dual) && !(consume.active && consume.dual)) {
        if (!pass.useArmFrame || brace<.999f) return draw();
        pass.nativeEmpty=true;
        if (nativePaper) {
            // Only the left arm is replaced. Never feed the map through
            // the flat-item pose, including its nested model callbacks.
            pass.mainId=-1;
            pass.mount=Mount::Native;
        }
        pass.supportArm=wristMatrix(pass.other,true)*offArm;
        pass.show=pass.ownsAttack=false;
        pass.effects.hands[0]={};
    }
    ArmVisibility playerVisible(*actor->mMolangVariables, pass.show, pass.nativeEmpty ? 0.f : brace, pass.sleeve, pass.gripPose, pass.ownsAttack, pass.offGripPose);
    struct Reset {
        ~Reset() { current = nullptr; }
    } reset;
    pass.playerVisibility=&playerVisible;
    std::optional<Pass::Cast> cast;
    if (pass.modelsEnabled && pass.useArmFrame && !pass.binding && !pass.hideMain && !pass.handoff &&
        !item.isNull() && item.getTypeName()==fishing::rod && !actual.isNull() && actual.sameItemAndAuxAndBlockData(item) &&
        actual.hasSameUserData(item) && actor->mLevel && !screen.camera.projectionMatrixStack->stack->empty()) {
        if (auto point=nativeTip ? nativeTip : fishing::tip.load()) {
            auto* hook=actor->getLevel().fetchEntity(*actor->mFishingHookID,false);
            if (hook && !hook->mRemoved && hook->getEntityTypeId()==ActorType::FishingHook &&
                hook->getOwner()==actor && hook->getDimensionId()==actor->getDimensionId()) {
                auto p=hook->getInterpolatedPosition(ctx.mFrameAlpha);
                auto const& eye=ctx.mImpl->mCameraPosition.get();
                glm::vec3 offset{p.x-eye.x,p.y-eye.y+.125f,p.z-eye.z};
                // The projection argument is the hand lens (66 degrees on the
                // reference client). The line material uses the world camera
                // on the stack. Projecting twice pulls the tip towards centre.
                cast.emplace(Pass::Cast{screen.camera.getProjectionMatrix(),offset,fishing::adjust(*point,tuned.line)});
                pass.partLine=tuned.line;
                pass.cast=&*cast;
            }
        }
    }
    if (third::first==1 && !third::ui && !screen.isDrawingUI && !screen.isDrawingPersistentUIElement &&
        !ctx.mIsRenderingOnMap && !(unsigned(flags)&unsigned(ItemContextFlags::WorldPass)) &&
        (pass.useArmFrame || pass.authored) && !pass.binding && !actor->getStatusFlag(ActorFlags::Invisible)) {
        pass.glowHands=glow::hands(cfg->items3D,lanternMain,lanternOff);
        if (cfg->enableParticles && (pass.glowHands[0] || pass.glowHands[1]) && cfg->showArms && pass.useArmFrame &&
            !pass.authored && (view.owner==Owner::Standalone || view.owner==Owner::Build || view.owner==Owner::Idle)) {
            pass.lights=itemLights.load();
            pass.litGlow=cfg->enableModelPartsGlow;
            pass.darkGlow=cfg->enableBlurGlowAtDark;
        }
        pass.plate=effects::armorLayer(*actor,ctx,*cfg,view.owner,pass.show && !blockMain,!blockOff);
        if (flames::enabled(*cfg,view.owner) && actor->isOnFire() &&
            effects::skinType(*actor)!=ArmEffects::Skin::Unsupported)
            pass.flame={&ctx,pass.show && !blockMain,!blockOff};
    }
    pass.renderer=this;
    if(row)pass.rowing=&*row;
    current = &pass;
    draw();
    pass.offCache.restore();
    // The old stack may still be empty or batched into the player. Only
    // issue a missing item pass after seeing the player's actual palm.
    if (pass.switchVisual && !pass.switchDrawn && !pass.attachmentDrawn && pass.hasPalm &&
        !pass.switchVisual->isNull() && !pass.hideMain && !pass.handoff)
        renderItem(ctx,*actor,*pass.switchVisual,false,ItemContextFlags::FirstPersonPass,false,true);
    // Between two native hand updates both callbacks can be absent.
    if (auto* hand=pass.handoff; hand && pass.hasPalm && !hand->attempted) {
        if (hand->native()) {
            transfer::submit(pass.stack,pass.cameraFrame*hand->model,pass.applied,hand->attempted,hand->submitted,[&]{
                third::Scope nested(third::item);
                renderItem(ctx,*actor,*hand->held,false,ItemContextFlags::FirstPersonPass,false,true);
            });
        } else hand->draw(ctx,*actor,pass.cameraFrame);
    }
    if (pass.handoff && pass.handoff->native() && pass.handoff->submitted)
        pass.nativeShown=Equip::token(*pass.handoff->held);
    if (pass.nativeShown!=-1 && pass.hasPalm && pass.useArmFrame) {
        std::lock_guard guard(swingMutex);
        slots[slot].nativeTransfer={key,actor->mLevel,pass.nativeShown,tick};
    }
    // Either slot can empty before its end clip. Only supply a missing draw
    // after the player's arm rendered and the native callback did not run.
    if (pass.consumeVisual && consumption.needsDraw(pass.consumeDrawn,pass.hasPalm,
        hands[pass.consumeLeft?HandSlot::Offhand:HandSlot::Mainhand].mItem->isNull(),
        pass.consumeLeft?pass.hideOff:pass.hideMain))
        renderItem(ctx,*actor,*pass.consumeVisual,false,ItemContextFlags::FirstPersonPass,false,!pass.consumeLeft);
    if (pass.cast) restoreLine(screen,*this,*pass.cast);
    if (cfg->enableParticles && cfg->showArms && third::first==1 && !third::ui &&
        !screen.isDrawingUI && !screen.isDrawingPersistentUIElement && !ctx.mIsRenderingOnMap &&
        !(unsigned(flags)&unsigned(ItemContextFlags::WorldPass)) && !pass.binding &&
        (view.owner==Owner::Standalone || view.owner==Owner::Build || view.owner==Owner::Idle) &&
        pass.useArmFrame && !pass.authored && pass.hasPalm && !actor->getStatusFlag(ActorFlags::Invisible)) {
        auto heldKind=[](ItemStack const& stack,bool skip) {
            return skip || stack.isNull() ? particles::Kind::None : particles::resolve(stack.getTypeName());
        };
        auto rightKind=heldKind(item,blockMain || pass.hideMain || pass.changingMain);
        auto leftKind=heldKind(other,blockOff || pass.hideOff || pass.changingOff);
        // An item-specific tuning entry replaces the template emitters.
        if (pass.lightDone[0]) rightKind=particles::Kind::None;
        if (pass.lightDone[1]) leftKind=particles::Kind::None;
        particlesView.submit(ctx,*actor,key,pass,rightKind,leftKind,emission,useFrame.left,cfg->enableModelPartsGlow);
    } else if (third::first==1) particlesView.clear();
}

bool drawSupportProp(BaseActorRenderContext& ctx,int tick,std::string_view id,bool main);

// V2 world renders need not enter DataDrivenModel::render for the body.
// Run inside the Moves and Physics Pro scopes, leaving all their edits intact.
LL_TYPE_INSTANCE_HOOK(WorldItems,ll::memory::HookPriority::Low,DataDrivenRendererV2,
    &DataDrivenRendererV2::generateFrame,uint,GameplayRelatedRenderData const& data) {
    if (!enabled || current || third::first || third::ui || !data.mContext) return origin(data);
    third::bow::GlintScope scope(nullptr,data.mContext);
    return origin(data);
}

LL_TYPE_INSTANCE_HOOK(ArmModel, ll::memory::HookPriority::Normal, DataDrivenModel,
    &DataDrivenModel::render, void, std::shared_ptr<::DataDrivenRenderer> renderer,
    ::ActorRenderData& data, ::Vec3 const& position, ::Vec3 const& camera) {
    third::Scope uiScope(third::ui,data.mIsInUI);
    std::optional<MapGrip> mapGrip;
    auto* paper=MapGrip::active;
    bool const mapModel=paper && third::first==1 && !third::ui && !data.mIsInUI &&
                        !data.mItemStack && data.mActor==paper->actor;
    if (mapModel && &data.mVariables!=&paper->variables)
        mapGrip.emplace(paper->actor,data.mVariables,paper->ctx,paper->hands);
    auto draw = [&] {
        auto* layers=mapModel && paper->layers && (!mapGrip || mapGrip->hands.main)
            ? std::exchange(paper->layers,nullptr) : nullptr;
        origin(std::move(renderer), data, position, camera);
        if (layers) effects::drawMap(*layers,*paper->hands.main);
    };
    if (!current && !third::first && !third::ui && data.mActor && !data.mItemStack) {
        if (third::bow::GlintScope::inFrame()) return draw();
        third::bow::GlintScope scope(data.mActor);
        return draw();
    }
    if (!data.mIsInUI && data.mItemStack && replacedRocket(data.mActor,*data.mItemStack)) return;
    if (!current || data.mIsInUI || current->applied) return draw();
    bool isItem = bool(data.mItemStack);
    if (isItem) {
        if ((data.mActor && data.mActor != current->player) || data.mItemStack->isNull() ||
            data.mItemStack->getId() != current->mainId) return draw();
    } else if (data.mActor != current->player) return draw();
    if (!isItem && (current->mount != Mount::Native || current->useArmFrame || current->handoff || current->consumeVisual) &&
        !current->stack.stack->empty()) {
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
            itemPose = clips::mountedPose(current->matrices,current->sprite,model,current->gripPose.scale);
            if (current->brace > 0) {
                auto off = clips::alignSupport(current->supportArm, model, glm::vec3(frame[3]));
                sleeve = clips::supportBonePose(current->matrices.arm, off, model, glm::vec3(frame[3]));
            }
        }
    }
    bool const preserveMain=!isItem && current->nativeEmpty;
    glm::mat4 nativeFrame;
    if (preserveMain) {
        if (current->stack.stack->empty()) return draw();
        nativeFrame=*current->stack.getTop()._m;
        auto cameraFrame=current->view->stack->empty() ? cameraOrigin() : current->armCamera();
        if (!nativeSleeve(nativeFrame,cameraFrame,current->supportArm,sleeve)) return draw();
    }
    bool leftMap=false;
    if (auto* map=MapGrip::active; !isItem && current->mapSupport && current->useArmFrame &&
        !current->authored && map && map->hands.off && map->actor==current->player &&
        !current->stack.stack->empty() && !current->view->stack->empty()) {
        // Solve the left shoulder against the player's original render
        // matrix before the right hand replaces it. The paper remains on
        // the same native camera parent as a pair of maps.
        auto target=*current->stack.getTop()._m*maps::offArm(*map->hands.off);
        auto parent=current->armCamera()*wristMatrix(current->motion)*
                    current->travel*armModelFrame();
        sleeve=sleeveFromLocal(glm::inverse(parent)*target);
        leftMap=true;
    }
    ArmVisibility visible(data.mVariables, separate && current->show, leftMap ? 1.f : (separate || preserveMain) ? current->brace : 0.f,
                          sleeve, itemPose, separate && current->ownsAttack,
                          separate ? current->offGripPose : clips::ItemBonePose{});
    if (current->authored) {
        drawWithMatrix(current->stack, isItem ? current->matrices.item : current->matrices.arm,
                       current->applied, [&] {
                           draw();
                           if (!isItem) effects::drawSleeves(*current,sleeve,current->brace);
                       });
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
    auto motion = wristMatrix(current->motion) * (isItem ? current->itemTravel : current->travel);
    if (!isItem && current->useArmFrame && !current->stack.stack->empty()) {
        auto scope = current->stack.push(false);
        current->cameraFrame = current->view->stack->empty() ? cameraOrigin() :
                               current->armCamera();
        *current->stack.getTop()._m = preserveMain ? nativeFrame : current->cameraFrame * motion * armModelFrame();
        struct Reset { ~Reset() { current->applied = false; } } reset;
        current->applied = true;
        // This client batches attachables into the player draw. Let the
        // original show through whenever the wrist replacement is unavailable.
        for (bool off : {false,true}) {
            bool stale=!off && current->switchVisual && !current->attachment;
            if (!stale && !(off ? current->offAttachment : current->attachment)) continue;
            auto id=ArmVisibility::attachmentIndex(off);
            if (id==MolangVariableIndex::Unknown || (!stale && !drawAttachment(*current,off))) continue;
            current->playerVisibility->replaceAttachment(off,id);
            if (separate) visible.replaceAttachment(off,id);
        }
        draw();
        if(auto* row=std::exchange(current->rowing,nullptr))
            paddlePass::remember(*current,*row,motion);
        if (current->effectContext) effects::draw(*current,motion);
        effects::drawSleeves(*current,sleeve,leftMap ? 1.f : current->brace);
        if (current->transfer && current->transferBank) {
            auto const& bottle=*std::exchange(current->transfer,nullptr);
            auto const& left=current->transferBank->left;
            auto id=bottle.getTypeName();
            auto model=left.find(id);
            if (model==left.end() || !drawDisplay(*current->context,*current->player,bottle,left,model,
                                                 id,false,0,current->cameraFrame*current->transferPose))
                current->hideMain=false;
        }
        if ((current->inspectMesh || current->special.active || current->use.active) && current->prop) {
            auto const* prop = std::exchange(current->prop,nullptr);
            // The prop replaces the hidden offhand item in the same hand.
            auto hidden = gsl::finally([pass=current,value=std::exchange(current->hideOff,false)] { pass->hideOff=value; });
            auto propScope = current->stack.push(false);
            auto& frame = *current->stack.getTop()._m;
            frame = current->cameraFrame * current->propPose;
            auto id = prop->getTypeName();
            if (current->special.active && id=="minecraft:arrow" && !drawHandArrow(*current)) return;
            if (id == "minecraft:diamond" || id == "minecraft:flint") {
                if (current->companion && drawSupportProp(*current->context,current->tick,id,current->propMain)) return;
                // A native extruded sprite has its origin at the top left.
                frame = glm::translate(glm::scale(frame,glm::vec3{-.6f,-.7f,.6f}),{-8,8,0});
            }
            current->renderer->renderItem(*current->context,*current->player,*prop,true,
                ItemContextFlags::FirstPersonPass,true,current->propMain);
        }
        return;
    }
    drawWithMatrix(current->stack, motion, current->applied, draw);
}


bool drawSupportProp(BaseActorRenderContext& ctx,int tick,std::string_view id,bool main) {
    auto banks = thirdMeshes.load();
    if (!banks) return false;
    auto const& bank=main?banks->right:banks->left;
    auto gem = bank.find(id);
    return gem != bank.end() && models::draw(ctx,gem->second,tick);
}

// Preserve Bedrock's own inventory batching, glint and durability overlay.
// Only change the icon lookup in the UI, never the dropped or worn item.
thread_local bool resolvingUIItem{};
struct IconScope {
    bool old=std::exchange(resolvingUIItem,true);
    ~IconScope(){resolvingUIItem=old;}
};
LL_TYPE_INSTANCE_HOOK(InventoryWings,ll::memory::HookPriority::Normal,InventoryItemRenderer,
    &InventoryItemRenderer::_update,bool,::InventoryItemRenderer::UpdateData const& data) {
    IconScope scope;
    return origin(data);
}
void selectWingIcon(ResolvedItemIconInfo& icon,ItemStackBase const& item,bool pane) {
    if (!enabled || (!pane && !resolvingUIItem) || item.isNull() || item.getTypeName()!="minecraft:elytra")return;
    auto cfg=settings::read();
    auto bank=meshes.load();
    if (cfg->enableMod && cfg->items3D && !cfg->blocked("minecraft:elytra")
        && bank && bank->contains("minecraft:elytra#gui")) {
        icon.mIconName.get()="fabs_punchy_folded_wings";
        icon.mIconFrame=0;
        icon.mIconType=ItemIconInfoType::Icon;
    }
}
LL_TYPE_INSTANCE_HOOK(WingsBatch,ll::memory::HookPriority::Normal,HumanoidArmorItem,
    &HumanoidArmorItem::$getIconInfo,::ResolvedItemIconInfo,::ItemStackBase const& item,int frame,bool pane) {
    auto icon=origin(item,frame,pane);
    selectWingIcon(icon,item,pane);
    return icon;
}
LL_TYPE_INSTANCE_HOOK(ItemWingIcon,ll::memory::HookPriority::Normal,Item,
    &Item::$getIconInfo,::ResolvedItemIconInfo,::ItemStackBase const& item,int frame,bool pane) {
    auto icon=origin(item,frame,pane);
    selectWingIcon(icon,item,pane);
    return icon;
}
LL_TYPE_INSTANCE_HOOK(OffSprite,ll::memory::HookPriority::Normal,ItemInHandRenderer,
    &ItemInHandRenderer::renderObject,void,::BaseActorRenderContext& ctx,::ItemRenderCall const& call,
    ::dragon::RenderMetadata const& metadata,::ItemContextFlags flags) {
    // Bedrock submits the left sprite outside renderItem, sometimes before
    // drawing the arm. A cached draw can be a copy of the renderer entry.
    if(current && current->renderer==this && current->offBank && !current->applied &&
       !current->handoff && current->offAttachment && !current->hideOff &&
       third::first==1 && !third::ui && !third::item && current->context==&ctx &&
       (unsigned(flags)&unsigned(ItemContextFlags::FirstPersonPass)) &&
       !(unsigned(flags)&(unsigned(ItemContextFlags::UIPass)|unsigned(ItemContextFlags::WorldPass)))) {
        auto const& item=*current->offAttachment;
        if(!item.isNull() && third::equipped(current->player->getOffhandSlot(),item)) {
            auto const& right=current->player->getCarriedItem();
            bool direct=third::directOffhand(unsigned(flags)==(unsigned(ItemContextFlags::FirstPersonPass)|unsigned(ItemContextFlags::InHand)),
                                              current->changingOff,current->mainId!=current->offId,
                                              item.getTypeName());
            bool match=&getRenderCallAtFrame(ctx,item,0)==&call;
            if(!match && direct && !right.isNull() && &getRenderCallAtFrame(ctx,right,0)==&call)
                direct=false;
            if ((match || direct) && (current->offAttachmentDrawn || drawAttachment(*current,true))) return;
        }
    }
    origin(ctx,call,metadata,flags);
}

LL_TYPE_INSTANCE_HOOK(HeldItem, ll::memory::HookPriority::Normal, ItemInHandRenderer,
    &ItemInHandRenderer::renderItem, void, ::BaseActorRenderContext& ctx, ::Actor& actor,
    ::ItemStack const& incoming, bool json, ::ItemContextFlags flags, bool asIs, bool main) {
    third::Scope itemScope(third::item);
    if (current && !(unsigned(flags)&unsigned(ItemContextFlags::UIPass)) &&
        replacedRocket(&actor,incoming,!main))return;
    // A world hand can also submit the equipped stack as-is. drawThird
    // validates the render pass, actor, slot, item and pose before replacing it.
    if (!current && drawThird(ctx,actor,incoming,flags,main,itemScope.outer)) return;
    bool glint=unsigned(flags)&unsigned(ItemContextFlags::Glint);
    auto attached=current ? (main ? current->attachment : current->offAttachment) : nullptr;
    if (attached && (itemScope.outer || glint) && current->useArmFrame &&
        current->context==&ctx && &actor==current->player && third::first==1 && !third::ui &&
        !(unsigned(flags)&(unsigned(ItemContextFlags::UIPass)|unsigned(ItemContextFlags::WorldPass))) &&
        &*ctx.mScreenContext.camera.worldMatrixStack==&current->stack && !current->handoff &&
        ((main && current->switchVisual) || (!incoming.isNull() && incoming.getId()==attached->getId())) &&
        ((main && (current->heldWorld || attachable::ranged(attached->getTypeName()) || attachable::handheld(attached->getTypeName()))) ||
         (!main && (current->offBank || current->flatOff) && third::equipped(*attached,incoming)) ||
         editor::nativeWeapon(attached->getTypeName(),!main))) {
        // The item callback can arrive before the player model during a
        // scroll. Submit its resolved stage here or keep the entire native
        // pass. Never route it through the ordinary standby model as well.
        auto submit=[&] {
            auto index=ArmVisibility::attachmentIndex(!main);
            if (index==MolangVariableIndex::Unknown || !current->playerVisibility ||
                !drawAttachment(*current,!main)) return false;
            current->playerVisibility->replaceAttachment(!main,index);
            return true;
        };
        if (attachable::rangedItem(main ? current->attachmentDrawn : current->offAttachmentDrawn,
                                   main ? current->rangedNative : current->offAttachmentNative,
                                   !current->applied && !glint,submit))return;
        return origin(ctx,actor,incoming,json,flags,asIs,main);
    }
    bool ordinary=itemScope.outer && current && &actor==current->player && third::first==1 && !third::ui &&
        !(unsigned(flags)&(unsigned(ItemContextFlags::Glint)|unsigned(ItemContextFlags::UIPass)|
                            unsigned(ItemContextFlags::WorldPass))) &&
        &*ctx.mScreenContext.camera.worldMatrixStack==&current->stack;
    if (auto* hand=ordinary?current->handoff:nullptr; hand && hand->native() && hand->matches(incoming)) {
        if (hand->submitted)return;
        if (!json && !asIs && !current->view->stack->empty()) {
            auto camera=current->armCamera();
            if (transfer::submit(current->stack,camera*hand->model,current->applied,hand->attempted,hand->submitted,[&]{
                origin(ctx,actor,*hand->held,false,flags,false,true);
            }))return;
        }
        // A changed draw contract belongs to Bedrock. Do not add a late pass.
        hand->attempted=true;
    }
    if (current && current->applied && !main && current->offAttachmentDrawn && (current->offBank || current->flatOff) &&
        current->offAttachment && &actor==current->player && itemScope.outer && third::first==1 && !third::ui &&
        !(unsigned(flags)&(unsigned(ItemContextFlags::UIPass)|unsigned(ItemContextFlags::WorldPass))) &&
        &*ctx.mScreenContext.camera.worldMatrixStack==&current->stack &&
        third::equipped(*current->offAttachment,incoming)) return;
    if (!current || current->applied || &actor != current->player ||
        (unsigned(flags) & unsigned(ItemContextFlags::UIPass)) ||
        &*ctx.mScreenContext.camera.worldMatrixStack != &current->stack)
        return origin(ctx, actor, incoming, json, flags, asIs, main);
    if (itemScope.outer && (main ? current->hideMain : current->hideOff)) return;
    if (itemScope.outer && (main ? current->attachmentDrawn : current->offAttachmentDrawn)) {
        auto replaced=main ? current->attachment : current->offAttachment;
        if (replaced && !incoming.isNull() && incoming.getId()==replaced->getId() &&
            incoming.getAuxValue()==replaced->getAuxValue()) return;
    }
    if (auto* hand=current->handoff; hand && itemScope.outer && hand->matches(incoming) &&
        !(unsigned(flags)&unsigned(ItemContextFlags::Glint)) && !current->view->stack->empty() &&
        !current->stack.stack->empty() && hand->draw(ctx,actor,current->armCamera())) return;
    bool replacement=current->consumeVisual && main!=current->consumeLeft && itemScope.outer;
    bool switching=main && itemScope.outer && current->switchVisual && !replacement;
    auto const& item=replacement ? *current->consumeVisual : switching ? *current->switchVisual : incoming;
    if (switching) {
        if (current->switchDrawn || current->attachmentDrawn || item.isNull() ||
            (unsigned(flags)&unsigned(ItemContextFlags::Glint))) return;
        current->switchDrawn=true;
        // Incoming flags describe the obsolete stack, which can be a
        // block or a model with its own attachable. Use a plain hand pass.
        json=false;
        asIs=false;
    }
    if (replacement) {
        current->consumeDrawn=true;
        if (item.isNull()) return;
    }
    auto draw = [&] {
        if (current->cast && main && !item.isNull() && item.getTypeName()==fishing::rod)
            current->cast->native=true;
        origin(ctx, actor, item, json, flags, asIs, main);
        if (ordinary && !json && !asIs && !replacement && !switching && !current->handoff &&
            !current->binding && !current->authored && !item.isNull())
            current->nativeShown=Equip::token(item);
    };
    if (!main && itemScope.outer && current->offBank && !item.isNull() &&
        item.getId()==current->offId && item.getAuxValue()==current->offAux &&
        !(unsigned(flags)&unsigned(ItemContextFlags::Glint)) &&
        !current->stack.stack->empty() && !current->view->stack->empty()) {
        auto const& bank = current->offBank->left;
        auto id = item.getTypeName();
        if (id=="minecraft:lodestone_compass") id="minecraft:compass";
        auto model = bank.find(id);
        if (model!=bank.end()) {
            auto camera = current->armCamera();
            if (drawDisplay(ctx,actor,item,bank,model,id,false,current->offUseTicks,
                            camera*current->offModel,current->offCompleted)) {
                current->offAttachmentDrawn=true;
                maskOffhand(*current);
                return;
            }
        }
    }
    if (main && !item.isNull() && item.getId() == current->mainId) {
        if (current->special.hideItem && !current->special.left) return;
        auto motion = current->authored ? current->matrices.item : wristMatrix(current->motion) * current->itemTravel;
        // Rapid changes can deliver the item before the player model.
        // Use the same fixed arm bind without faking an observed skin draw.
        bool early=(current->changingMain || current->inspectMesh || replacement) && !current->hasPalm && current->useArmFrame &&
                   !current->view->stack->empty();
        if (early) current->palm=palmPosition(armModelFrame());
        if (current->useArmFrame)
            motion=(early ? current->armCamera() : current->cameraFrame)*motion;
        if ((current->hasPalm || early) && !current->stack.stack->empty()) {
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
                        bool castModel=id==fishing::rod && state.cast;
                        if ((!castModel || (current->cast && it->first==fishing::castModel && lineMaterial(*this))) &&
                            (modelParts::draw(ctx,actor,it->first,false,frame,tint,id==fishing::rod && item.isEnchanted()) ||
                             models::draw(ctx,it->second,current->tick,tint,current->player,
                                          id==fishing::rod && item.isEnchanted(),
                                          models::creature::handFor(id,true,false)))) {
                            recordBreakPose(actor,item,true,it->second,frame);
                            drawItemLight(ctx,actor,id,false,frame);
                            if (current->cast && state.cast && it->first==fishing::castModel &&
                                !ctx.mScreenContext.camera.projectionMatrixStack->stack->empty()) {
                                auto& cast=*current->cast;
                                cast.anchor=fishing::project(cast.tip,frame,*current->view->getTop()._m,
                                    ctx.mScreenContext.camera.getProjectionMatrix(),cast.world);
                            }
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
                frame = heldFrame(motion, current->palm, current->mount,
                                  current->mount==Mount::Handle && !current->binding && reverseToolFace(item.getTypeName()));
                if (!current->binding && current->useArmFrame && nativeHead(item.getTypeName()))
                    frame = headFrame(motion,current->palm,item.getTypeName()=="minecraft:dragon_head");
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
    auto delta=wristMatrix(pose,!main) * (main ? current->travel : current->offTravel);
    if (!main && (current->changingOff || replacement) && !current->view->stack->empty()) {
        auto camera=current->armCamera();
        delta=camera*delta*glm::inverse(camera);
    }
    drawWithMatrix(current->stack,delta,current->applied,draw);
}

class Mod {
    uses::Hooks useHooks;
    bool mapPhoto{},mapMesh{},mountView{};
    bool swing{}, arm{}, held{}, inventoryWing{}, wingBatch{}, itemWing{}, spriteHook{}, first{}, environment{},worldBow{},worldItems{},rodLine{};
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
        std::vector<mix::Row> choices;
        std::vector<mix::Trigger> controls;
        firstPersonMix.store(nullptr);
        try {
            auto packs=mix::load(ll::mod::NativeMod::current()->getConfigDir()/"first"/"mix");
            if (packs) {
                choices=std::move(packs->rows);
                controls=packs->triggers;
                firstPersonMix.store(std::move(packs));
            }
        } catch (...) {
            ll::mod::NativeMod::current()->getLogger().warn("Cannot load optional animation packs. Using built-in motions.");
        }
        if (!settings::start(ll::mod::NativeMod::current()->getConfigDir(),std::move(choices),std::move(controls)))
            ll::mod::NativeMod::current()->getLogger().warn("Some settings are unavailable");
        auto& mod = *ll::mod::NativeMod::current();
        try {
            auto path = mod.getConfigDir() / "first";
            if (std::filesystem::exists(path / "index.json")) {
                auto bank = std::make_shared<clips::Bank>(clips::Bank::read(path));
                mod.getLogger().info("Loaded {} first-person clips, {} keys", bank->clips.size(), bank->keys);
                library.store(std::move(bank));
                std::error_code error;
                auto sounds=mod.getConfigDir().parent_path() / "resource_packs/Punchy/sounds";
                hasInspectionAudio.store(std::filesystem::is_regular_file(sounds / "sound_definitions.json",error) &&
                                         std::filesystem::is_directory(sounds / "fabs_punchy/inspect",error));
            }
        } catch (std::exception const& e) {
            mod.getLogger().warn("Animation cache unavailable. Keeping built-in motion. {}", e.what());
        }
        rodLine=rodLine || RodLine::hook()>=0;
        fishing::lineHookReady.store(rodLine);
        if (!rodLine) mod.getLogger().warn("Keeping native fishing line placement");
        try {
            auto path = mod.getConfigDir() / "held.bin";
            if (std::filesystem::exists(path)) {
                auto data = std::make_shared<models::Library>(models::read(path,models::matchesBank));
                mod.getLogger().info("Loaded {} held item models", data->size());
                if (auto rod=data->find(fishing::castModel); rod!=data->end() && data->contains(fishing::rod)) {
                    if (auto point=fishing::modelTip(rod->second)) {
                        if (rodLine) fishing::tip.store(std::make_shared<glm::vec3 const>(*point));
                    }
                }
                meshes.store(std::move(data));
            }
        } catch (std::exception const& e) {
            mod.getLogger().warn("Keeping native item models. {}",e.what());
        }
        if (library.load()) {
            paddlePass::start();
            mountView=mountView || MountView::hook()>=0;
            if (!mountView) mod.getLogger().warn("Keeping native mount camera");
        }
        mapPhoto=mapPhoto || mapRender::Photo::hook()>=0;
        mapMesh=mapMesh || mapRender::Mesh::hook()>=0;
        MapGrip::ready.store(mapPhoto && mapMesh);
        if (!MapGrip::ready.load()) mod.getLogger().warn("Keeping native map placement");
        loadThird(mod);
        loadLanterns(mod);
        modelParts::load(mod);
        try {
            auto path=mod.getConfigDir()/"held_glow.json";
            if (meshes.load() && std::filesystem::exists(path)) {
                auto profiles=std::make_shared<glow::Library>(glow::read(path));
                mod.getLogger().info("Loaded {} held item lights",profiles->size());
                itemLights.store(std::move(profiles));
            }
        } catch (std::exception const& e) {
            mod.getLogger().warn("Keeping built-in particles. {}",e.what());
        }
        effects::load(mod);
        if (!flameOverlay::start()) mod.getLogger().warn("Keeping the native fire overlay");
        if (thirdMeshes.load() && !worldItems) {
            worldItems=WorldItems::hook()>=0;
            if (!worldItems) mod.getLogger().warn("Third-person V2 item scope unavailable");
        }
        if (auto banks=thirdMeshes.load(); !worldBow && banks &&
            (third::bow::complete(*banks,false) || third::bow::complete(*banks,true))) {
            worldBow=WorldBow::hook()>=0;
            if (!worldBow)mod.getLogger().warn("Keeping native third-person bows");
        }
        if (epicOwner() == Owner::Legacy) {
            ll::mod::NativeMod::current()->getLogger().info(
                "First-person motion paused. This Epic Fight version does not report combat mode.");
        }
        if (editor::start(mod.getConfigDir()) && useHooks.enable() &&
            (swing = swing || ObserveSwing::hook() >= 0) &&
            (environment = environment || ObserveEnvironment::hook() >= 0) &&
            (arm = arm || ArmModel::hook() >= 0) &&
            (held = held || HeldItem::hook() >= 0) &&
            (inventoryWing = inventoryWing || InventoryWings::hook() >= 0) &&
            (wingBatch = wingBatch || WingsBatch::hook() >= 0) &&
            (itemWing = itemWing || ItemWingIcon::hook() >= 0) &&
            (spriteHook = spriteHook || OffSprite::hook() >= 0) &&
            (first = first || FirstPerson::hook() >= 0)) {
            motion_stream::start(recordSpear);
            keyboard = ll::event::EventBus::getInstance().emplaceListener<ll::event::KeyInputEvent>(onKey,ll::event::EventPriority::Low);
            enabled = true;
            return true;
        }
        bool clean = disable();
        ll::mod::NativeMod::current()->getLogger().error("First-person hooks failed. Rollback complete = {}", clean);
        return false;
    }
    bool disable() {
        enabled = false;
        bool streamStopped=motion_stream::stop();
        bool usesStopped=useHooks.disable();
        bool boatStopped=paddlePass::stop();
        bool fireStopped=flameOverlay::stop();
        if (mountView && MountView::unhook()) mountView=false;
        fishing::lineHookReady.store(false);
        MapGrip::ready.store(false);
        if (mapMesh && mapRender::Mesh::unhook()) mapMesh=false;
        if (mapPhoto && mapRender::Photo::unhook()) mapPhoto=false;
        fishing::tip.store(nullptr);
        if (rodLine && RodLine::unhook()) rodLine=false;
        firstPersonMix.store(nullptr);
        library.store(nullptr);
        hasInspectionAudio.store(false);
        itemLights.store(nullptr);
        meshes.store(nullptr);
        thirdMeshes.store(nullptr);
        lanternMeshes.store(nullptr);
        modelParts::loaded.store(nullptr);
        effects::art.store(nullptr);
        shortcuts.frame({},0,0,false);
        if (keyboard && ll::event::EventBus::getInstance().removeListener(keyboard)) keyboard.reset();
        if (first && FirstPerson::unhook()) first = false;
        if (worldBow && WorldBow::unhook()) worldBow=false;
        if (worldItems && WorldItems::unhook()) worldItems=false;
        if (held && HeldItem::unhook()) held = false;
        if (wingBatch && WingsBatch::unhook()) wingBatch=false;
        if (itemWing && ItemWingIcon::unhook()) itemWing=false;
        if (inventoryWing && InventoryWings::unhook()) inventoryWing=false;
        if (spriteHook && OffSprite::unhook()) spriteHook=false;
        if (arm && ArmModel::unhook()) arm = false;
        if (environment && ObserveEnvironment::unhook()) environment = false;
        if (swing && ObserveSwing::unhook()) swing = false;
        std::lock_guard lock(swingMutex);
        slots = {};
        mountClocks = {};
        reactions = {};
        effects::states = {};
        for (auto& prop : props) prop.clear();
        bool editorStopped = editor::stop();
        return streamStopped && settings::stop() && fireStopped && boatStopped && usesStopped && editorStopped && !keyboard && !first && !held && !inventoryWing && !wingBatch && !itemWing && !spriteHook && !arm && !swing && !environment && !mountView && !worldBow && !worldItems && !rodLine && !mapPhoto && !mapMesh;
    }
};
} // namespace client
} // namespace punchy

LL_REGISTER_MOD(punchy::client::Mod, punchy::client::Mod::instance());
