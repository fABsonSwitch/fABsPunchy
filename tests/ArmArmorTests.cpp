#include "ArmArmor.h"
#include <cstdio>
#include <cstdlib>

namespace {
using namespace punchy;
using armor::Material;

void require(bool ok, char const* label) {
    if (!ok) {
        std::fprintf(stderr,"FAIL %s\n",label);
        std::exit(1);
    }
}

void checkFace(models::Quad const& face, float centreX) {
    auto const& p=face[0];
    auto const& a=face[1];
    auto const& b=face[3];
    float ax=a.x-p.x, ay=a.y-p.y, az=a.z-p.z;
    float bx=b.x-p.x, by=b.y-p.y, bz=b.z-p.z;
    float facing=(p.x-centreX)*(ay*bz-az*by)+(p.y-4)*(az*bx-ax*bz)+p.z*(ax*by-ay*bx);
    require(facing>0,"outward winding");
    for (auto const& v : face) {
        require(std::abs(v.x-centreX)==3.f && std::abs(v.y-4.f)==7.f && std::abs(v.z)==3.f,
                "full-width inflated arm with correct shoulder pivot");
        require(v.u>=40.f/64 && v.u<=56.f/64 && v.v>=.5f && v.v<=1.f,"arm atlas");
    }
}

void checkLayer(char const* item, Material m, char const* texture) {
    require(armor::material(item)==m && armor::material(std::string("minecraft:")+item)==m,
            "both vanilla item name formats");
    for (bool slim : {false,true}) {
        auto const& right=armor::model(m,false,slim);
        auto const& left=armor::model(m,true,slim);
        for (bool mirrored : {false,true}) {
            auto const& parts=mirrored ? left : right;
            require(parts.size()==1 && &parts==&armor::model(m,mirrored,slim),"cached single layer");
            auto const& batch=parts.front();
            require(batch.texture==texture && batch.quads.size()==6,"base texture and six sleeve faces");
            require(batch.flags==(m==Material::Leather ? models::Batch::PotionTint : 0),"dyeable leather only");
            float centre=(slim ? 1.5f : 1.f)*(mirrored ? 1.f : -1.f);
            for (auto const& face : batch.quads) checkFace(face,centre);
        }
        for (unsigned face=0;face<6;++face) for (unsigned i=0;i<4;++i) {
            auto const& r=right.front().quads[face][i];
            auto const& l=left.front().quads[face][3-i];
            require(l.x==-r.x && l.y==r.y && l.z==r.z && l.u==r.u && l.v==r.v,
                    "left arm mirrors the textured face");
        }
    }
    if (m!=Material::Leather) require(armor::tint(m,0)==0xffffffu,"ignore dye on non-leather pieces");
}
} // namespace

int main() {
    checkLayer("leather_chestplate",Material::Leather,"textures/models/armor/leather_1");
    checkLayer("chainmail_chestplate",Material::Chainmail,"textures/models/armor/chain_1");
    checkLayer("copper_chestplate",Material::Copper,"textures/models/armor/copper_1");
    checkLayer("iron_chestplate",Material::Iron,"textures/models/armor/iron_1");
    checkLayer("golden_chestplate",Material::Golden,"textures/models/armor/gold_1");
    checkLayer("diamond_chestplate",Material::Diamond,"textures/models/armor/diamond_1");
    checkLayer("netherite_chestplate",Material::Netherite,"textures/models/armor/netherite_1");
    std::puts("PASS seven chestplates, both arms, classic and slim, texture, winding and cache");
    for (auto id : {"","minecraft:elytra","iron_helmet","diamond_boots","minecraft:diamond_leggings",
                    "my_pack:diamond_chestplate","netherite_chestplate_fake","chestplate"})
        require(armor::material(id)==Material::None,"ignore unsupported equipment");
    require(armor::model(Material::None,false,false).empty() &&
            armor::model(static_cast<Material>(255),true,true).empty(),"no placeholder geometry");
    require(armor::tint(Material::Leather)==0xa06540u && armor::tint(Material::Leather,0)==0 &&
            armor::tint(Material::Leather,0x80123456u)==0x123456u,"default, black and explicit leather dye");
    std::puts("PASS absent equipment, other namespaces, armour slots and leather colours");
}
