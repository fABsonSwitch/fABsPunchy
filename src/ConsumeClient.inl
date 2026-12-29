using ConsumeState = ConsumeDisplay<::ItemStack>;
Use consumeKind(ItemStack const& stack) {
    if (stack.isNull() || !stack.mItem) return Use::None;
    using Animation=SharedTypes::Legacy::UseAnimation;
    auto anim=stack.mItem->mUseAnim;
    if (anim!=Animation::Drink && anim!=Animation::Eat && !stack.mItem->isFood()) return Use::None;
    auto const& id=stack.getTypeName();
    // The generic fallback and the authored path must agree on throwables.
    if (ConsumePlayback::throwable(id)) return Use::None;
    if (anim==Animation::Drink) return Use::Drink;
    return id=="minecraft:milk_bucket" || !potions::drink(id,false).empty() ? Use::Drink : Use::Eat;
}
// Ignore an old native timer for this draw only. The engine can still
// report the previous use after the selected slot has already changed.
bool displacedConsume(LocalPlayer const& player,int selected) {
    auto const& active=*player.mItemInUse;
    auto const& stack=*active.mItem;
    if (consumeKind(stack)==Use::None && (stack.isNull() || stack.getTypeName()!="minecraft:goat_horn")) return false;
    if (active.mSlot->mContainerId==ContainerID::Inventory && active.mSlot->mSlot!=selected) return true;
    auto const& live=active.mSlot->mContainerId==ContainerID::Offhand ?
        player.getOffhandSlot() : player.getCarriedItem();
    return live.isNull() || !stack.sameItemAndAuxAndBlockData(live) || !stack.hasSameUserData(live);
}
ConsumeState::Frame sampleConsumption(ConsumeState& state, LocalPlayer const& player, IClientInstance& client,
                                     clips::Bank const* bank, settings::Config const& cfg, Owner owner,
                                     Selection key, int tick, float partial, int remaining, int potionTicks=-1) {
    auto* input=client.getInput();
    auto const& use=*player.mItemInUse->mItem;
    bool left=player.mItemInUse->mSlot->mContainerId==ContainerID::Offhand;
    bool held=input && input->mInteractActive;
    if (!remaining && !held && !state.playing()) {
        state.clear();
        return {};
    }
    if (!input || !cfg.showArms || !client.isInGameInputEnabled() || !bank || player.isBlocking()) {
        state.clear();
        return {};
    }
    auto kind=remaining>0 ? consumeKind(use) : Use::None;
    auto const& main=player.getCarriedItem();
    auto const& off=player.getOffhandSlot();
    auto valid=[&](ItemStack const& stack,bool other) {
        if (stack.isNull()) return true;
        auto id=stack.getTypeName();
        return !cfg.blocked(id) && (gripFor(id)!=Grip::Reserved || (other && id=="minecraft:shield"));
    };
    // Never infer a held key from a food stack or an unrelated use timer.
    // The Bedrock action bit follows the current input mapping.
    return state.update(bank,key,player.mLevel,owner,tick,partial,motion_detail::tuning(cfg,false).rate,
                        main,off,use,kind,remaining>0,held,left,valid(main,false)&&valid(off,true),potionTicks);
}
