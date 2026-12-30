// Prefer a matched model pair. A proven ordinary native draw can also
// carry a stack to the other hand using the same pass and toss cues.
struct TransferModel {
    std::shared_ptr<models::Library const> right;
    std::shared_ptr<ThirdBanks const> pair;
    ItemStack const* held{};
    models::Model const* worldMesh{};
    bool worldRoute{};
    std::string id;
    glm::mat4 model{1};
    bool left{},attempted{},submitted{};
    Mount nativeMount{Mount::Native};
    bool native() const {return nativeMount!=Mount::Native;}
    bool matches(ItemStack const& stack) const {
        return held && !stack.isNull() && stack.sameItemAndAuxAndBlockData(*held) &&
               stack.hasSameUserData(*held);
    }
    bool prepare(ItemStack const& main,ItemStack const& off,ItemStack const& visibleMain,
                 ItemStack const& visibleOff,settings::Config const& cfg,bool nativeReady) {
        if(main.isNull()==off.isNull())return false;
        held=main.isNull()?&off:&main;
        if(!held->mItem)return false;
        if((!visibleMain.isNull() && !matches(visibleMain)) ||
           (!visibleOff.isNull() && !matches(visibleOff)) || held->isEnchanted())return false;
        id=held->getTypeName();
        if(!id.starts_with("minecraft:") || gripFor(id)==Grip::Reserved || items::lookup(id))return false;
        worldRoute=::punchy::held::resolve(id,cfg)!=nullptr;
        if(worldRoute)return true;
        right=firstBank(id,cfg.items3D);
        pair=thirdBank(id,cfg.items3D);
        if(right && pair && right->contains(id) && pair->left.contains(id) && pair->profiles.contains(id))return true;
        if(!nativeReady || held->mItem->isGlint(*held))return false;
        nativeMount=transfer::mount(gripFor(id),held->mItem->isHandEquipped(),bool(held->mBlock));
        return native();
    }
    void place(Change::Pose const& change,glm::mat4 const& main,glm::mat4 const& off,
               offhand::LanternArms const* lantern=nullptr) {
        left=change.left;
        auto const& source=left?off:main;
        auto const& target=left?main:off;
        model=source*(native()?transfer::bind(nativeMount,left,id):
            worldRoute?inspection::socket(left):left?pair->profiles.at(id):inspection::socket(false));
        if(change.flight<0)return;
        auto contact=[&](bool side){
            return lantern ? LanternMotion::hook(side,&(*lantern)[side]) : Change::palm(side);
        };
        auto a=glm::vec3(source*glm::vec4(contact(left),1));
        auto b=glm::vec3(target*glm::vec4(contact(!left),1));
        auto position=Change::arc(a,b,change.flight,change.flightTicks);
        model[3]+=glm::vec4(position-a,0);
    }
    bool draw(BaseActorRenderContext& ctx,Actor& actor,glm::mat4 const& camera) {
        if(native())return false;
        if(attempted)return submitted;
        attempted=true;
        auto& stack=ctx.mScreenContext.camera.worldMatrixStack;
        if(stack->stack->empty())return false;
        if(worldRoute) {
            if (!worldMesh) return false;
            auto scope=stack->push(false);
            *stack->getTop()._m=camera*model;
            submitted=models::draw(ctx,*worldMesh,actor.mTickCount,0xffffffu,&actor,false);
            return submitted;
        }
        auto const& bank=left?pair->left:*right;
        submitted=drawDisplay(ctx,actor,*held,bank,bank.find(id),id,!left,0,camera*model);
        return submitted;
    }
};
