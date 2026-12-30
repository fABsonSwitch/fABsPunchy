#pragma once
#include "PaddleWorld.h"
#include <vector>

namespace punchy::paddles {
inline bool nearPivot(glm::vec3 a,glm::vec3 b) {
    return glm::dot(a-b,a-b)<.00001f;
}
// Native boats keep the compiled mesh with empty CPU cube data. Match
// the physical pivot pair and the complete stock batch before submission.
inline bool stockBatch(bool cargo,size_t parts,int vertices) {
    // Chest boats can submit the eight hull/chest bones first, followed
    // by a separate skinned pair. Never bind the eight-bone hull itself.
    return cargo ? ((parts==2 && vertices==96) || (parts==10 && vertices==288))
                 : parts==7 && vertices==216;
}
inline int paddleSlot(size_t parts,bool left) {
    return (parts==2?0:5)+(left?0:1);
}
inline bool stockShape(size_t parts,bool left,glm::vec3 pivot,int index,size_t boxes) {
    return boxes==2 && index==paddleSlot(parts,left) && nearPivot(pivot,{3,-5,left?9.f:-9.f});
}
inline bool stockMatrix(bool left,glm::mat4 const& m) {
    if(!finite(m) || !nearPivot(glm::vec3{m[3]},glm::vec3{3,-5,left?9.f:-9.f}/16.f))return false;
    auto r=glm::mat3(m)*16.f;
    for(int j=0;j<3;++j)if(std::abs(glm::dot(r[j],r[j])-1.f)>.002f || std::abs(m[j].w)>.0001f)return false;
    return std::abs(glm::determinant(r)-1.f)<.002f && std::abs(m[3].w-1.f)<.0001f;
}
// Bedrock can still add a vertical idle offset to the support arm after
// the paddle grip was solved. Only align the matching arm/sleeve pair.
class SupportHeight {
    std::vector<glm::mat4>& bones;
    float before[2]{};
    bool changed{};
public:
    explicit SupportHeight(std::vector<glm::mat4>& target):bones(target){}
    SupportHeight(SupportHeight const&)=delete;
    SupportHeight& operator=(SupportHeight const&)=delete;
    bool align(glm::vec3 shoulder){
        if(changed || bones.size()!=2 || !finite(bones[0]) || !finite(bones[1]))return false;
        for(auto const& m:bones){
            auto d=glm::vec3(m[3])-shoulder;
            if(!(std::abs(d.x)<.001f && std::abs(d.z)<.001f && std::abs(d.y)<1.f) ||
               std::abs(m[3].w-1.f)>.0001f || glm::length(m[0])<.01f)return false;
        }
        if(!nearPivot(glm::vec3(bones[0][3]),glm::vec3(bones[1][3])))return false;
        for(int i=0;i<2;++i){
            before[i]=bones[i][3].y;
            bones[i][3].y=shoulder.y;
        }
        return changed=true;
    }
    ~SupportHeight(){
        if(changed)for(int i=0;i<2;++i)bones[i][3].y=before[i];
    }
};
// The actor pass has already supplied a stock pair in one skinned batch.
// Preserve the renderer, texture, material and all other submitted bones.
class BoneScope {
    std::vector<glm::mat4>& bones;
    glm::mat4 saved[2]{};
    bool changed[2]{};
    size_t slot(bool left) const {return paddleSlot(bones.size(),left);}
public:
    explicit BoneScope(std::vector<glm::mat4>& target):bones(target){}
    BoneScope(BoneScope const&)=delete;
    BoneScope& operator=(BoneScope const&)=delete;
    bool bind(glm::mat4 const& frame,glm::mat4 const (&pose)[2],bool const (&ready)[2]){
        if((bones.size()!=2 && bones.size()!=7 && bones.size()!=10) ||
           changed[0] || changed[1] || (!ready[0] && !ready[1]) || !finite(frame) ||
           std::abs(glm::determinant(frame)-1.f)>.005f)return false;
        auto local=glm::inverse(frame);
        glm::mat4 result[2];
        for(bool left:{false,true}){
            auto const& m=bones[slot(left)];
            if(!stockMatrix(left,m))return false;
            if(!ready[left])continue;
            result[left]=local*pose[left];
            float scale=std::abs(glm::determinant(glm::mat3(result[left])))*4096.f;
            if(!finite(result[left]) || !(scale>.05f && scale<12.f) ||
               glm::length(glm::vec3{result[left][3]})>4.f)return false;
        }
        for(bool left:{false,true})if(ready[left]){
            auto& target=bones[slot(left)];
            saved[left]=target;
            target=result[left];
            changed[left]=true;
        }
        return true;
    }
    ~BoneScope(){
        for(bool left:{false,true})if(changed[left] && slot(left)<bones.size())bones[slot(left)]=saved[left];
    }
};
} // namespace punchy::paddles
