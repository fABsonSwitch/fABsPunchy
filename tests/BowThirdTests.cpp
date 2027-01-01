#include "BowThird.h"
#include "HeldModels.h"
#include "RangedLoad.h"
#include <exception>
#define CHECK(test) do{if(!(test)){std::fprintf(stderr,"FAIL line %d: %s\n",__LINE__,#test);return 1;}}while(false)
#include <cstdio>
#include <limits>
using namespace punchy;
using namespace punchy::third;
struct Pair { models::Library right,left; };
static bool close(glm::mat4 const& a,glm::mat4 const& b) {
    for(int i=0;i<4;++i)if(glm::length(a[i]-b[i])>.00001f)return false;
    return true;
}
int main(int argc,char** argv) try {
    if(argc!=2)return 2;
    // QA236 retained a 75-joint Epic rig next to the active stock player.
    std::array<std::string_view,75> epic{};
    epic[31]="leftforearm";epic[42]="rightForearm";epic[63]="efcrossbow";epic[64]="efbow";
    auto name=[](std::string_view key){return key;};
    for (auto owner:{Owner::Standalone,Owner::Idle,Owner::Combat,Owner::Legacy,Owner::Moves,Owner::Build})
        CHECK(bow::cachedEpic(owner,epic,name)==(owner==Owner::Build));
    CHECK(!bow::cachedEpic(Owner::Build,std::array<std::string_view,17>{},name));
    auto authored=epic;
    authored[63]="efCrossbow";authored[64]="efBow";
    CHECK(bow::cachedEpic(Owner::Build,authored,name));
    CHECK(!bow::cachedEpic(Owner::Combat,authored,name));
    for (auto i:{31,42,63,64}) {
        auto unknown=epic;unknown[i]="custom";
        CHECK(!bow::cachedEpic(Owner::Build,unknown,name));
    }
    {
        struct Joint {std::string_view label;glm::mat4 pose{1.f};};
        std::array<Joint,75> rig{};
        std::array names{"root","body","rightArm","leftarm","rightitem","leftItem",
                         "rightForearm","leftforearm","efbow","efcrossbow"};
        for (size_t i=0;i<names.size();++i) rig[i].label=names[i];
        auto inactive=[](auto const& joints,bool remote=false) {
            return bow::dormantEpic(joints,[](auto const& j){return j.label;},[](auto const& j){return j.pose;},remote);
        };
        CHECK(inactive(rig));
        // Player geometries spell these names in mixed case. Retained
        // hierarchies can also expose the lowercase form after loading.
        auto source=rig;
        source[8].label="efBow";source[9].label="efCrossbow";
        CHECK(inactive(source));
        source[2].pose[1][0]=.01f;
        CHECK(!inactive(source));
        CHECK(!inactive(source,true));
        source[10].label="efBowBack";source[11].label="efCrossbowBack";
        source[12].label="efBlade_swordBack";source[13].label="efSheathBack";
        CHECK(inactive(source,true));
        CHECK(!inactive(source));
        for (size_t i=0;i<14;++i) {
            auto partial=source;
            partial[i].label="unknown";
            CHECK(!inactive(partial,true));
            partial.back().label=source[i].label;
            partial[i].label=source[i].label;
            CHECK(!inactive(partial,true));
        }
        source[10].label="efbowback";source[11].label="efcrossbowback";
        source[12].label="efblade_swordback";source[13].label="efsheathback";
        CHECK(inactive(source,true));
        source[3].pose[0][0]=std::numeric_limits<float>::quiet_NaN();
        CHECK(!inactive(source,true));
        source=rig;source.back().label="efBow";
        CHECK(!inactive(source));
        for (size_t i=0;i<names.size();++i) {
            auto custom=rig;
            custom[i].label="custom";
            CHECK(!inactive(custom));
            custom[i].label=names[i];
            custom.back().label=names[i];
            CHECK(!inactive(custom));
        }
        for (size_t i=0;i<6;++i) for (int c=0;c<4;++c) for (int r=0;r<4;++r) {
            auto active=rig;
            active[i].pose[c][r]+=.00001f;
            CHECK(!inactive(active));
            active[i].pose[c][r]=std::numeric_limits<float>::quiet_NaN();
            CHECK(!inactive(active));
        }
        CHECK(!inactive(std::span{rig}.first(74)));
    }
    auto dir=std::filesystem::path(argv[1]);
    Pair banks{models::read(dir/"held_third_right.bin"),models::read(dir/"held_third_left.bin")};
    for(bool crossbow:{false,true}) {
        CHECK(bow::complete(banks,crossbow));
        for(int i=crossbow?4:0;i<(crossbow?10:4);++i)for(auto bank:{&banks.right,&banks.left}){
            auto entry=bank->extract(std::string(attachable::rangedFrames[i].key));
            CHECK(!entry.empty() && !entry.mapped().empty() && !bow::complete(banks,crossbow));
            bank->insert(std::move(entry));
        }
    }
    CHECK(!supportsItem("minecraft:bow",false) && !supportsItem("minecraft:bow",true));
    // Direct and V2 rendering can nest. Batch claims must not survive
    // into another perspective, another actor, or even another subpass.
    {
        using Scope=bow::GlintScope;
        int local{},remote{},mob{},view{},mirror{};
        CHECK(!Scope::inFrame());
        for (unsigned pass=0;pass<3;++pass) {
            Scope frame(nullptr,&view);
            CHECK(Scope::inFrame());
            for (auto who:{&local,&remote,&mob})for (bool left:{false,true}) {
                CHECK(!Scope::claimed(who,&view,left,71,21,8));
                Scope::claim(who,&mirror,left,71,21,8);
                CHECK(!Scope::claimed(who,&mirror,left,71,21,8));
                Scope::claim(who,&view,left,71,21,8);
                CHECK(Scope::claimed(who,&view,left,71,21,8));
                CHECK(!Scope::claimed(who,&view,left,71,21,9));
                CHECK(!Scope::claimed(who,&view,left,71,20,8));
                CHECK(!Scope::claimed(who,&view,left,72,21,8));
            }
            {
                Scope nested(nullptr,&view);
                CHECK(!Scope::claimed(&mob,&view,true,71,21,8));
                Scope::claim(&mob,&view,true,77);
            }
            CHECK(!Scope::claimed(&mob,&view,true,77));
            CHECK(Scope::claimed(&mob,&view,true,71,21,8));
        }
        CHECK(!Scope::inFrame() && !Scope::claimed(&mob,&view,true,71,21,8));
    }
    {
        models::Model model;
        CHECK(!opaque(model));
        model.resize(2);
        CHECK(opaque(model));
        for(auto flags:{models::Batch::Blend,models::Batch::Emissive,models::Batch::PotionTint}){
            model.back().flags=flags;
            CHECK(!opaque(model));
        }
    }
    for(bool left:{false,true})for(bool cross:{false,true}) {
        using Scope=bow::GlintScope;
        int actor{},other{},view{},second{};
        CHECK(!Scope::claimed(&actor,&view,left,cross));
        {
            Scope pass(&actor);
            CHECK(!Scope::claimed(&actor,&view,left,cross));
            Scope::claim(&actor,&view,left,cross);
            CHECK(Scope::claimed(&actor,&view,left,cross));
            CHECK(!Scope::claimed(&actor,&view,!left,cross) && !Scope::claimed(&actor,&view,left,!cross));
            CHECK(!Scope::claimed(&actor,&second,left,cross) && !Scope::claimed(&other,&view,left,cross));
            {
                Scope nested(&other);
                CHECK(!Scope::claimed(&actor,&view,left,cross) && !Scope::claimed(&other,&view,left,cross));
                Scope::claim(&actor,&second,left,cross);
                Scope::claim(&other,&view,left,cross);
                CHECK(Scope::claimed(&other,&view,left,cross));
            }
            CHECK(Scope::claimed(&actor,&view,left,cross) && !Scope::claimed(&other,&view,left,cross));
        }
        Scope next(&actor);
        CHECK(!Scope::claimed(&actor,&view,left,cross));
    }
    CHECK(!mob::supports(mob::Rig::Skeleton,"minecraft:bow"));
    CHECK(bow::pull(0,0)==1 && bow::pull(12,.999f)==1 && bow::pull(12,1)==2);
    CHECK(bow::pull(13,0)==2 && bow::pull(17,.999f)==2 && bow::pull(17,1)==3);
    CHECK(bow::pull(18,0)==3 && bow::pull(145,0)==3);
    CHECK(bow::pull(-1,0)==-1 && bow::pull(0,std::numeric_limits<float>::quiet_NaN())==-1);
    // Frame zero remains 3D even on the first/last tick of a use action.
    constexpr int expectedModels[2][2][8]={
        {{-1,0,1,2,3,-1,-1,-1},{-1,0,-1,-1,-1,-1,-1,-1}},
        {{-1,4,5,6,7,8,9,-1},{-1,4,-1,-1,-1,-1,-1,-1}}
    };
    for(bool cross:{false,true})for(bool same:{false,true})for(int i=-1;i<=6;++i)
        CHECK(bow::replicated(i,same,cross)==expectedModels[cross][same][i+1]);
    CHECK(attachable::rangedFrames[bow::replicated(0,true,false)].key=="minecraft:bow");
    CHECK(attachable::rangedFrames[bow::replicated(0,true,true)].key=="minecraft:crossbow");
    for(auto owner:{Owner::Standalone,Owner::Build,Owner::Idle,Owner::Combat,Owner::Legacy,Owner::Moves}) {
        bool free=owner==Owner::Standalone || owner==Owner::Build || owner==Owner::Idle;
        for(int m=0;m<4;++m)CHECK(bow::enabled(owner,m&1,m&2)==(free && !m));
    }
    CHECK(bow::ammo("minecraft:arrow")==8 && bow::ammo("minecraft:tipped_arrow")==8);
    CHECK(bow::ammo("minecraft:fireworks")==9 && bow::ammo("minecraft:firework_rocket")==9);
    CHECK(bow::ammo("minecraft:air")==0 && bow::ammo("")==0 && bow::ammo("other:rocket")==-1);
    struct Projectile {
        std::string_view name;
        bool isNull() const {return name.empty();}
        auto getTypeName() const {return name;}
    };
    struct Stack { Projectile const* mChargedItem; };
    Projectile empty{},arrow{"minecraft:arrow"},tipped{"minecraft:tipped_arrow"},
               rocket{"minecraft:fireworks"},firework{"minecraft:firework_rocket"},custom{"custom:charge"};
    CHECK(bow::chargedFrame(Stack{},Stack{&empty})==0);
    CHECK(bow::chargedFrame(Stack{&arrow},Stack{&tipped})==8);
    CHECK(bow::chargedFrame(Stack{&rocket},Stack{&firework})==9);
    for(auto loaded:{&arrow,&rocket,&custom}) {
        CHECK(bow::chargedFrame(Stack{loaded},Stack{})==-1);
        CHECK(bow::chargedFrame(Stack{},Stack{loaded})==-1);
    }
    CHECK(bow::chargedFrame(Stack{&arrow},Stack{&rocket})==-1);
    CHECK(bow::chargedFrame(Stack{&rocket},Stack{&arrow})==-1);
    CHECK(bow::chargedFrame(Stack{&custom},Stack{&custom})==-1);
    {
        Selection slot{70,1,4,9};
        for (auto terminal:{6,7})for (auto unloaded:{4,-1}) {
            RangedLoad pending;
            CHECK(!pending.worldPull(slot,29,100,1,terminal,false));
            CHECK(pending.worldPull(slot,29,101,0,unloaded,true));
            CHECK(pending.worldPull(slot,29,102,0,unloaded,true));
            CHECK(!pending.worldPull(slot,29,103,0,unloaded,true));
            for (auto loaded:{8,9}) {
                CHECK(!pending.worldPull(slot,29,200,1,terminal,false));
                CHECK(!pending.worldPull(slot,29,201,0,loaded,false));
                CHECK(!pending.worldPull(slot,29,201,0,unloaded,true));
            }
            CHECK(!pending.worldPull(slot,29,300,1,terminal,false));
            CHECK(!pending.worldPull(slot,30,301,0,unloaded,true));
            CHECK(!pending.worldPull(slot,29,302,0,unloaded,true));
            CHECK(!pending.worldPull(slot,29,400,1,terminal,false));
            CHECK(!pending.worldPull({70,1,5,9},29,401,0,unloaded,true));
            CHECK(!pending.worldPull(slot,29,500,2,terminal,false));
            CHECK(!pending.worldPull(slot,29,501,0,unloaded,true));
            CHECK(!pending.worldPull(slot,29,600,1,5,false));
            CHECK(!pending.worldPull(slot,29,601,0,unloaded,true));
        }
    }
    for(int quick=0;quick<=4;++quick) {
        int duration=25-5*quick;
        for(int t=0;t<=duration+1;++t) {
            int target=t>=duration?7:100*t>=58*duration?6:5;
            CHECK(attachable::rangedFrame(true,t,quick,{},true)==target);
        }
    }
    std::printf("PASS %d paired mesh keys, no ordinary draw, draw thresholds, ammo, native frames and owner gates\n",
                bow::complete(banks,true)?10:4);
    int count{};
    for(bool left:{false,true})for(float pitch:{-.9f,0.f,1.3f,2.2f}) {
        float side=left?1.f:-1.f;
        auto root=glm::scale(glm::translate(glm::mat4{1},{.3f,1.2f,-1.5f}),{1,-1,-1});
        auto body=glm::rotate(glm::mat4{1},.35f,{0,1,0});
        for(int n:{17,22,26})for(bool thin:{false,true}) {
            glm::vec3 rest{side*5,thin?-2.5f:-2,0};
            auto arm=glm::rotate(glm::translate(body,rest*glm::vec3{1,-1,1}),pitch,{1,0,0});
            auto joint=glm::translate(arm,{side,7,n==17?1.f:0.f});
            auto hand=left?Hand::Off:Hand::Main;
            auto anchor=joint;anchor[3]=glm::vec4(glm::vec3(anchor[3])/16.f,1);
            auto display=glm::translate(root*anchor,(left?glm::vec3{3.5f,2,-4}:glm::vec3{5,3,-3})/16.f);
            auto original=socketFrame(root,display,joint,hand,false,arm,body,rest,n);
            CHECK(original);
            for(auto angle:{0.f,-5.f,-10.f}) {
                auto jointMatrix=glm::rotate(joint,glm::radians(left?0.f:angle),{0,1,0});
                // World attachables supply a matrix in model pixels.
                auto top=glm::scale(root,glm::vec3{.9375f/16});
                auto pose=bow::pose(true,{},n,left,bow::root(top),body,arm,jointMatrix,rest);
                auto expected=top*arm;
                if(thin)expected[3]+=top*(body[0]*(-side*.5f));
                expected=glm::rotate(expected,glm::radians(-90.f),{1,0,0});
                expected=glm::rotate(expected,glm::radians(180.f),{0,1,0});
                expected=glm::translate(expected,{-side,2,-10});
                CHECK(pose && close(*pose,expected));
                auto unscaled=bow::pose(true,{},n,left,root,body,arm,jointMatrix,rest);
                CHECK(unscaled && close(*unscaled,*original));++count;
            }
            CHECK(!bow::pose(true,{},n,left,root,body,arm,glm::translate(joint,{1,0,0}),rest));
            CHECK(!bow::pose(true,{},n,left,root,body,arm,glm::rotate(joint,1.f,{0,1,0}),rest));
            CHECK(!bow::pose(true,{},n,left,glm::mat4{0},body,arm,joint,rest));
            CHECK(!bow::pose(true,{},n,left,root,body,arm,joint,rest+glm::vec3{1,0,0}));
            CHECK(!bow::pose(true,{},107,left,root,body,arm,joint,rest));
        }
        for(auto entity:{"skeleton","stray","bogged","parched","wither_skeleton","zombie","drowned",
                         "piglin","armor_stand","zombie_villager","vindicator","vex","zombie_pigman"}) {
            auto layout=mob::layout(std::string("minecraft:")+entity);
            auto rig=layout.rig;
            using R=mob::Rig;
            glm::vec3 rest{side*(rig==R::Parched?5.5f:5.f),-2,0},local{side,7,1};
            if(rig==R::Vex){rest={side*1.75f,3.75f,0};local={side*.25f,2.75f,0};}
            if(rig==R::Illager&&!left)local={-.5f,6,.5f};
            if(rig==R::WitherSkeleton&&!left)local.x=0;
            auto arm=glm::rotate(glm::translate(body,rest*glm::vec3{1,-1,1}),pitch,{1,0,0});
            auto jointMatrix=glm::translate(arm,local);
            auto pose=bow::pose(false,layout,layout.bones,left,root,body,arm,jointMatrix,rest);
            if(left && layout.single){CHECK(!pose);continue;}
            auto anchor=jointMatrix;anchor[3]=glm::vec4(glm::vec3(anchor[3])/16.f,1);
            auto display=glm::translate(root*anchor,(left?glm::vec3{3.5f,2,-4}:glm::vec3{5,3,-3})/16.f);
            auto normal=mob::socket(rig,left,false,root,display,jointMatrix,arm,body,rest);
            CHECK(normal && pose && close(*pose,normal->pose));++count;
            CHECK(!bow::pose(false,mob::layout("minecraft:witch"),layout.bones,left,root,body,arm,jointMatrix,rest));
            CHECK(!bow::pose(false,{},layout.bones,left,root,body,arm,jointMatrix,rest));
        }
    }
    std::printf("PASS %d matched player and adult mob sockets including stock bow aim, both arms and invalid rigs\n",count);
}
catch(std::exception const& e){std::fprintf(stderr,"%s\n",e.what());return 3;}
