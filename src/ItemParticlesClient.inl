struct ParticleView {
    particles::Streams hands{};
    std::uint64_t player{};
    ILevel const* world{};
    int dimension{}, tick{-1};
    float alpha{};
    bool active() const {return !hands[0].active.empty() || !hands[1].active.empty();}
    void clear() {
        if (player) *this={};
    }
    void submit(BaseActorRenderContext& ctx,LocalPlayer& actor,Selection key,Pass const& pass,
                particles::Kind main,particles::Kind off,particles::Input const& input,
                bool useLeft,bool glow) {
        if (main==particles::Kind::None && off==particles::Kind::None &&
            !input.use.order && !active()) return;
        int now=pass.tick;
        float partial=ctx.mFrameAlpha;
        auto& camera=ctx.mScreenContext.camera;
        if (!std::isfinite(partial) || camera.worldMatrixStack->stack->empty() ||
            camera.viewMatrixStack->stack->empty() || camera.projectionMatrixStack->stack->empty()) return;
        auto const& view=*camera.viewMatrixStack->getTop()._m;
        if (!(std::abs(glm::determinant(view))>=1.e-8f)) return;
        if (key.actor!=player || world!=actor.mLevel || dimension!=key.dimension || now<tick ||
            now-std::int64_t(tick)>4) {
            clear();
            player=key.actor;
            world=actor.mLevel;
            dimension=key.dimension;
            hands[1].seed^=0x5c86fa2bu;
            tick=now;
            alpha=partial;
        }
        auto const& pos=ctx.mImpl->mCameraPosition.get();
        glm::dvec3 eye{pos.x,pos.y,pos.z};
        auto orientation=glm::inverse(glm::mat3(view));
        for (bool left:{false,true}) {
            auto& hand=hands[left];
            hand.advance(float(now-tick)+partial-alpha);
            auto action=input;
            if (left!=useLeft) action.use={};
            if (left) {action.mine=action.attack=-1;action.mining=false;}
            auto type=left?off:main;
            if (type==particles::Kind::None || particles::placement(type)) {
                hand.place(action.use);
                continue;
            }
            // Use the animated grip after equipment and placement offsets,
            // then detach once into world space. Never reapply arm motion.
            auto motion=pass.armCamera()*wristMatrix(left?pass.other:pass.motion,left)*
                        (left?pass.offTravel:pass.itemTravel);
            glm::mat4 root;
            if (!left && pass.mount==Mount::Block) {
                root=heldFrame(motion,pass.palm,Mount::Block);
            } else if (!left) {
                root=glm::scale(glm::translate(motion*spriteFrame(),{8,8,8}),glm::vec3{16});
            } else {
                root=glm::scale(motion*inspection::socket(true),glm::vec3{8.8f});
            }
            hand.emit(now,type,eye+glm::dvec3{root[3]},glm::mat3(root),action);
        }
        tick=now;
        alpha=partial;
        if (!active()) return;
        auto restore=camera.worldMatrixStack->push(false);
        *camera.worldMatrixStack->getTop()._m=glm::inverse(view)*glm::mat4(glm::mat3(view));
        particles::render(ctx,actor,hands,eye,orientation,glow);
    }
};
std::array<ParticleView,4> particleViews{};
