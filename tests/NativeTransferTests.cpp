#include "NativeTransfer.h"
#include "InspectionFrame.h"
#include "LanternMotion.h"
#include "HeldWorldMotion.h"
#include <cassert>
#include <iostream>
#include <map>
#include <memory>
#include <string>

namespace punchy::fixture {
struct Item {
    bool tool{},glint{};
    bool isHandEquipped()const{return tool;}
    template<class Stack> bool isGlint(Stack const&)const{return glint;}
};
struct ItemStack {
    std::string id;
    Item* mItem{};
    bool mBlock{},enchanted{};
    int data{};
    bool isNull() const{return id.empty();}
    bool sameItemAndAuxAndBlockData(ItemStack const& other)const{return id==other.id && mBlock==other.mBlock;}
    bool hasSameUserData(ItemStack const& other)const{return data==other.data;}
    bool isEnchanted() const{return enchanted;}
    auto const& getTypeName() const{return id;}
};
struct Stack {
    std::vector<glm::mat4> values{glm::mat4(1)};
    decltype(values)* stack=&values;
    struct Entry {glm::mat4* _m;};
    struct Scope {Stack& s; ~Scope(){s.values.pop_back();}};
    Scope push(bool){values.push_back(values.back());return {*this};}
    Entry getTop(){return {&values.back()};}
};
struct BaseActorRenderContext {
    struct Screen {struct Camera {Stack* worldMatrixStack;} camera;} mScreenContext;
};
struct Actor {int mTickCount{};};
namespace offhand {using LanternArms=std::array<LanternMotion::Profile,2>;}
namespace items {bool custom{};bool lookup(std::string const&){return custom;}}
namespace models {
using Library=std::map<std::string,int>;
struct Model {};
int worldSubmits{};
bool draw(BaseActorRenderContext&,Model const&,int,unsigned,Actor*,bool){++worldSubmits;return true;}
}
settings::Config options(bool enabled) {
    settings::Config result;
    result.items3D=enabled;
    return result;
}
struct ThirdBanks {
    models::Library left;
    std::map<std::string,glm::mat4> profiles;
};
inline auto primary=std::make_shared<models::Library>();
inline auto both=std::make_shared<ThirdBanks>();
auto firstBank(std::string const&,bool enabled) {return enabled?primary:nullptr;}
auto thirdBank(std::string const&,bool enabled) {return enabled?both:nullptr;}
int pairedSubmits{};
template<class... Args> bool drawDisplay(Args&&...){++pairedSubmits;return true;}
#include "ChangeRender.inl"

void checkReadiness() {
    using W=transfer::NativeReady;
    int world=1,another=2;
    Selection self{11,2,5,-1};
    W seen{{11,2,5,12},&world,12,80};
    assert(seen.accepts(self,&world,{12,-1},80));
    assert(seen.accepts(self,&world,{-1,12},84));
    assert(!seen.accepts(self,&world,{12,13},81));
    assert(!seen.accepts(self,&world,{-1,-1},81));
    assert(!seen.accepts(self,&world,{-1,9},81));
    assert(!seen.accepts(self,&world,{12,-1},85));
    assert(!seen.accepts(self,&world,{12,-1},79));
    assert(!seen.accepts({11,3,5,12},&world,{12,-1},81));
    assert(!seen.accepts({9,2,5,12},&world,{12,-1},81));
    assert(!seen.accepts({11,2,4,12},&world,{12,-1},81));
    assert(!seen.accepts(self,&another,{12,-1},81));
    assert(!W{}.accepts(self,&world,{12,-1},81));
    Item plain;
    ItemStack a{"minecraft:apple",&plain},other=a;
    other.data=3;
    auto prepare=[](ItemStack const& item,bool models,bool ready,const ItemStack& visible){
        TransferModel m;
        return m.prepare(item,{},visible,{},options(models),ready);
    };
    assert(!prepare(a,false,false,a));
    assert(!prepare(a,true,false,a));
    assert(!prepare(a,true,true,other));
    assert(!prepare({"minecraft:shield",&plain},false,true,{}));
    assert(!prepare({"minecraft:bow",&plain},false,true,{}));
    assert(!prepare({"addon:scarf",&plain},false,true,{}));
    items::custom=true;assert(!prepare(a,false,true,a));items::custom=false;
    plain.glint=true;assert(!prepare(a,false,true,a));plain.glint=false;
    a.enchanted=true;assert(!prepare(a,false,true,a));a.enchanted=false;
    TransferModel pair;
    primary->emplace(a.id,10);both->left.emplace(a.id,11);
    assert(!prepare(a,true,false,a));
    both->profiles.emplace(a.id,glm::mat4{1});
    assert(pair.prepare(a,{},{},a,options(true),true) && !pair.native());
    Stack stack;
    Actor actor;
    BaseActorRenderContext ctx{{{&stack}}};
    assert(pair.draw(ctx,actor,glm::mat4(1)) && pair.draw(ctx,actor,glm::mat4(1)) && pairedSubmits==1);
    TransferModel normal;
    assert(normal.prepare(a,{},{},a,options(false),true)&&normal.native());
    assert(!normal.draw(ctx,actor,glm::mat4(1)) && pairedSubmits==1);
    ItemStack chest{"minecraft:chest",&plain,true};
    models::Model mini;
    for(bool enabled:{true,false}){
        TransferModel transfer;
        auto cfg=options(enabled);
        assert(transfer.prepare(chest,{},{},chest,cfg,false) && transfer.worldRoute && !transfer.native());
        transfer.worldMesh=&mini;
        int count=models::worldSubmits;
        for(int i=0;i<2;++i)assert(transfer.draw(ctx,actor,glm::mat4(1)));
        assert(models::worldSubmits==count+1 && pairedSubmits==1 && stack.values.size()==1);
        cfg.disableChestModels=true;
        TransferModel fallback;
        assert(fallback.prepare(chest,{},{},chest,cfg,true) && !fallback.worldRoute && fallback.native());
    }
    primary->clear();both->left.clear();both->profiles.clear();
    std::cout<<"PASS renderer evidence, no provider or glint conflicts and matching model precedence\n";
}
void readinessTransition(clips::Bank const& bank) {
    using Hands=Change::Hands;
    int world{};
    for(bool left:{false,true}) {
        Change c;
        auto hand=[](bool side) {return side?Hands{-1,12}:Hands{12,-1};};
        auto key=[](Hands h){return Selection{8,2,2,int(h.main)};};
        transfer::NativeReady witness;
        auto frame=[&](Hands current,Hands drawn,int tick) {
            bool allow=c.wantsPass(current) && witness.accepts(key(current),&world,current,tick);
            return c.update(&bank,key(current),&world,Owner::Standalone,tick,0,1,current,drawn,true,allow);
        };
        frame(hand(!left),hand(!left),0);
        auto cold=frame(hand(left),hand(!left),1);
        assert(!cold.transfer && (cold.mainActive || cold.offActive));
        for(int t=2;t<=28;++t){
            auto p=frame(hand(left),hand(left),t);
            assert(!p.transfer);
            witness={key(hand(left)),&world,12,t};
        }
        for(int t=29;t<43;++t) {
            auto p=frame(hand(!left),hand(!left),t);
            assert(p.transfer && p.left==(t<34?left:!left));
            witness={key(hand(!left)),&world,12,t};
        }
        assert(!frame(hand(!left),hand(!left),43).transfer);
    }
    std::cout<<"PASS cold swaps keep equip, warm swaps use handoff in both directions\n";
}

void guard() {
    Stack stack;
    bool applied=false,attempted=false,submitted=false;
    int calls=0;
    auto run=[&](glm::mat4 const& m){
        return transfer::submit(stack,m,applied,attempted,submitted,[&]{++calls;assert(applied);});
    };
    assert(!run(glm::mat4(0)) && !run(glm::mat4(1)) && !calls && !applied);
    attempted=false;
    auto nan=glm::mat4(1);nan[3][0]=NAN;
    assert(!run(nan) && !calls);
    attempted=false;
    stack.values.clear();
    assert(!run(glm::mat4(1)) && !calls);
    stack.values.push_back(glm::mat4(1));attempted=false;
    try {
        transfer::submit(stack,glm::mat4(2),applied,attempted,submitted,[]{throw 1;});
        assert(false);
    } catch(int) {}
    assert(!submitted && !applied && stack.values.size()==1 && stack.values[0]==glm::mat4(1));
    std::cout<<"PASS no submission on invalid transforms, scope restored on failure\n";
}
int sample(clips::Bank const& bank,ItemStack const& stack,Mount expected,bool toLeft,bool enabled,bool reverse,float rate) {
    using Hands=Change::Hands;
    Change change;
    auto hands=[](bool left){return left?Hands{-1,12}:Hands{12,-1};};
    auto from=hands(!toLeft);
    auto now=hands(toLeft);
    change.update(&bank,{5,0,1,int(from.main)},&bank,Owner::Standalone,0,0,rate,from,from,true,false);
    int frames=0,flights=0;
    auto bind=transfer::bind(expected,false,stack.id);
    auto contact=glm::inverse(bind)*glm::vec4(Change::palm(false),1);
    float sign=glm::determinant(glm::mat3(bind));
    for(int i=0;i<480;++i) {
        bool left=reverse&&i>=30?!toLeft:toLeft;
        int tick=1+i/10;
        float part=(i%10)/10.f;
        now=hands(left);
        TransferModel m;
        ItemStack empty;
        assert(m.prepare(left?empty:stack,left?stack:empty,i%3==1?stack:empty,i%3==2?stack:empty,options(enabled),true));
        assert(m.native() && m.nativeMount==expected);
        auto p=change.update(&bank,{5,0,1,int(now.main)},&bank,Owner::Standalone,tick,part,rate,now,now,true,change.wantsPass(now));
        if(!p.transfer)break;
        if(!reverse)assert(p.left==(i>=44?toLeft:!toLeft));
        m.place(p,p.main.item,p.off.item);
        auto hand=[&](bool side){return glm::vec3((side?p.off.item:p.main.item)*glm::vec4(Change::palm(side),1));};
        auto reference=hand(p.left);
        if(p.flight>=0){
            ++flights;
            reference=Change::arc(reference,hand(!p.left),p.flight,p.flightTicks);
        }
        assert(glm::length(glm::vec3(m.model*contact)-reference)<1e-5f);
        assert(glm::determinant(glm::mat3(m.model))*sign>0);
        Stack world;
        bool applied=i%2==0;
        int calls=0;
        auto invoke=[&] {
            return transfer::submit(world,m.model,applied,m.attempted,m.submitted,[&] {
                assert(applied && world.values.size()==2 && world.values.back()==m.model);
                ++calls;
            });
        };
        // Main only, off only, both callbacks or an arm-only late draw.
        if(i%4==0 || i%4==2)assert(invoke());
        if(i%4==1 || i%4==2)assert(invoke());
        if(!m.attempted)assert(invoke());
        assert(calls==1 && applied==(i%2==0) && world.values.size()==1 && world.values.front()==glm::mat4(1));
        ++frames;
    }
    if(reverse)assert(flights>0 && frames<480);
    else assert(frames==140 && flights==0);
    return frames;
}
} // namespace punchy::fixture

int main(int argc,char** argv) {
    if(argc!=2)return 2;
    using namespace punchy;
    using namespace punchy::fixture;
    auto bank=clips::Bank::read(argv[1]);
    checkReadiness();guard();readinessTransition(bank);
    int frames=0;
    Item ordinary,tool{true};
    for(bool left:{false,true})for(bool enabled:{false,true})for(bool reverse:{false,true})for(float rate:{.25f,1.f,3.f}){
        frames+=sample(bank,{"minecraft:apple",&ordinary},Mount::Flat,left,enabled,reverse,rate);
        frames+=sample(bank,{"minecraft:iron_sword",&tool},Mount::Sword,left,enabled,reverse,rate);
        frames+=sample(bank,{"minecraft:iron_axe",&tool},Mount::Handle,left,enabled,reverse,rate);
        frames+=sample(bank,{"minecraft:stone",&ordinary,true},Mount::Block,left,enabled,reverse,rate);
    }
    std::cout<<"PASS "<<frames<<" native frames, four binds, both hand directions, missing or duplicate callbacks, swaps and tosses\n";
}
