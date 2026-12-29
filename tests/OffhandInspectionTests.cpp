// Checks the new offhand rules against the imported clip cues, and the arm
// and item paths they select. Not a game or renderer test.
#include "Gesture.h"
#include "InspectionFrame.h"
#include <iostream>
using namespace punchy;
int failed=0;
void check(bool ok,std::string const& what) { std::cout<<(ok?"PASS ":"FAIL ")<<what<<'\n'; failed+=!ok; }
float distance(glm::mat4 const& a,glm::mat4 const& b) {
    float d=0; for(int c=0;c<4;++c) for(int r=0;r<4;++r) d=std::max(d,std::abs(a[c][r]-b[c][r])); return d;
}
int main(int,char** argv) {
    auto bank=clips::Bank::read(argv[1]); glm::mat4 const rest{1};
    for(auto st:{InspectStyle::General,InspectStyle::Rework,InspectStyle::Classic,InspectStyle::Pickaxe,InspectStyle::Horn,InspectStyle::GoldenDandelion}) {
        Inspection n{1,0,st}; std::string name(n.clipName()); auto const& c=bank.clips.at(name);
        bool visible=true,cues=true,emptyKept=true,dual=false,finite=true; float step=0; glm::mat4 last=rest; int hidden=0;
        for(auto const& q:c.cues) if(q.kind==clips::Cue::Timeline && q.value.find("dual_handed")!=q.value.npos) dual=true;
        for(int i=0;i<=int(c.length*200);++i) {
            float t=i/200.f; visible=true;
            for(auto const& q:c.cues) if(q.kind==clips::Cue::Timeline && q.time<=t) {
                auto const& v=q.value;
                if(v.find("show_left_switch_item")!=v.npos) visible=true;
                else if(v.find("hide_left_switch_item")!=v.npos || v.find("left_switch_item_minecraft")!=v.npos) visible=false;
            }
            cues&=visible==n.showsOffhandItem(t) && n.movesOffhand(t,true)==dual && (n.prop(t).empty() || !n.showsOffhandItem(t));
            emptyKept&=n.movesOffhand(t,false)==n.usesSupport(t);
            hidden+=!visible;
            auto h=inspection::settle(inspection::at(c,t,true),(c.length-t)/c.speed);
            for(int k=0;k<16;++k) finite&=std::isfinite(h.arm[k/4][k%4]) && std::isfinite(h.item[k/4][k%4]);
            step=std::max(step,distance(h.arm,last)); last=h.arm;
        }
        check(cues,name+": offhand item follows the clip cues, hidden for "+std::to_string(hidden/200.f)+" s"+(dual?"":" (hand stays at rest)"));
        check(emptyKept,name+": empty offhand unchanged");
        if(!dual) continue;
        auto a=inspection::at(c,0,true),b=inspection::settle(inspection::at(c,c.length,true),0);
        check(finite && distance(a.arm,rest)<1e-3f && distance(b.arm,rest)<1e-3f && distance(b.item,rest)<1e-3f,
              name+": offhand starts "+std::to_string(distance(a.arm,rest))+" and ends "+std::to_string(distance(b.arm,rest))+" from rest");
        if(!c.tracks[clips::LeftGrip].position.size() && !c.tracks[clips::LeftGrip].rotation.size()) {
            float d=0; for(float t=0;t<c.length;t+=.05f) { auto h=inspection::at(c,t,true); d=std::max(d,distance(h.arm,h.item)); }
            check(d<1e-3f,name+": carried item stays fixed in the left hand");
        }
    }
    auto start=[](Grip off) { Gesture g; return g.update(Owner::Standalone,{7,0,0,4},9,10,Grip::Blade,off,true,false,true).actor!=0; };
    check(gripFor("minecraft:shield")==Grip::Reserved && !start(Grip::Reserved),"a reserved offhand still blocks inspection");
    check(start(Grip::General),"a shield passed as General allows it");
    std::cout<<(failed?"FAILED ":"ALL PASSED ")<<failed<<'\n'; return failed!=0;
}
