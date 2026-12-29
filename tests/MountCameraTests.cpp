#include "MountCamera.h"
#include <cstdio>
#include <cstdlib>
#include <limits>

namespace {
using namespace punchy;
constexpr Selection actor{44,-1,0,2};
void check(bool ok,char const* label) {
    std::printf("%s %s\n",ok?"PASS":"FAIL",label);
    if (!ok) std::exit(1);
}
bool near(glm::mat4 a,glm::mat4 b,float tolerance=.00005f) {
    for (int col=0; col<4; ++col) if (!(glm::length(a[col]-b[col])<tolerance)) return false;
    return true;
}
void inputs() {
    mount::Clock clock;
    auto changed=actor;
    changed.item=5;
    changed.slot=3;
    check(clock.begin(actor,9,12)==-1,"a frame alone cannot start a mount");
    clock.observe(actor,9,12);
    clock.observe(changed,9,22);
    check(clock.begin(actor,9,22)==12 && clock.begin(changed,9,23)==12 &&
          clock.begin(actor,8,22)==-1 && clock.begin(actor,9,24)==-1,
          "mount survives hotbar changes and rejects stale frames");
    auto restart=[&](Selection key,std::uint64_t id,int now) {
        clock.observe(key,id,now);
        return clock.begin(key,id,now)==now;
    };
    check(restart(actor,10,23) && restart({44,0},10,24) && restart({84,0},10,25) &&
          restart({84,0},10,1),"vehicle, dimension, actor and tick rewind reset the mount clock");
    clock.observe({84,0},0,2);
    check(clock.begin({84,0},10,2)==-1 && restart({84,0},10,3),"dismount clears the last horse");
    for (int mask=0; mask<16; ++mask) {
        settings::Config cfg;
        cfg.enableMod=(mask&1)!=0;
        cfg.showArms=(mask&2)!=0;
        cfg.enableCameraAnimations=(mask&4)!=0;
        bool local=(mask&8)!=0;
        for(int view=-1;view<=2;++view)
            if (mount::eligible(cfg,local,view)!=(mask==15 && view==0)) std::exit(1);
    }
    check(true,"64 local camera, perspective and settings combinations");
}
// Independent 3.2d camera reference. The two equal zero keys form a hold.
// On [0,1] the endpoint-duplicated Catmull-Rom basis reduces to this cubic.
// After swapping Y/Z and negating XYZ, expand Rz Ry Rx in column order.
glm::mat4 reference(double t) {
    if (t>=1.) return glm::mat4{1};
    double u=std::min(1.,t/.14), strength=u*u*(3.-2.*u);
    double k=-(1.+t*(-.5+t*(-1.5+t)))*strength*std::acos(-1.)/180.;
    double a=37.8462*k,b=17.4484*k,c=2.7292*k;
    double x=std::cos(a),y=std::cos(b),z=std::cos(c);
    double i=std::sin(a),j=std::sin(b),l=std::sin(c);
    glm::dmat4 q{1};
    q[0]={y*z,y*l,-j,0};
    q[1]={i*j*z-x*l,i*j*l+x*z,i*y,0};
    q[2]={x*j*z+i*l,x*j*l-i*z,x*y,0};
    return glm::mat4(q);
}
void camera(clips::Bank& bank) {
    auto& clip=bank.clips.at("newhorse_riding_mount");
    check(clip.length==1.2f && clip.speed==1.1f && clip.v2,"supplied 3.2d mount track");
    for (auto const& key:clip.tracks[clips::Camera].position)
        check(key.pre==glm::vec3{0} && key.post==glm::vec3{0},"zero camera offset");
    glm::mat4 view=glm::rotate(glm::mat4{1},.7f,{0,1,0});
    view=glm::rotate(view,-.42f,{1,0,0});
    view=glm::translate(view,{4,-2,8});
    for (int n=0;n<=300;++n) {
        int tick=50+n/10;
        auto turn=mount::rotation(bank,50,tick,float(n%10)*.1f);
        glm::mat4 q=turn.value_or(glm::mat4{1});
        auto expected=reference(n*.005);
        if (!near(q,expected)) {
            std::printf("FAIL mount sample %d %.6f %.6f\n",n,q[1][2],expected[1][2]);
            std::exit(1);
        }
        auto corrected=glm::transpose(q)*view;
        mount::Applied applied{actor.actor,19,actor.dimension,tick,q};
        if (!near(applied.toWorld(corrected),armToWorld(view)) ||
            !near(glm::inverse(corrected),glm::inverse(view)*q) ||
            !applied.matches(actor,19,tick) || applied.matches(actor,19,tick+1) ||
            applied.matches(actor,18,tick) || applied.matches({44,0},19,tick) ||
            applied.matches({45,-1},19,tick)) std::exit(1);
    }
    check(true,"301 Java ZYX, raw time, stationary eye, scope identity and arm compensation samples");
    check(!mount::rotation(bank,50,50,0) && !mount::rotation(bank,50,70,0) &&
          !mount::rotation(bank,50,75,.5f) && !mount::rotation(bank,50,78,0),
          "identity, hold and released frames preserve native camera");
    check(!mount::rotation(bank,50,49,0) && !mount::rotation(bank,-1,1,0) &&
          !mount::rotation(bank,50,51,std::numeric_limits<float>::quiet_NaN()) &&
          !mount::rotation(bank,50,51,1.01f),"invalid time preserves native camera");
    RidePlayback::Input horse{RidePlayback::Kind::Horse,19};
    horse.mountedAt=50;
    RidePlayback ride;
    auto first=ride.update(&bank,actor,53,.5f,horse);
    check(first.mounting && std::abs(first.phase-.175f)<.0001f,"entering first person during the mount");
    ride.cancel();
    auto later=ride.update(&bank,actor,110,.5f,horse);
    check(!later.mounting && std::abs(later.phase-3.025f)<.0001f,"return from F5 cannot replay the mount");
    bank.clips.erase("newhorse_riding_idle");
    check(mount::rotation(bank,50,51,0).has_value(),"loop alone can supply the base");
    bank.clips.erase("newhorse_riding_loop");
    check(!mount::rotation(bank,50,51,0),"missing base ride suppresses the camera");
}
}
int main(int argc,char** argv) {
    if (argc!=2) return 2;
    inputs();
    auto bank=punchy::clips::Bank::read(argv[1]);
    camera(bank);
}
