// Real SpecialRoute, Change and rangedFrame with a small stand-in for the
// inventory and the renderer's own stack copy. Not a game test.
#include "AttachableMesh.h"
#include "Change.h"
#include "SpecialRoute.h"
#include "RangedLoad.h"
#include <iostream>
using namespace punchy;
using A=SpecialPlayback::Action;
struct Item { int id{-1}; std::string loaded; int stack{1}; };
constexpr int bow=12, sword=9;
struct Sim {
    clips::Bank const& bank;
    SpecialRoute route; Change change; RangedLoad fix;
    Item slot[3], drawn; int selected{}, quick{}, elapsed{-1};
    int activeSlot{-1},activeStack{};
    struct Out { int now{-1}, fixed{-1}; A action{}; bool lower{}, raise{}; };
    Out frame(int t,float part=0) {
        auto const& held=slot[selected];
        Selection carried{7,0,selected,held.id};
        SpecialPlayback::Pose special{};
        if (elapsed<0) activeSlot=-1;
        else if (activeSlot<0 || elapsed==0) { activeSlot=selected; activeStack=held.stack; }
        bool use=elapsed>=0 && SpecialRoute::sameRangedUse(selected,activeSlot,held.stack,activeStack,held.id==bow);
        if(drawn.id==held.id) {
            SpecialRoute::Input q; q.key=carried;
            q.id=held.id==bow?"minecraft:crossbow":"minecraft:iron_sword";
            q.crossbowStack=held.id==bow?held.stack:0;
            q.charged=!held.loaded.empty(); q.usingItem=use; q.elapsed=use?elapsed:0; q.quickCharge=quick;
            special=route.update(&bank,q,t,part,1);
        } else route.cancel();
        auto kind=held.id==bow?Change::Kind::Crossbow:Change::Kind::Ordinary;
        auto c=change.update(&bank,carried,&bank,Owner::Standalone,t,part,1,{held.id},{drawn.id},true,false,
            false,false,kind,Change::Kind::Ordinary,Change::occupation(special,use,false,false,false));
        Out o; o.action=special.action; o.lower=c.mainActive && !c.raising; o.raise=c.raising;
        if(drawn.id!=bow) return o;
        // Current rangedAttachment(): the held stack wins when the IDs match.
        auto const& old=held.id==drawn.id?held.loaded:drawn.loaded;
        o.now=attachable::rangedFrame(true,elapsed,quick,old,special.meshStarted);
        bool outgoing=o.lower || change.mainChanged(carried,held.id);
        auto const& load=fix.select(carried,drawn.id,outgoing,t,held.loaded,drawn.loaded);
        o.fixed=attachable::rangedFrame(true,use?elapsed:-1,quick,load,special.meshStarted);
        return o;
    }
};
int failed=0;
void check(bool ok,std::string const& what) { std::cout<<(ok?"PASS ":"FAIL ")<<what<<'\n'; failed+=!ok; }
int main(int,char** argv) {
    {
        Selection held{7,0,4,bow};
        RangedLoad load;
        auto use=[&](int tick,int remaining,int stack=14,bool loading=true) {
            return load.finalPull(held,stack,tick,remaining,remaining>0,loading);
        };
        check(!use(21,2) && !use(22,0),"early cancellation keeps the empty model");
        check(!use(31,1) && use(32,0) && use(32,0) && use(33,0) && !use(34,0),"bound the acknowledgement gap even if ammo never arrives");
        check(!use(8173,1) && use(8174,0) && use(8175,0) &&
              !use(8175,0,14,false) && !use(8175,0),
              "Quick Charge III can acknowledge in the middle of the second tick");
        check(!use(41,1) && !use(42,0,15) && !use(42,0),"different stack invalidates final pull");
        check(!use(51,1) && !use(52,0,14,false),"confirmed load takes precedence");
        use(61,1);
        held.slot++;
        check(!use(62,0),"slot change never inherits a pull");
    }
    auto bank=clips::Bank::read(argv[1]);
    std::string const arrow="minecraft:arrow", rocket="minecraft:firework_rocket";
    for(auto const& p:{arrow,rocket}) {
        int f=p==arrow?8:9; bool ok=true;
        Sim s{bank}; s.slot[0]={bow,p}; s.drawn=s.slot[0];
        for(int t=0;t<30;++t) { if(t==10) s.slot[0].loaded=s.drawn.loaded="";
            for(float x:{0.f,.5f}) { auto o=s.frame(t,x);
                ok&=o.now==(t<10?f:4) && o.fixed==o.now && (o.action==A::Shot)==(t>=10); } }
        check(ok,p+": shot clip and empty mesh start on the same frame");
    }
    for(int q=0;q<=3;++q) for(int lag:{0,2}) {
        Sim s{bank}; s.quick=q; s.slot[0]=s.drawn={bow,""}; int n=25-5*q,plain=0; bool ok=true,order=true; int prev=4;
        int first5=-1;
        for(int t=0;t<n+20;++t) { s.elapsed=t<n?t:-1; if(t==n+lag) s.slot[0].loaded=s.drawn.loaded=arrow;
            auto o=s.frame(t); ok&=o.now==o.fixed; if(o.now==5) first5=t;
            if(t>=n) { if(o.now==4) ++plain; ok&=t<n+lag || o.now==8; } else { order&=o.now>=prev && o.now<8; prev=o.now; } }
        check(ok && order && plain==lag,"quick charge "+std::to_string(q)+", charge arrives "+std::to_string(lag)+
            " ticks late: "+std::to_string(plain)+" plain frames, pulling_0 seen "+(first5<0?"no":"yes"));
    }
    struct Case { std::string a,b; char const* name; };
    int wrongNow=0;
    for(auto const& c:{Case{arrow,"","loaded to empty"},{"",arrow,"empty to loaded"},{rocket,arrow,"rocket to arrow"},{arrow,rocket,"arrow to rocket"}})
    for(bool early:{false,true}) {
        auto want=[](std::string const& s){return s.empty()?4:s.starts_with("minecraft:arrow")?8:9;};
        Sim s{bank}; s.slot[0]={bow,c.a}; s.slot[1]={bow,c.b}; s.drawn=s.slot[0]; int bad=0,fixbad=0,lower=0; bool shot=false;
        for(int t=0;t<30;++t) { if(t==5) s.selected=1; if(t>=(early?5:8)) s.drawn=s.slot[1];
            for(float x:{0.f,.5f}) { auto o=s.frame(t,x); int w=(t<5||o.lower)?want(c.a):want(c.b);
                bad+=o.now!=w; fixbad+=o.fixed!=w; lower+=o.lower; shot|=o.action==A::Shot; } }
        wrongNow+=bad;
        check(!fixbad && !shot && lower,std::string(c.name)+(early?", renderer swaps at once":", renderer swaps after 3 ticks")+
            ": current wrong on "+std::to_string(bad)+" of "+std::to_string(lower)+" lowering samples, fix "+std::to_string(fixbad));
    }
    check(wrongNow>0,"current code reproduces the crossbow to crossbow fault");
    for(bool refreshed:{true,false}) {
        Sim s{bank}; s.slot[0]={bow,arrow}; s.slot[1]={sword,""}; s.drawn=s.slot[0]; int bad=0,fixbad=0; bool shot=false;
        for(int t=0;t<30;++t) { if(t==5) { s.slot[0].loaded=""; if(refreshed) s.drawn.loaded=""; }
            if(t==6) s.selected=1; if(t==9) s.drawn=s.slot[1];
            auto o=s.frame(t); if(t>=6) shot|=o.action==A::Shot; if(t>=5 && o.now>=0) { bad+=o.now!=4; fixbad+=o.fixed!=4; } }
        check(!shot && !fixbad && (bad>0)==!refreshed,std::string("fire then switch to sword, renderer copy ")+
            (refreshed?"refreshed":"stale")+": current wrong on "+std::to_string(bad)+" ticks, fix 0");
    }
    { Sim s{bank}; s.slot[0]={bow,arrow}; s.slot[1]={bow,""}; s.slot[2]={bow,rocket}; s.drawn=s.slot[0]; int bad=0; int last=0;
      for(int t=0;t<40;++t) { if(t==5)s.selected=1; if(t==6)s.selected=2; if(t>=9)s.drawn=s.slot[2];
        auto o=s.frame(t); if(o.lower) bad+=o.fixed!=8; if(o.raise) bad+=o.fixed!=9; last=o.fixed; }
      check(!bad && last==9,"rapid scroll over three crossbows"); }
    { Sim s{bank}; s.slot[0]={bow,""}; s.slot[1]={sword,""}; s.drawn=s.slot[0]; bool ok=true;
      for(int t=0;t<40;++t) { s.elapsed=t<18?t:-1; if(t==18)s.selected=1; if(t==21)s.drawn=s.slot[1]; if(t==28)s.selected=0; if(t==31)s.drawn=s.slot[0];
        auto o=s.frame(t); if(t>=18 && o.now>=0) ok&=o.now==4 && o.fixed==4 && o.action!=A::Load && o.action!=A::Shot; }
      check(ok,"loading stopped by a slot change leaves a plain crossbow"); }
    { Sim s{bank}; s.slot[0]={bow,""}; s.slot[1]={bow,""}; s.drawn=s.slot[0]; int ghost=0;
      for(int t=0;t<40;++t) { s.elapsed=t<20?t:-1; if(t==18)s.selected=1; auto o=s.frame(t); if(t>=18) ghost+=o.action==A::Load; }
      check(ghost==0,"a delayed use timer cannot continue charging in a different slot"); }
    for(auto const& p:{arrow,rocket}) {
        Sim s{bank}; s.slot[0]=s.drawn={bow,p,11}; bool ok=true;
        for(int t=0;t<12;++t) {
            if(t==5)s.slot[0]=s.drawn={bow,"",12};
            auto o=s.frame(t); ok&=o.action!=A::Shot && (t<5 || o.fixed==4);
        }
        check(ok,p+" replaced by an empty crossbow in the same slot without firing");
    }
    for(int q=0;q<=3;++q) {
        Sim s{bank}; s.quick=q; s.slot[0]=s.drawn={bow,"",101}; s.slot[1]={bow,"",102};
        int n=25-5*q; bool ok=true;
        for(int t=0;t<=n+10;++t) {
            if(t==4) {s.selected=1; s.drawn=s.slot[1];}
            s.elapsed=t<6?t:t<n+6?t-6:-1;
            if(t==n+6)s.slot[1].loaded=arrow;
            if(t==n+8)s.slot[1].loaded="";
            for(float x:{0.f,.5f}) {
                auto o=s.frame(t,x);
                if(t==4 || t==5)ok&=o.action!=A::Load && o.fixed==4;
                if(t==6)ok&=o.action==A::Load;
                if(t==n+6)ok&=o.fixed==8;
                if(t>=n+8)ok&=o.fixed==4 && o.action==A::Shot;
            }
        }
        check(ok,"new slot restarts and fires with Quick Charge "+std::to_string(q));
    }
    { Sim s{bank}; s.slot[0]=s.drawn={bow,"",17}; bool ok=true;
      for(int t=0;t<22;++t) {
        s.elapsed=t;
        if(t==16)s.slot[0]=s.drawn={bow,"",18};
        auto o=s.frame(t); if(t>=16)ok&=o.action!=A::Load && o.action!=A::Shot && o.fixed==4;
      }
      check(ok,"a replacement crossbow cannot inherit a draw from the previous stack"); }
    { Sim s{bank}; s.slot[0]=s.drawn={bow,arrow,20}; bool ok=true;
      for(int t=0;t<10;++t) {
        if(t==4)s.slot[0].stack=0;
        if(t==6)s.slot[0].loaded="";
        auto o=s.frame(t); if(t>=6)ok&=o.action==A::Shot && o.fixed==4;
      }
      check(ok,"temporary request ID cannot hide an observed shot"); }
    { Sim s{bank}; s.slot[0]=s.drawn={bow,arrow,40}; bool ok=true;
      for(int t=0;t<9;++t) {
        if(t==3)s.slot[0].stack=0;
        if(t==5)s.slot[0]=s.drawn={bow,"",41};
        auto o=s.frame(t); ok&=o.action!=A::Shot && (t<5 || o.fixed==4);
      }
      check(ok,"a pending client request preserves the last known loaded stack"); }
    { Sim s{bank}; s.slot[0]=s.drawn={bow,arrow,75}; bool ok=true;
      for(int t=0;t<14;++t) {
        if(t==5)s.slot[0].loaded="";
        if(t==6)s.slot[0].stack=76;
        auto o=s.frame(t); if(t>=5)ok&=o.action==A::Shot && o.fixed==4;
      }
      check(ok,"an ID refresh after a genuine shot keeps the recoil clip"); }
    for(auto const& old:{arrow,rocket}) for(bool lag:{false,true}) {
        // The next crossbow starts drawing on the very frame of the scroll.
        // Its copied renderer stack can still contain the previous projectile.
        Sim s{bank}; s.slot[0]=s.drawn={bow,old,101}; s.slot[1]={bow,"",102};
        bool clean=true; int wrong{},shots{};
        for(int t=0;t<65;++t) {
            if(t==5) s.selected=1;
            if(t==(lag?8:5)) s.drawn=s.slot[1];
            s.elapsed=t>=5 && t<30 ? t-5 : -1;
            if(t==30) s.slot[1].loaded=old==arrow?rocket:arrow;
            if(t==32) s.slot[1].loaded="";
            for(float part:{0.f,.5f}) {
                auto o=s.frame(t,part);
                if(t<5) continue;
                int expected=t<30?(t+part<5+25*.7917f/1.25f?4:6):t<32?(old==arrow?9:8):4;
                wrong+=o.fixed!=expected;
                clean&=!o.lower && !o.raise;
                if(o.action==A::Shot)++shots;
                if(t==32)clean&=o.action==A::Shot;
            }
        }
        check(clean && shots>0 && !wrong,"immediate draw of second crossbow, stale projectile frames "+std::to_string(wrong));
    }
    for(bool cross:{false,true}) {
        SpecialRoute route;
        SpecialRoute::Input in;
        in.id=cross?"minecraft:crossbow":"minecraft:bow";in.key={7,0,1,12};
        in.usingItem=true;
        bool ok=true;
        for(int t=0;t<40;++t) {
            in.elapsed=t%20; // A release and press between two rendered frames.
            for(float partial:{0.f,.5f}) {
                auto p=route.update(&bank,in,t,partial,1);
                if(t==20)ok&=!p.meshStarted && p.time<.026f;
                if(t==39)ok&=p.meshStarted;
            }
        }
        check(ok,std::string(in.id)+" restarts at the first pose after an unrendered interruption");
    }
    for(auto const& loaded:{arrow,rocket}) {
        SpecialRoute route;
        SpecialRoute::Input in;
        in.id="minecraft:crossbow";in.key={7,0,1,12};in.crossbowStack=43;
        int shots{};bool ok=true;
        for(int t=0;t<35;++t) {
            in.charged=t<5;
            for(float partial:{0.f,.5f}) {
                auto pose=route.update(&bank,in,t,partial,1);
                int model=attachable::rangedFrame(true,-1,0,in.charged?loaded:"",pose.meshStarted);
                if(pose.action==A::Shot && pose.time==0)++shots;
                ok&=model==(in.charged?(loaded==arrow?8:9):4) && (t!=5 || pose.action==A::Shot);
            }
        }
        check(ok && shots==1,"one discharge, one recoil and immediate empty model: "+loaded);
    }
    std::cout<<(failed?"FAILED ":"ALL PASSED ")<<failed<<'\n'; return failed!=0;
}
