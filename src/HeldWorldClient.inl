struct HeldWorldInstance {
    held::Motion state{};
    held::Pose pose{};
    held::Glyphs glyphs{};
    held::Entry const* last{};
    models::Model mesh;
    Actor const* owner{};
    ILevel const* level{};
    int tick{-1};
    float partial{-1};
    std::chrono::steady_clock::time_point updated{};
    std::uint32_t random{0xa05bc963u};
    unsigned draw() {
        random^=random<<13;
        random^=random>>17;
        random^=random<<5;
        return random;
    }
    float fraction() { return float(draw()>>8)*(1.f/16777216.f); }
    void sample(LocalPlayer& player,held::Entry const& entry,held::Inputs& in) {
        if (entry.kind!=held::Kind::Table && entry.kind!=held::Kind::Piston) return;
        auto feet=player.getFeetPos();
        if (!(std::abs(feet.x)<32000000 && std::abs(feet.y)<32000000 && std::abs(feet.z)<32000000)) return;
        auto& source=player.getDimensionBlockSource();
        int x=int(std::floor(feet.x)), y=int(std::floor(feet.y)), z=int(std::floor(feet.z));
        if (entry.kind==held::Kind::Piston) {
            if (y>source.getMinHeight() && y<=source.getMaxHeight())
                in.powered=held::redstone(source.getBlock(::BlockPos{x,y-1,z}).getTypeName());
            return;
        }
        if (state.lastUpdate==in.tick || in.tick-state.seen>4 || in.tick-state.equip<20) return;
        for (int dx=-2;dx<=2;++dx) for (int dz=-2;dz<=2;++dz) {
            if (std::abs(dx)<2 && std::abs(dz)<2) continue;
            if (draw()%16) continue;
            for (int dy=0;dy<2;++dy) {
                if (y+dy<source.getMinHeight() || y+dy>=source.getMaxHeight()) continue;
                if (source.getBlock(::BlockPos{x+dx,y+dy,z+dz}).getTypeName()=="minecraft:bookshelf" &&
                    source.getBlock(::BlockPos{x+dx/2,y+dy,z+dz/2}).isAir()) {
                    in.shelf=true;
                    held::V shelf{float(x+dx)+fraction(),float(y+dy)+fraction(),float(z+dz)+fraction()};
                    glyphs.spawn(shelf,draw()%26,30+draw()%10);
                }
            }
        }
        if (in.shelf) in.turn=fraction();
    }
    models::Model const* prepare(BaseActorRenderContext& ctx,LocalPlayer& actor,
                                held::Entry const& entry,bool left,bool rowing,bool liveAudio) {
        if (!actor.mLevel) return nullptr;
        auto now=std::chrono::steady_clock::now();
        auto delta=std::chrono::duration<float>(now-updated).count();
        int stamp=actor.mTickCount;
        float alpha=ctx.mFrameAlpha;
        if (owner!=&actor || level!=actor.mLevel || tick>stamp) {
            state={};
            glyphs={};
            last=nullptr;
            owner=&actor;
            level=actor.mLevel;
            delta=.05f;
        }
        if (last==&entry && tick==stamp && partial==alpha) return &mesh;
        held::Inputs input{stamp,alpha,delta,actor.getPosDelta().y,actor.getFallDistance(),actor.isOnGround()};
        if (!std::isfinite(alpha) || !std::isfinite(input.vy) || !std::isfinite(input.fall)) return nullptr;
        sample(actor,entry,input);
        if (entry.kind==held::Kind::Table) glyphs.tick(stamp);
        auto p=state.advance(entry,input);
        if (!rowing) p.paddle=0;
        bool changed=last!=&entry;
        if (changed || p!=pose) {
            held::Builder(mesh).bake(entry,p,left);
            if (changed || (entry.kind==held::Kind::Piston &&
                ((pose.extension>.01f || pose.floatHead>.01f)!=(p.extension>.01f || p.floatHead>.01f))))
                models::requestTextures(ctx,mesh);
            pose=p;
            last=&entry;
        }
        tick=stamp;
        partial=alpha;
        updated=now;
        if (liveAudio && state.sound!=held::Motion::Sound::None) {
            bool out=state.sound==held::Motion::Sound::Out;
            try {
                auto engine=ctx.mClientInstance.getSoundEngine();
                // Java plays this locally at the player's feet on the blocks channel.
                engine->play(out?"tile.piston.out":"tile.piston.in",actor.getFeetPos(),.3f,out?.7f:.6f,std::nullopt);
            } catch (...) {} // The model remains usable without a sound engine.
        }
        return &mesh;
    }
};
HeldWorldInstance& heldCache(unsigned slot,bool left) {
    // Split-screen clients never share motion, pointer lifetime or the opposite hand.
    static thread_local std::array<HeldWorldInstance,8> cache;
    return cache[slot*2+unsigned(left)];
}
void heldBookGlyphs(BaseActorRenderContext& ctx,LocalPlayer& actor,models::Model const* model,bool left) {
    auto index=unsigned(ctx.mScreenContext.subClientId);
    if (index>=slots.size()) return;
    auto& cache=heldCache(index,left);
    auto& camera=ctx.mScreenContext.camera;
    if (&cache.mesh!=model || !cache.last || cache.glyphs.active.empty() ||
        camera.worldMatrixStack->stack->empty() || camera.viewMatrixStack->stack->empty()) return;
    auto const& eye=ctx.mImpl->mCameraPosition.get();
    if (cache.glyphs.bake(*cache.last,cache.pose,left,ctx.mFrameAlpha,{eye.x,eye.y,eye.z},
            *camera.worldMatrixStack->getTop()._m,*camera.viewMatrixStack->getTop()._m))
        models::draw(ctx,cache.glyphs.mesh,cache.tick,0xffffffu,&actor,false);
}
models::Model const* heldWorldModel(BaseActorRenderContext& ctx,LocalPlayer& actor,unsigned slot,
                                   bool left,std::string_view id,settings::Config const& cfg,bool liveAudio) {
    if (id==attachable::grappleId && !items::lookup(id))
        return attachable::nativeModel(ctx.mClientInstance,id);
    auto entry=held::resolve(id,cfg);
    if (!entry || items::lookup(id)) return nullptr;
    return heldCache(slot,left).prepare(ctx,actor,*entry,left,!cfg.disableBoatFirstPersonAnimations,liveAudio);
}
