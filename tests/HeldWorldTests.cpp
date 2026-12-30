#include "../src/HeldGlyphs.h"
#include <cassert>
#include <iostream>
#include <set>
using namespace punchy;
using namespace punchy::held;
static bool near(float x,float y) { return std::abs(x-y)<1.e-5f; }

int main() {
    settings::Config defaults;
    assert(!resolve("pack:chest",defaults) && !resolve("minecraft:loot_chest",defaults));
    assert(!resolve("minecraft:boat",defaults) && !resolve("minecraft:shulker_box",defaults));
    std::set<std::string_view> names;
    models::Model out;
    std::size_t quads=0;
    for (auto const& e:entries) {
        auto id="minecraft:"+std::string(e.id);
        assert(names.insert(e.id).second);
        settings::Config cfg;
        assert(resolve(id,cfg)==&e);
        cfg.items3D=false;
        cfg.disableBoatFirstPersonAnimations=true;
        assert(resolve(id,cfg)==&e);
        switch (e.kind) {
          case Kind::Boat: case Kind::Minecart: cfg.disableBoatMinecartRaftModels=true; break;
          case Kind::Piston: cfg.disablePistonModels=true; break;
          case Kind::Table: cfg.disableEnchantingTableModels=true; break;
          case Kind::Chest: cfg.disableChestModels=true; break;
        }
        assert(!resolve(id,cfg));
        for (bool left:{false,true}) for (bool falling:{false,true}) {
            Motion motion;
            auto input=Inputs{240,.75f,.05f,falling?-.55f:0.f,falling?3.f:0.f,!falling,false};
            auto pose=motion.advance(e,input);
            Builder(out).bake(e,pose,left);
            assert(!out.empty());
            std::set<std::string_view> textures;
            unsigned count{};
            for (auto const& b:out) {
                assert(!b.quads.empty() && b.texture.starts_with("textures/"));
                assert(textures.insert(b.texture).second);
                for (auto const& q:b.quads) {
                    ++count;
                    for (auto const& v:q) {
                        assert(std::abs(v.x)<32 && std::abs(v.y)<32 && std::abs(v.z)<32);
                        assert(v.u>=0 && v.u<=1 && v.v>=0 && v.v<=1);
                    }
                    auto pos=[](models::Vertex const& v) { return V{v.x,v.y,v.z}; };
                    assert(glm::length(glm::cross(pos(q[1])-pos(q[0]),pos(q[2])-pos(q[0])))>1.e-6f);
                }
            }
            if (e.kind==Kind::Piston) assert(count==(falling?16u:6u));
            if (e.kind==Kind::Table) assert(count==48);
            if (e.cargo==Cargo::Hopper) assert(count==62);
            if (e.kind==Kind::Chest) {
                assert(count==18);
                auto const& v=out[0].quads[0][0];
                assert(near(v.u,42.f/64.f) && near(v.v,33.f/64.f));
            }
            if (e.kind==Kind::Boat) {
                assert(count==(e.raft()?36u:54u)+(e.cargo==Cargo::Chest?18u:0u));
                assert(near(pose.paddle,falling?.70125f:0.f));
            }
            if (e.kind==Kind::Minecart && e.cargo==Cargo::Chest) assert(count==48);
            quads+=count;
        }
    }
    assert(names.size()==41);
    Motion lid;
    auto falling=Inputs{200,.5f,.05f,-.3f,2.f,false,false};
    auto chest=resolve("minecraft:chest",defaults);
    assert(near(lid.advance(*chest,falling).lid,.05f));
    auto landed=Inputs{201,.5f,.05f,0,0,true,false};
    assert(near(lid.advance(*chest,landed).lid,.015f));
    Motion boat;
    auto vessel=resolve("minecraft:bamboo_chest_raft",defaults);
    assert(near(boat.advance(*vessel,falling).lift,.0195f));
    assert(near(boat.advance(*vessel,landed).lift,.01716f));
    Motion piston;
    auto base=resolve("minecraft:sticky_piston",defaults);
    auto powered=landed; powered.powered=true;
    assert(near(piston.advance(*base,powered).extension,.7125f) && piston.sound==Motion::Sound::Out);
    assert(near(piston.advance(*base,powered).extension,.890625f) && piston.sound==Motion::Sound::None);
    assert(near(piston.advance(*base,landed).extension,.22265625f) && piston.sound==Motion::Sound::In);
    assert(redstone("minecraft:unpowered_repeater") && redstone("minecraft:redstone_block"));
    assert(redstone("minecraft:golden_rail") && redstone("minecraft:wooden_button"));
    assert(!redstone("minecraft:stone") && !redstone("mod:wooden_button"));
    Motion book;
    auto table=resolve("minecraft:enchanting_table",defaults);
    for (int i=0;i<20;++i) {
        auto t=book.advance(*table,Inputs{230+i,1,.05f,0,0,true});
        assert(t.open==0 && book.open==0);
    }
    book.advance(*table,Inputs{250,1,.05f,0,0,true,false,true,.75f});
    assert(near(book.open,.18f) && near(book.flip,.054f));
    auto state=book.advance(*table,Inputs{250,1,.05f,0,0,true,false,true,.12f});
    assert(near(state.open,.18f) && near(book.flip,.054f));
    book.advance(*table,Inputs{255,1,.05f,0,0,true});
    assert(book.equip==255 && book.open<.3276f);
    auto tnt=resolve("minecraft:tnt_minecart",defaults);
    Pose released;
    released.lift=.1f;
    Builder(out).bake(*tnt,{},false);
    auto rest=out.at(1).quads.front().front().y;
    Builder(out).bake(*tnt,released,false);
    auto dy=out.at(1).quads.front().front().y-rest;
    float expected=16.f*.1f*.4900005f*(1.f+.65f*1.7f*(1.f+.8299999f));
    assert(near(dy,expected));
    auto cleanCopper=resolve("minecraft:copper_chest",defaults);
    auto oldCopper=resolve("minecraft:weathered_copper_chest",defaults);
    Builder(out).bake(*cleanCopper,{},false);
    assert(near(out.at(0).quads.at(2).at(0).u,42.f/64));
    Builder(out).bake(*oldCopper,{},false);
    assert(near(out.at(0).quads.at(2).at(0).u,0));
    Glyphs particles;
    for (unsigned i=0;i<26;++i) particles.spawn({2,3,4},i,30);
    particles.spawn({2,3,4},26,30);
    particles.tick(1);
    particles.tick(1);
    assert(particles.active.size()==26 && particles.active.front().age==1);
    assert(!particles.bake(*table,{},true,0,V{},Mat{0},Mat{1}));
    for (bool left:{false,true}) {
        assert(particles.bake(*table,{},left,.5f,V{},Mat{1},Mat{1}));
        auto const& glyph=particles.mesh.at(0);
        assert(glyph.quads.size()==26 && glyph.texture=="textures/particle/particles");
        for (unsigned i=0;i<26;++i) {
            auto& q=glyph.quads[i];
            assert(q[0].u==float((225+i)%16)/16 && q[0].v==float((225+i)/16)/16);
            assert(q[2].u==q[0].u+.0625f && q[2].v==q[0].v+.0625f);
        }
    }
    for (int i=2;i<=30;++i) particles.tick(i);
    assert(particles.active.empty());
    std::cout<<"PASS "<<names.size()<<" held IDs, two hands, rest and fall poses, "<<quads
             <<" quads, switches, redstone, piston audio events, book delay and lid motion\n";
}
