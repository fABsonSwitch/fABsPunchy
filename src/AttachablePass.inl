// Render a replacement only inside the owning first-person pass. A native
// item can be submitted more than once for glint or a nested model render.
models::Model const* localAttachment(BaseActorRenderContext& ctx,ItemStack const& item,models::Library const* bank) {
    if (!bank || item.isNull()) return nullptr;
    auto id=item.getTypeName();
    if (third::spear(id)) {
        auto it=bank->find(id);
        return it==bank->end()?nullptr:&it->second;
    }
    if (id!="minecraft:trident" || EnchantUtils::hasEnchant(Enchant::Type::Riptide,item)) return nullptr;
    static thread_local models::Library const native=attachable::loadNative(ctx.mClientInstance);
    auto it=native.find(id);
    return it==native.end()?nullptr:&it->second;
}

bool drawAttachment(Pass& pass) {
    if (!pass.attachment || !pass.useArmFrame || !pass.attachmentModel ||
        !pass.context || !pass.view || pass.view->stack->empty() || pass.stack.stack->empty()) return false;
    if (pass.attachmentDrawn || (pass.special.hideItem && !pass.special.left)) return true;
    auto camera=armToWorld(*pass.view->getTop()._m);
    auto motion=wristMatrix(pass.motion)*pass.itemTravel;
    auto local=pass.attachment->getTypeName()=="minecraft:trident"
        ? attachable::first(attachable::Kind::Trident,false,pass.special.action==SpecialPlayback::Action::Aim)
        : glm::translate(Traversal::gripFrame(false),glm::vec3{.04f,.14f,-.11f}*16.f);
    auto scope=pass.stack.push(false);
    *pass.stack.getTop()._m=camera*motion*local;
    pass.attachmentDrawn=models::draw(*pass.context,*pass.attachmentModel,pass.tick);
    return pass.attachmentDrawn;
}
