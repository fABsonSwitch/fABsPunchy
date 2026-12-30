// Called only after a successful first-person mesh submission while its
// exact world matrix, hand FOV, and animation transforms remain bound.
std::atomic<std::shared_ptr<glow::Library const>> itemLights{};
void drawItemLight(BaseActorRenderContext& ctx,Actor& actor,std::string_view id,bool left,glm::mat4 const& pose) {
    if (!current || current->player!=&actor || !current->lights || !current->glowHands[left] || current->lightDone[left]) return;
    auto entry=current->lights->find(id);
    if (entry==current->lights->end()) return;
    auto const& p=entry->second;
    if (!p.enabled(current->darkGlow)) return;
    current->lightDone[left]=true;
    float ambient=1.f;
    bool lit=p.bright && current->litGlow;
    if (!lit || p.dark)
        ambient=std::clamp(actor.getBrightness(ctx.mFrameAlpha,actor.getDimensionBlockSource()),0.f,1.f);
    if (!std::isfinite(ambient)) return;
    float alpha=p.alpha;
    if (p.dark) {
        struct History {
            glow::Fade fade;
            std::uint64_t owner{};
            int tick{-1};
            std::string id;
        };
        static thread_local std::array<std::array<History,2>,4> frames{};
        auto& frame=frames[current->subclient][left];
        if (frame.owner!=current->actor || frame.id!=id || frame.tick>current->tick ||
            current->tick-std::int64_t(frame.tick)>4) frame={{},current->actor,current->tick,std::string(id)};
        frame.tick=current->tick;
        alpha=frame.fade.sample(p,ambient);
    }
    auto point=pose*glm::vec4{p.point[left],1};
    glow::render(ctx,p,glm::vec3{point},alpha,(lit || p.dark) ? 1.f : ambient);
}
