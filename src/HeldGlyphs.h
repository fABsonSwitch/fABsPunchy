#pragma once
#include "HeldWorldModels.h"
#include <vector>

namespace punchy::held {
// These glyphs belong to the held book, not the level particle simulation.
// Sampling the active Bedrock particle sheet also respects texture packs.
struct Glyphs {
    struct Glyph { V shelf; unsigned age, life, cell; };
    std::vector<Glyph> active;
    int lastTick{-1};
    models::Model mesh;

    void spawn(V shelf,unsigned letter,unsigned lifetime) {
        // A maximum of 32 possible shelves per tick, each with 30-39 ticks of life.
        if (letter<26 && lifetime>=30 && lifetime<40 && active.size()<32*39)
            active.push_back({shelf,0,lifetime,225+letter});
    }
    void tick(int stamp) {
        if (stamp==lastTick) return;
        lastTick=stamp;
        std::erase_if(active,[](Glyph& g){return ++g.age>=g.life;});
    }
    bool bake(Entry const& entry,Pose p,bool left,float alpha,V eye,Mat const& model,Mat const& view) {
        if (entry.kind!=Kind::Table || active.empty()) return false;
        auto world=glm::mat3(model);
        auto screen=glm::mat3(view)*world;
        if (!(std::abs(glm::determinant(screen))>1.e-10f && std::abs(glm::determinant(world))>1.e-10f)) return false;
        auto shelfToHand=glm::inverse(world);
        auto screenToHand=glm::inverse(screen);
        auto frame=bookOrigin(tableOrigin(profile(entry,left)),p.bookLift);
        // enchantParticleProxy.book_left/book_right offset from the held pivot (0,.75,0).
        V proxy=left ? V{1.2999998f,.9800002f,.45f} : V{.3399998f,1.2799991f,.46999982f};
        V to=V(frame*glm::vec4(proxy*16.f+V{0,12,0},1));
        V down=V(frame*glm::vec4(0,-19.2f,0,0));
        float radius=glm::length(V(frame[0]))*.32f;
        V dx=glm::normalize(screenToHand[0])*(-radius),dy=glm::normalize(screenToHand[1])*radius;
        if (mesh.empty()) {
            auto& batch=mesh.emplace_back();
            batch.flags=models::Batch::Blend|models::Batch::Emissive;
            batch.texture="textures/particle/particles";
        }
        auto& quads=mesh[0].quads;
        quads.clear();
        for (auto const& glyph:active) {
            auto t=std::clamp((float(glyph.age)+alpha)/float(glyph.life),0.f,1.f);
            float t2=t*t;
            V from=shelfToHand*(glyph.shelf-eye-V(model[3]));
            auto c=to+(from-to)*(1.f-t)+down*(t2*t2);
            float u=float(glyph.cell%16u)/16.f,v=float(glyph.cell/16u)/16.f;
            constexpr float step=1.f/16.f;
            auto point=[](V x,float a,float b){return models::Vertex{x.x,x.y,x.z,a,b};};
            quads.push_back({point(c-dx+dy,u,v),point(c-dx-dy,u,v+step),
                             point(c+dx-dy,u+step,v+step),point(c+dx+dy,u+step,v)});
        }
        return !quads.empty();
    }
};
} // namespace punchy::held
