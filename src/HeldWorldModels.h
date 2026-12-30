#pragma once
#include "HeldModels.h"
#include "HeldWorldMotion.h"
#include <glm/gtc/matrix_transform.hpp>

namespace punchy::held {
using Mat=glm::mat4;
using V=glm::vec3;
constexpr float pi=3.14159265358979323846f;
inline Mat scaled(Mat const& m,float scale) { return glm::scale(m,V{scale}); }
inline Mat xyz(Mat const& m,V degrees) {
    auto t=glm::rotate(m,glm::radians(degrees.x),V{1,0,0});
    t=glm::rotate(t,glm::radians(degrees.y),V{0,1,0});
    return glm::rotate(t,glm::radians(degrees.z),V{0,0,1});
}
// ModelPart uses ZYX in radians. Item and cargo profiles use XYZ degrees.
inline Mat part(Mat const& m,V position,V rot={}) {
    auto t=glm::translate(m,position);
    if (rot.z) t=glm::rotate(t,rot.z,V{0,0,1});
    if (rot.y) t=glm::rotate(t,rot.y,V{0,1,0});
    if (rot.x) t=glm::rotate(t,rot.x,V{1,0,0});
    return t;
}
inline Mat profile(Entry const& entry,bool left) {
    float s=left?-1.f:1.f;
    auto const& t=tuning[unsigned(entry.kind)][left];
    V c{-.04f*s,-.14f,.11f},offset{-.04f*s,-.03f,-.02f};
    auto m=glm::translate(scaled(Mat{1},t.scale),16.f*(c+t.pivot));
    return glm::translate(xyz(m,t.rotation),16.f*(t.offset+offset-c));
}
inline Mat cargo(Mat const& m,Profile const& t,float lift=0) {
    return scaled(xyz(glm::translate(m,16.f*(t.offset+V{0,lift,0})),t.rotation),t.scale);
}

inline Mat tableOrigin(Mat m) {
    m=xyz(glm::translate(m,V{0,-2.4f,.8f}),{45,0,0});
    return glm::translate(scaled(m,.52f),V{-8});
}
inline Mat bookOrigin(Mat const& table,float lift) {
    return scaled(glm::translate(table,V{8,12+16*lift,8}),1.25f);
}

class Builder {
    models::Model& out;
    std::size_t used{};
    models::Batch& surface(std::string_view texture) {
        for (std::size_t i=0;i<used;++i) if (out[i].texture==texture) return out[i];
        if (out.size()==used) out.emplace_back();
        auto& batch=out[used++];
        batch.texture=texture;
        batch.quads.clear();
        return batch;
    }
    static void face(models::Batch& b,Mat const& m,V p,V size,std::array<int,4> corners,
                     glm::vec4 uv,int turns=0) {
        auto& q=b.quads.emplace_back();
        for (int i=0;i<4;++i) {
            int bits=corners[i], index=(i+turns)&3;
            auto v=m*glm::vec4(p+V{bits&4?size.x:0,bits&2?size.y:0,bits&1?size.z:0},1);
            q[i]={v.x,v.y,v.z,index<2?uv.x:uv.z,index==1||index==2?uv.w:uv.y};
        }
    }

