using ConsumeState = ConsumeDisplay<::ItemStack>;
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
    if (!input || !cfg.showArms || !client.isInGameInputEnabled() || !bank) {
        state.clear();
        return {};
    }
    using Animation=SharedTypes::Legacy::UseAnimation;
    Use kind{};
    if (remaining>0 && !use.isNull() && use.mItem) {
        auto anim=use.mItem->mUseAnim;
        kind=anim==Animation::Drink?Use::Drink:
            (anim==Animation::Eat || use.mItem->isFood())?Use::Eat:Use::None;
    }
    auto const& main=player.getCarriedItem();
    auto const& off=player.getOffhandSlot();
    auto valid=[&](ItemStack const& stack) {
        if (stack.isNull()) return true;
        auto id=stack.getTypeName();
        return !cfg.blocked(id) && gripFor(id)!=Grip::Reserved;
    };
    // Never infer a held key from a food stack or an unrelated use timer.
    // The Bedrock action bit follows the current input mapping.
    return state.update(bank,key,player.mLevel,owner,tick,partial,motion_detail::tuning(cfg,false).rate,
                        main,off,use,kind,remaining>0,held,left,valid(main)&&valid(off),potionTicks);
}
