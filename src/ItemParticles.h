#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <string_view>
#include <vector>
#include <glm/glm.hpp>

class BaseActorRenderContext;
class Actor;

// Passive emitters in Punchy 3.2d's tuning template. Their events run on
// accepted interactions and simulation ticks, independently of frame rate.
namespace punchy::particles {
enum class Kind { None, Green, Cherry, Pale, Petals, Flowers, Litter, Milk, Water, Lava, Snow };
enum class Atlas : unsigned { Cherry, Leaf, Drop, CherryFall, Count };
inline Kind resolve(std::string_view id) {
    if (!id.starts_with("minecraft:")) return Kind::None;
    id.remove_prefix(10);
    if (id.ends_with("_bucket")) {
        if (id=="water_bucket") return Kind::Water;
        if (id=="milk_bucket") return Kind::Milk;
        if (id=="lava_bucket") return Kind::Lava;
        if (id=="powder_snow_bucket") return Kind::Snow;
    }
    if (id.ends_with("_leaves")) {
        if (id=="cherry_leaves") return Kind::Cherry;
        if (id=="pale_oak_leaves") return Kind::Pale;
        if (id=="oak_leaves" || id=="spruce_leaves" || id=="birch_leaves" ||
            id=="jungle_leaves" || id=="acacia_leaves" || id=="dark_oak_leaves" ||
            id=="mangrove_leaves" || id=="azalea_leaves" || id=="flowering_azalea_leaves")
            return Kind::Green;
    }
    if (id=="azalea_leaves_flowered" || id=="leaves" || id=="leaves2") return Kind::Green;
    if (id=="pink_petals") return Kind::Petals;
    if (id=="wildflowers") return Kind::Flowers;
    if (id=="leaf_litter") return Kind::Litter;
    return Kind::None;
}
inline bool placement(Kind k) {return k==Kind::Petals || k==Kind::Flowers || k==Kind::Litter;}
struct Spec {
    Atlas atlas{};
    glm::vec3 tint{1};
    float life{20}, gravity{-.35f}, endSize{}, endAlpha{1};
};
inline Spec spec(Kind kind,bool falling) {
    switch(kind) {
    case Kind::Green: return {Atlas::Cherry,glm::vec3{78,176,84}/255.f,60,-.35f,.04f,0};
    case Kind::Cherry: return falling ? Spec{Atlas::CherryFall,glm::vec3{1},60}
                                     : Spec{Atlas::Cherry,{1,.62f,.82f}};
    case Kind::Pale: return {Atlas::Leaf,{.62f,.66f,.62f},falling?60.f:20.f};
    case Kind::Petals: return {};
    case Kind::Flowers: return {Atlas::Cherry,glm::vec3{237,255,0}/255.f};
    case Kind::Litter: return {Atlas::Leaf,glm::vec3{128,93,18}/255.f};
    case Kind::Milk: case Kind::Snow: return {Atlas::Drop,glm::vec3{1},20,-.65f};
    case Kind::Water: return {Atlas::Drop,glm::vec3{0,8,255}/255.f,20,-.65f};
    case Kind::Lava: return {Atlas::Drop,{1,.2857143f,.083333336f},20,-.65f};
    default: return {};
    }
}
// Java resolves the first sprite from the particle definition. Only *_0
// starts animated lookup. Snowflake therefore keeps generic_7.
inline glm::vec4 uv(Kind k,Atlas a,unsigned i) {
    if (a==Atlas::Drop) return k==Kind::Snow ? glm::vec4{7,0,8,1}/16.f : glm::vec4{0,7,1,8}/16.f;
    unsigned x=i%4, y=i/4;
    if (a==Atlas::Leaf) return glm::vec4{(7*x+1)/28.f,(7*y+1)/21.f,(7*x+6)/28.f,(7*y+6)/21.f};
    return glm::vec4{i/3/4.f,(i%3)/3.f,(i/3+1)/4.f,(i%3+1)/3.f};
}
struct Dot {
    glm::dvec3 position{},velocity{};
    Spec data{};
    glm::vec4 region{};
    float age{};
    bool step(float dt) { return step(dt,std::pow(.985,double(dt))); }
    bool step(float dt,double drag) {
        age+=dt;
        if (age>=data.life) return false;
        velocity*=drag;
        velocity.y+=data.gravity*.05f*dt;
        position+=velocity*double(dt);
        return true;
    }
    float size() const {return std::lerp(.06f,data.endSize,age/data.life);}
    float alpha() const {return std::lerp(1.f,data.endAlpha,age/data.life);}
};
struct Use {
    Kind kind{};
    glm::ivec3 block{};
    unsigned face{6};
    std::uint64_t order{};
};
struct Input {
    bool sprint{},falling{},mining{};
    int mine{-1},attack{-1};
    Use use{};
};
struct Stream {
    // Bound memory even if a resource pack or another renderer issues
    // several extra hand passes in a single game tick.
    static constexpr std::size_t maximum=512;
    std::vector<Dot> active;
    unsigned seed{0x542bfe29u};
    int continuous{-1}, fall{-1}, mine{-1}, attack{-1};
    std::uint64_t use{};
    std::uint32_t next() {
        seed^=seed<<13; seed^=seed>>17; seed^=seed<<5;
        return seed;
    }
    double sample(){return double(next())/4294967296.;}
    glm::dvec3 spread() {return glm::dvec3{sample()-.5,sample()-.5,sample()-.5}*glm::dvec3{.6,.4,.6};}
    void advance(float dt) {
        dt=std::clamp(dt,0.f,2.f);
        if (active.empty()) return;
        // All particles in this stream advance by the same frame delta.
        double drag=std::pow(.985,double(dt));
        std::erase_if(active,[&](Dot& d){return !d.step(dt,drag);});
    }
    void held(Kind k,bool falling,glm::dvec3 center,glm::mat3 basis) {
        auto config=spec(k,falling);
        glm::dmat3 frame{basis};
        for (int i=0;i<2 && active.size()<maximum;++i)
            active.push_back({center+frame*spread(),frame*(.25*spread()),config,uv(k,config.atlas,next()%12)});
    }
    void place(Use const& event) {
        if (use==event.order || event.face>5 || !placement(event.kind)) return;
        use=event.order;
        auto config=spec(event.kind,false);
        glm::dvec3 normal{};
        normal[(event.face/2+1)%3]=(event.face&1)?1.:-1.;
        glm::dvec3 u=event.face>=4 ? glm::dvec3{0,0,1} : glm::dvec3{1,0,0};
        glm::dvec3 v=glm::cross(normal,u);
        glm::dmat3 frame{u,v,normal};
        auto center=glm::dvec3{event.block}+glm::dvec3{.5}+normal*.5015;
        for (int i=0;i<10 && active.size()<maximum;++i) {
            auto loc=center+u*(sample()-.5)+v*(sample()-.5)+frame*spread();
            active.push_back({loc,frame*(.25*spread()),config,uv(event.kind,config.atlas,next()%12)});
        }
    }
    void emit(int tick,Kind kind,glm::dvec3 center,glm::mat3 basis,Input const& input) {
        place(input.use);
        bool minePulse=input.mine>mine, attackPulse=input.attack>attack;
        if (minePulse) mine=input.mine;
        if (attackPulse) attack=input.attack;
        if (kind==Kind::None || placement(kind)) return;
        bool leaves=kind==Kind::Green || kind==Kind::Cherry || kind==Kind::Pale;
        bool pulse=minePulse || (leaves && attackPulse);
        if (pulse) held(kind,false,center,basis);
        if ((pulse || input.mining || (leaves && input.sprint)) && continuous!=tick) {
            continuous=tick;
            held(kind,false,center,basis);
        }
        if (leaves && input.falling && fall!=tick) {
            fall=tick;
            held(kind,true,center,basis);
        }
    }
};
using Streams=std::array<Stream,2>;
void render(BaseActorRenderContext&,Actor&,Streams const&,glm::dvec3,glm::mat3 const&,bool);
} // namespace punchy::particles