    // 26.4 ModelPart.Cube order. The native chest atlas uses an older
    // layout, swapping front/back and caps, and reversing the side faces.
    void cube(std::string_view tex,Mat const& m,V p,V size,float u,float v,
              float width,float height,bool chestUV=false) {
        auto& b=surface(tex);
        float x=size.x,y=size.y,z=size.z;
        // The native single-copper atlases differ in both side placement
        // and orientation of individual caps. The latch retains the old UVs.
        bool copper=chestUV && x==14 && tex.starts_with("textures/entity/chest/copper_");
        bool swapSides=copper && !tex.ends_with("weathered");
        auto side=[&](std::array<int,4> corners,float a,float span,bool reverseX=false) {
            auto uv=glm::vec4{a,v+z,a+span,v+z+y};
            if (chestUV) uv={uv.z,uv.w,uv.x,uv.y};
            if (reverseX) std::swap(uv.x,uv.z);
            face(b,m,p,size,corners,uv/glm::vec4{width,height,width,height},3);
        };
        auto top=[&](std::array<int,4> corners,float a,bool invert) {
            auto uv=glm::vec4{a,v,a+x,v+z};
            if (invert!=chestUV) std::swap(uv.y,uv.w);
            if (copper && (invert ? !tex.ends_with(v==0?"default":"oxidized") : v==0))
                std::swap(uv.x,uv.z);
            face(b,m,p,size,corners,uv/glm::vec4{width,height,width,height},3);
        };
        top({5,1,0,4},u+z+(chestUV?x:0),false);
        top({6,2,3,7},u+z+(chestUV?0:x),true);
        side({0,1,3,2},swapSides?u+z+x:u,z,swapSides);
        side({4,0,2,6},u+z+(chestUV?z+x:0),x,copper && v==0 && tex.ends_with("exposed"));
        side({5,4,6,7},swapSides?u:u+z+x,z,swapSides);
        side({1,5,7,3},u+z+(chestUV?0:z+x),x);
    }
    void chest(Mat m,float lid,std::string_view tex="textures/entity/chest/normal") {
        // Default NORTH block state, including the physical latch.
        m=part(glm::translate(m,V{8,0,8}),{},{0,-pi,0});
        m=glm::translate(m,V{-8,0,-8});
        cube(tex,m,{1,0,1},{14,10,14},0,19,64,64,true);
        auto closed=1.f-lid;
        auto hinge=part(m,{0,9,1},{-(1.f-closed*closed*closed)*pi*.5f,0,0});
        cube(tex,hinge,{1,0,0},{14,5,14},0,0,64,64,true);
        cube(tex,hinge,{7,-2,14},{2,4,1},0,0,64,64,true);
    }
    void vessel(Entry const& e,Mat m,Pose p) {
        auto tex=e.texture;
        m=xyz(scaled(glm::translate(m,V{0,16*p.lift,0}),.6f),{0,180,0});
        auto origin=glm::translate(m,V{0,6,0});
        auto hull=xyz(glm::scale(origin,V{-1,-1,1}),{0,90,0});
        if (e.raft()) {
            auto raft=part(hull,{0,-2.1f,1},{1.5708f,0,0});
            cube(tex,raft,{-14,-11,-4},{28,20,4},0,0,128,64);
            cube(tex,raft,{-14,-9,-8},{28,16,4},0,0,128,64);
        } else {
            cube(tex,part(hull,{0,3,1},{pi/2,0,0}),{-14,-9,-3},{28,16,3},0,0,128,64);
            cube(tex,part(hull,{-15,4,4},{0,1.5f*pi,0}),{-13,-7,-1},{18,6,2},0,19,128,64);
            cube(tex,part(hull,{15,4,0},{0,pi/2,0}),{-8,-7,-1},{16,6,2},0,27,128,64);
            cube(tex,part(hull,{0,4,-9},{0,pi,0}),{-14,-7,-1},{28,6,2},0,35,128,64);
            cube(tex,part(hull,{0,4,9}),{-14,-7,-1},{28,6,2},0,43,128,64);
        }
        for (int i=0;i<2;++i) {
            float ry=std::sin(1.f)*pi/4.f;
            auto paddle=part(hull,{3,e.raft()?-4.f:-5.f,i?-9.f:9.f},
                             {-5.f*pi/24.f+p.paddle,i?pi-ry:ry,pi/16.f});
            float u=e.raft()?float(40*i):62.f,v=e.raft()?24.f:float(i*20);
            cube(tex,paddle,{-1,0,-5},{2,2,18},u,v,128,64);
            cube(tex,paddle,{i?.001f:-1.001f,-3,8},{1,6,7},u,v,128,64);
        }
        if (e.cargo==Cargo::Chest) chest(cargo(xyz(origin,{0,90,0}),e.raft()?raftCargo:boatCargo),p.lid);
    }
    void block(Mat const& m,V pos,V size,std::string_view top,std::string_view side,
               std::string_view bottom,glm::vec4 uv={0,0,1,1},bool rod=false,bool pistonTop=false) {
        if (!top.empty()) face(surface(top),m,pos,size,{2,3,7,6},{0,0,1,1},pistonTop?2:0);
        if (!bottom.empty()) face(surface(bottom),m,pos,size,{1,0,4,5},{0,0,1,1});
        auto& b=surface(side);
        face(b,m,pos,size,{6,4,0,2},uv,rod?3:0);
        face(b,m,pos,size,{3,1,5,7},uv,rod?3:0);
        face(b,m,pos,size,{2,0,1,3},uv,rod?3:0);
        face(b,m,pos,size,{7,5,4,6},uv,rod?3:0);
    }
    void piston(Entry const& e,Mat m,Pose p) {
        constexpr auto side="textures/blocks/piston_side";
        constexpr auto bottom="textures/blocks/piston_bottom";
        m=glm::translate(scaled(glm::translate(m,V{0,-1.92f,1.28f}),.62f),V{-8});
        if (p.extension<=.01f && p.floatHead<=.01f) {
            block(m,{},V{16},e.texture,side,bottom,{0,0,1,1},false,true);
            return;
        }
        block(m,{},{16,12,16},"textures/blocks/piston_inner",side,bottom,{0,.25f,1,1},false,true);
        auto head=glm::translate(m,V{0,16*(p.extension+p.floatHead),0});
        block(head,{0,12,0},{16,4,16},e.texture,side,"textures/blocks/piston_top_normal",{0,0,1,.25f},false,true);
        block(head,{6,-4,6},{4,16,4},{},side,{},{0,0,1,.25f},true);
    }
    // Hopper element faces carry no explicit UVs. Project their bounds onto
    // the full 16px texture, omitting the two end caps where rims meet.
    void hopper(Mat const& m,V lo,V hi,bool top,bool bottom,bool sides=true) {
        auto size=hi-lo;
        auto a=lo/16.f,b=hi/16.f;
        if (top) face(surface(bottom?"textures/blocks/hopper_inside":"textures/blocks/hopper_top"),
                      m,lo,size,{2,3,7,6},{a.x,a.z,b.x,b.z});
        if (bottom) face(surface("textures/blocks/hopper_inside"),m,lo,size,{1,0,4,5},{a.x,1-b.z,b.x,1-a.z});
        auto& wall=surface("textures/blocks/hopper_outside");
        face(wall,m,lo,size,{6,4,0,2},{1-b.x,1-b.y,1-a.x,1-a.y});
        face(wall,m,lo,size,{3,1,5,7},{a.x,1-b.y,b.x,1-a.y});
        if (sides) {
            face(wall,m,lo,size,{2,0,1,3},{a.z,1-b.y,b.z,1-a.y});
            face(wall,m,lo,size,{7,5,4,6},{1-b.z,1-b.y,1-a.z,1-a.y});
        }
    }
    void cart(Entry const& e,Mat m,Pose p) {
        m=xyz(scaled(glm::translate(m,V{0,16*p.lift,0}),.65f),{0,180,0});
        auto origin=glm::translate(m,V{0,6,0});
        auto body=glm::scale(origin,V{-1,-1,1});
        cube(e.texture,part(body,{0,4,0},{pi/2,0,0}),{-10,-8,-1},{20,16,2},0,10,64,32);
        for (V pos : {V{-9,4,0},V{9,4,0},V{0,4,-7},V{0,4,7}}) {
            float yaw=pos.x<0 ? 1.5f*pi : pos.x>0 ? pi/2 : pos.z<0 ? pi : 0.f;
            cube(e.texture,part(body,pos,{0,yaw,0}),{-8,-9,-1},{16,8,2},0,0,64,32);
        }
        if (e.cargo==Cargo::Chest) chest(cargo(m,minecartCargo),p.lid);
        if (e.cargo==Cargo::Tnt) {
            // The item renderer offsets the cargo proxy. The Java minecart
            // mixin adds a second, local displacement after the proxy scale.
            auto offset=p.lift*1.7f;
            auto tnt=glm::translate(cargo(m,minecartCargo,offset),V{0,16*offset,0});
            block(tnt,{},V{16},"textures/blocks/tnt_top","textures/blocks/tnt_side","textures/blocks/tnt_bottom");
        }
        if (e.cargo==Cargo::Hopper || e.cargo==Cargo::Command) {
            auto mount=scaled(origin,.75f);
            mount=xyz(glm::translate(mount,V{-8,e.cargo==Cargo::Hopper?-7.f:-2.f,8}),{0,90,0});
            if (e.cargo==Cargo::Hopper) {
                hopper(mount,{0,10,0},{16,11,16},true,true);
                for (float x:{0.f,14.f}) hopper(mount,{x,11,0},{x+2,16,16},true,false);
                for (float z:{0.f,14.f}) hopper(mount,{2,11,z},{14,16,z+2},true,false,false);
                hopper(mount,{4,4,4},{12,10,12},false,true);
                hopper(mount,{6,0,6},{10,4,10},false,true);
            } else {
                block(mount,{},V{16},"textures/blocks/command_block_front_mipmap",
                      "textures/blocks/command_block_side_mipmap","textures/blocks/command_block_back_mipmap");
            }
        }
    }
    void table(Entry const& e,Mat m,Pose p) {
        m=tableOrigin(m);
        block(m,{},{16,12,16},e.texture,"textures/blocks/enchanting_table_side",
              "textures/blocks/enchanting_table_bottom",{0,.25f,1,1});
        auto centre=bookOrigin(m,p.bookLift);
        auto frame=xyz(glm::translate(centre,V{0,1.6f+.16f*std::sin(p.time*.1f),0}),{0,0,80});
        float angle=(std::sin(p.time*.02f)*.1f+1.25f)*p.open;
        constexpr auto book="textures/entity/enchanting_table_book";
        cube(book,part(frame,{0,0,-1},{0,pi+angle,0}),{-6,-5,-.005f},{6,10,.005f},0,0,64,32);
        cube(book,part(frame,{0,0,1},{0,-angle,0}),{0,-5,-.005f},{6,10,.005f},16,0,64,32);
        cube(book,part(frame,{},{0,pi/2,0}),{-1,-5,0},{2,10,.005f},12,0,64,32);
        V pages{std::sin(angle),0,0};
        cube(book,part(frame,pages,{0,angle,0}),{0,-4,-.99f},{5,8,1},0,10,64,32);
        cube(book,part(frame,pages,{0,-angle,0}),{0,-4,-.01f},{5,8,1},12,10,64,32);
        for (auto shift:{.25f,.75f}) {
            auto f=p.flip+shift;
            auto x=std::clamp((f-std::floor(f))*1.6f-.3f,0.f,1.f);
            cube(book,part(frame,pages,{0,angle-2*angle*x,0}),{0,-4,0},{5,8,.005f},24,10,64,32);
        }
    }
public:
    explicit Builder(models::Model& result):out(result) {}
    void bake(Entry const& entry,Pose pose,bool left) {
        used=0;
        auto m=profile(entry,left);
        switch (entry.kind) {
        case Kind::Chest: chest(m,pose.lid,entry.texture); break;
        case Kind::Piston: piston(entry,m,pose); break;
        case Kind::Boat: vessel(entry,m,pose); break;
        case Kind::Minecart: cart(entry,m,pose); break;
        case Kind::Table: table(entry,m,pose); break;
        }
        out.resize(used);
    }
};
} // namespace punchy::held
