#include "InspectionFrame.h"
#include "ReplayMotion.h"
#include "InspectionAudio.h"
#include <cstdio>
#define CHECK(t) do { if (!(t)) {std::fprintf(stderr,"FAIL at %d: %s\n",__LINE__,#t);return 1;} } while(false)
using namespace punchy;

namespace {
struct Replacements : clips::MixLookup {
    clips::Clip right,left;
    Replacements(clips::Bank const& source,float seconds) {
        bank=&source;
        right=source.clips.at("new_inspect_right");
        left=source.clips.at("new_inspect_left");
        for (auto c:{&right,&left}) {
            c->length=seconds*1.5f;
            c->speed=1.5f;
        }
        active=this;
    }
    ~Replacements(){active=nullptr;}
    clips::Clip const* lookup(std::string_view name,std::string_view type,bool off) const override {
        if (type!="inspect" || name!=(off?"new_inspect_left":"new_inspect_right")) return nullptr;
        return off?&left:&right;
    }
};
bool same(glm::mat4 const& a,glm::mat4 const& b) {
    for(int i=0;i<4;++i) if (!(glm::length(a[i]-b[i])<=1.e-5f)) return false;
    return true;
}
int replayCases(clips::Bank const& bank) {
    int snapshots{};
    for (bool left:{false,true}) for (float seconds:{1.f,22.f}) for (float rate:{.25f,1.f,1.8f}) {
        Replacements selected(bank,seconds);
        Gesture gesture;
        Selection key{42,0,1,4};
        auto main=left?Grip::Fist:Grip::Blade, other=left?Grip::Blade:Grip::Fist;
        auto live=gesture.update(Owner::Build,key,left?3:-1,100,main,other,true,false,true);
        auto clip=inspection::findClip(&bank,live.clipName(),left);
        CHECK(clip && clip==(left?&selected.left:&selected.right));
        live=inspection::bindReplacement(gesture,live,bank,*clip);
        CHECK(live.seconds()==seconds);
        auto wire=motion_stream::Access::capture(live,rate);
        wire.main=left?0:1;
        wire.off=left?3:0;
        CHECK(wire.valid(100) && wire.rate==rate && sizeof(wire)==152);
        float end=20*seconds/rate;
        for (auto t:{.1f,.7f,.1f,.999f,1.02f,1.25f,.65f,.65f,0.f}) {
            float elapsed=t*end;
            motion_stream::Playback seek{wire,elapsed};
            auto playback=seek.inspect(703,main,other,"","",&bank);
            float expected=live.progress(Frame{100+int(elapsed),elapsed-float(int(elapsed))},rate);
            CHECK(bool(playback.actor)==(expected<1.f));
            if (!playback.actor) continue;
            CHECK(playback.offhand==left && playback.seconds()==seconds && playback.actor==703);
            auto preserved=inspection::bindReplacement(gesture,playback,bank,*clip);
            CHECK(preserved.actor==703 && preserved.replayProgress==playback.replayProgress);
            float progress=playback.progress(Frame{0,0},.011f);
            CHECK(std::abs(expected-progress)<.00001f);
            auto a=inspection::at(*clip,progress*clip->length,left);
            auto b=inspection::at(*clip,expected*clip->length,left);
            CHECK(same(a.arm,b.arm) && same(a.item,b.item));
            if (left) {
                auto lhs=inspection::offhand(*clip,playback,progress,true);
                auto rhs=inspection::offhand(*clip,live,expected,true);
                CHECK(same(lhs.main.arm,rhs.main.arm) && same(lhs.held.item,rhs.held.item));
            }
            InspectionAudio audio;
            CHECK(audio.sample(playback,clip,progress,playback.replayProgress>=0.f?0.f:1.f).count==0);
            ++snapshots;
        }
    }
    std::printf("PASS %d mixed replay inspection pose and audio comparisons\n",snapshots);
    return 0;
}
}

int main(int argc,char** argv) {
    CHECK(argc==2);
    auto base=clips::Bank::read(argv[1]);
    CHECK(replayCases(base)==0);
    int samples=0;
    for (auto style:{InspectStyle::General,InspectStyle::Pickaxe,InspectStyle::Rework,InspectStyle::Classic,
                    InspectStyle::Horn,InspectStyle::GoldenDandelion}) for (auto left:{false,true}) {
        Inspection stock{43,10,style,left};
        if (left && !stock.offhandClip()) continue;
        auto const& clip=base.clips.at(std::string(stock.clipName()));
        auto mixed=stock;
        mixed.replacementSeconds=clip.length/clip.speed;
        CHECK(std::abs(stock.seconds()-mixed.seconds())<1.e-5f);
        for (int i=0; i<clip.length*120; ++i) {
            float t=float(i)/120.f;
            auto s=inspection::supportAt(mixed,clip,t);
            CHECK(s.bare==stock.usesSupport(t));
            CHECK(s.visible==stock.showsOffhandItem(t));
            CHECK(s.dual==stock.movesOffhand(t,true));
            CHECK(s.prop==stock.prop(t));
            ++samples;
        }
    }
    std::printf("PASS %d stock and replacement timeline comparisons\n",samples);
    Selection key{12,0,1,4};
    for (bool left:{false,true}) for (float seconds:{1.f,22.f}) {
        Gesture gesture;
        auto press=[&](int tick,bool keyDown) {
            return gesture.update(Owner::Build,key,left?3:-1,tick,
                left?Grip::Fist:Grip::Blade,left?Grip::Blade:Grip::Fist,keyDown,false,true);
        };
        auto action=press(10,true);
        CHECK(action.actor && action.offhand==left);
        auto const& stock=base.clips.at(std::string(action.clipName()));
        CHECK(!inspection::bindReplacement(gesture,action,base,stock).replacementSeconds);
        clips::Clip replacement=stock;
        replacement.length=seconds*1.5f;
        replacement.speed=1.5f;
        replacement.cues={
            {0,clips::Cue::Timeline,"dual_handed; hide_offhand_if_empty;"},
            {.1f,clips::Cue::Timeline,left?"right_switch_item_minecraft:diamond;show_offhand_if_empty;":
                                          "left_switch_item_minecraft:diamond;show_offhand_if_empty;"},
            {.15f,clips::Cue::Sound,"move1"},
            {.25f,clips::Cue::Timeline,left?"show_right_switch_item; hide_offhand_if_empty":
                                           "show_left_switch_item; hide_offhand_if_empty"},
            {.4f,clips::Cue::Timeline,"left_switch_item_custom:untrusted;right_switch_item_custom:untrusted;"}
        };
        action=inspection::bindReplacement(gesture,action,base,replacement);
        CHECK(action.seconds()==seconds);
        CHECK(!inspection::supportAt(action,replacement,.09f).bare);
        auto occupied=inspection::supportAt(action,replacement,.1f);
        CHECK(occupied.bare && !occupied.visible && occupied.prop=="minecraft:diamond");
        auto after=inspection::supportAt(action,replacement,.25f);
        CHECK(!after.bare && after.visible && after.prop.empty());
        CHECK(inspection::supportAt(action,replacement,.41f).prop.empty());
        InspectionAudio audio;
        CHECK(audio.sample(action,&replacement,.16f/replacement.length,1.f).count==1);
        CHECK(audio.sample(action,&replacement,.17f/replacement.length,1.f).count==0);
        int finish=10+int(20.f*seconds);
        CHECK(press(finish-1,false).actor);
        CHECK(!press(finish,false).actor);
        CHECK(!press(finish+1,true).replacementSeconds);
    }
    std::puts("PASS inspection clock, props, hand visibility and audio");
}
