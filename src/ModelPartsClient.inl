namespace modelParts {
struct Contents {
    std::shared_ptr<parts::Library const> library;
    std::optional<glm::vec3> castTip;
};
std::atomic<std::shared_ptr<Contents const>> loaded{};
void load(ll::mod::NativeMod& mod) {
    loaded.store(nullptr);
    auto dir=mod.getConfigDir();
    try {
        if(!std::filesystem::exists(dir/"held_parts.json")&&!std::filesystem::exists(dir/"held_parts.bin"))return;
        auto data=std::make_shared<Contents>();
        data->library=std::make_shared<parts::Library const>(parts::read(dir));
        parts::Cache cache;
        parts::Input neutral{}; neutral.actor=1;
        if(auto rod=cache.sample(data->library,fishing::castModel,neutral,false,glm::mat4{1}))
            data->castTip=fishing::modelTip(*rod);
        mod.getLogger().info("Loaded {} articulated items, {} bones and {} pendulums",
            data->library->items.size(),data->library->bones,data->library->dynamic);
        loaded.store(std::move(data));
    }catch(std::exception const& e){
        mod.getLogger().warn("Keeping static held models. {}",e.what());
    }
}
bool draw(BaseActorRenderContext& ctx,Actor& actor,std::string_view key,bool left,
          glm::mat4 const& frame,std::uint32_t tint,bool enchanted) {
    if(!current||current->player!=&actor||current->subclient>=slots.size()||!current->partInput.actor||
       !current->view||current->view->stack->empty())return false;
    auto payload=loaded.load();
    if(!payload || (key==fishing::castModel&&!payload->castTip))return false;
    auto const& lib=payload->library;
    static thread_local std::array<std::array<parts::Cache,2>,4> caches{};
    auto& cache=caches[current->subclient][left];
    auto camera=glm::mat4(glm::mat3(*current->view->getTop()._m))*frame;
    models::Model const* model{};
    try { model=cache.sample(lib,key,current->partInput,left,camera); }
    catch(std::exception const&){ return false; }
    if(!model || !models::draw(ctx,*model,current->tick,tint,&actor,enchanted))return false;
    if(!left && key==fishing::castModel && current->cast)
        current->cast->tip=fishing::adjust(*payload->castTip,current->partLine);
#ifdef PUNCHY_REPLAY_DIAGNOSTICS
    static thread_local std::array<std::string,2> previous;
    if(previous[left]!=key){
        ll::mod::NativeMod::current()->getLogger().info("PUNCHY_PARTS key={} left={} physics={} batches={}",
            key,left,current->partInput.active,model->size());
        previous[left]=key;
    }
#endif
    return true;
}
}
