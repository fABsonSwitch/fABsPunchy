#pragma once
#include "AttachableMesh.h"

namespace punchy::attachable {
// Both Java rod states inherit item/handheld_rod. Bedrock's cast and
// uncast PNGs already face the same direction. Input uses centred model
// pixels, with inspection::socket(false) applied by the caller.
inline glm::mat4 rodDisplay() {
    constexpr glm::vec3 center{-.04f,-.14f,.11f};
    constexpr glm::vec3 pivot{0,.10999997f,-.04f};
    constexpr glm::vec3 offset=glm::vec3{-.04f,-.03f,-.02f}+glm::vec3{.01f,.019999985f,.06999999f};
    auto frame=glm::translate(glm::mat4{1},16.f*(pivot+center));
    frame=inspection::xyz(frame,{-56,0,0});
    frame=glm::translate(frame,16.f*(offset-center)+glm::vec3{0,4,2.5f});
    return glm::scale(inspection::xyz(frame,{0,90,55}),glm::vec3{.85f});
}

// Flat rods use FishingLineProjection.spriteTip. In generated meshes
// only side faces sample a single texel. Average their outermost corners
// in the original sprite's X+Y direction, before the Java hand display.
inline std::optional<glm::vec3> rodSpriteTip(models::Model const& model) {
    auto inverse=glm::inverse(rodDisplay());
    constexpr float epsilon=16.f*1.e-5f;
    float best{};
    glm::vec3 total{};
    unsigned count{};
    for (auto const& layer:model) for (auto const& quad:layer.quads) {
        if (!std::all_of(quad.begin(),quad.end(),[&](auto const& v) {
            return v.u==quad.front().u && v.v==quad.front().v;
        })) continue;
        for (auto const& v:quad) {
            auto local=inverse*glm::vec4{v.x,v.y,v.z,1};
            float score=local.x+local.y;
            if (!std::isfinite(score) || !std::isfinite(local.z)) continue;
            if (!count || score>best+epsilon) {
                total={v.x,v.y,v.z};
                count=1;
                best=score;
            } else if (std::abs(score-best)<=epsilon) {
                total+=glm::vec3{v.x,v.y,v.z};
                ++count;
            }
        }
    }
    if (!count) return {};
    return total/float(count);
}

// models/entity/spyglass.geo.json and attachables/spyglass.json.
// Only the vanilla two-piece telescope has the UV packing below.
inline bool stockSpyglass(std::string const& geometry,std::string const& definition) {
    using Json=nlohmann::json;
    if (geometry.empty() || definition.empty() || geometry.size()>65536 || definition.size()>65536)
        return false;
    try {
        auto geo=Json::parse(geometry,nullptr,false,true);
        auto item=Json::parse(definition,nullptr,false,true);
        if (geo.is_discarded() || item.is_discarded()) return false;
        auto const& all=geo.at("minecraft:geometry");
        if (!all.is_array() || all.size()!=1) return false;
        auto const& desc=all[0].at("description");
        auto const& bones=all[0].at("bones");
        if (desc.at("identifier")!="geometry.spyglass" || desc.at("texture_width")!=16 ||
            desc.at("texture_height")!=16 || !bones.is_array() || bones.size()!=1) return false;
        auto const& root=bones[0];
        if (root.size()!=4 || root.at("name")!="spyglass" || root.at("pivot")!=Json::array({0,0,0}) ||
            root.at("binding")!="q.item_slot_to_bone_name(q.main_hand_item_use_duration > 0.0f ? 'head' : 'main_hand')")
            return false;
        auto const& cubes=root.at("cubes");
        if (!cubes.is_array() || cubes.size()!=2 || cubes[0].size()!=3 || cubes[1].size()!=3 ||
            cubes[0].at("origin")!=Json::array({-11.1,-.1,-.1}) || cubes[0].at("size")!=Json::array({6.2,2.2,2.2}) ||
            cubes[0].at("uv")!=Json::array({0,0}) || cubes[1].at("origin")!=Json::array({-5,0,0}) ||
            cubes[1].at("size")!=Json::array({5,2,2}) || cubes[1].at("uv")!=Json::array({0,4})) return false;
        auto const& link=item.at("minecraft:attachable").at("description");
        auto const& scripts=link.at("scripts");
        auto const& run=scripts.at("animate");
        return link.size()==7 && link.at("identifier")=="minecraft:spyglass" &&
            link.at("materials").at("default")=="entity_alphatest" &&
            link.at("textures").at("default")=="textures/entity/spyglass" &&
            link.at("geometry").at("default")=="geometry.spyglass" &&
            link.at("animations").at("holding")=="animation.spyglass.holding" &&
            link.at("animations").at("scoping")=="animation.spyglass.scoping" &&
            scripts.size()==1 && run.is_array() && run.size()==2 &&
            run[0].at("holding")=="q.main_hand_item_use_duration <= 0.0f" &&
            run[1].at("scoping")=="q.main_hand_item_use_duration > 0.0f && !c.is_first_person" &&
            link.at("render_controllers")==Json::array({"controller.render.item_default"});
    } catch (Json::exception const&) { return false; }
}

// 26.4 resolves the idle hand to item/spyglass_in_hand. Use the native
// telescope texture. Each side strip runs from right to left, and both
// lens tiles are vertically reversed relative to Java's item/spyglass_model.
inline models::Model spyglassMesh() {
    models::Model result(1);
    auto& batch=result.front();
    batch.texture="textures/entity/spyglass";
    batch.quads.reserve(11);
    // Punchy's blank SPYGLASS_R profile plus the Java right-hand display.
    constexpr glm::vec3 center=16.f*glm::vec3{-.04f,-.03f,-.02f}+glm::vec3{0,-2,0};
    auto section=[&](float radius,float low,float high,bool lens) {
        // Corner bits select high X, Y, Z. Vertices use Java's face order.
        auto vertex=[&](unsigned bits,float u,float v) {
            return models::Vertex{center.x+((bits&4)?radius:-radius),center.y+((bits&2)?high:low),
                                  center.z+((bits&1)?radius:-radius),u/16.f,v/16.f};
        };
        auto strip=[&](unsigned a,unsigned b,unsigned c,unsigned d,float u,float v) {
            batch.quads.push_back({vertex(a,u,v),vertex(b,2,v),vertex(c,2,v+2),vertex(d,u,v+2)});
        };
        float u=lens?7.f:8.f,v=lens?4.f:0.f;
        strip(6,4,0,2,u,v);
        strip(7,5,4,6,u,v);
        strip(3,1,5,7,u,v);
        strip(2,0,1,3,u,v);
        if (lens) {
            batch.quads.push_back({vertex(2,7,8),vertex(3,7,6),vertex(7,9,6),vertex(6,9,8)});
        } else {
            strip(2,3,7,6,4,4);
            batch.quads.push_back({vertex(1,0,4),vertex(0,0,2),vertex(4,2,2),vertex(5,2,4)});
        }
    };
    section(1,.5f,5.5f,true);
    section(1.1f,-5.6f,.6f,false);
    return result;
}
} // namespace punchy::attachable
