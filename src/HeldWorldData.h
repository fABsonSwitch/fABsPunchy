#pragma once
#include <array>
#include <string_view>
#include <glm/glm.hpp>

namespace punchy::held {
enum class Kind { Chest, Piston, Boat, Minecart, Table };
enum class Cargo { None, Chest, Tnt, Hopper, Command };
struct Entry {
    std::string_view id;
    Kind kind;
    std::string_view texture;
    Cargo cargo;
    bool raft() const { return id.ends_with("_raft"); }
};
// One native texture serves ordinary and cargo boats. Cargo has its own pivot and lid.
inline constexpr Entry entries[]{
    {"chest", Kind::Chest, "textures/entity/chest/normal", Cargo::None},
    {"trapped_chest", Kind::Chest, "textures/entity/chest/trapped", Cargo::None},
    {"ender_chest", Kind::Chest, "textures/entity/chest/ender", Cargo::None},
    {"copper_chest", Kind::Chest, "textures/entity/chest/copper_default", Cargo::None},
    {"exposed_copper_chest", Kind::Chest, "textures/entity/chest/copper_exposed", Cargo::None},
    {"weathered_copper_chest", Kind::Chest, "textures/entity/chest/copper_weathered", Cargo::None},
    {"oxidized_copper_chest", Kind::Chest, "textures/entity/chest/copper_oxidized", Cargo::None},
    {"waxed_copper_chest", Kind::Chest, "textures/entity/chest/copper_default", Cargo::None},
    {"waxed_exposed_copper_chest", Kind::Chest, "textures/entity/chest/copper_exposed", Cargo::None},
    {"waxed_weathered_copper_chest", Kind::Chest, "textures/entity/chest/copper_weathered", Cargo::None},
    {"waxed_oxidized_copper_chest", Kind::Chest, "textures/entity/chest/copper_oxidized", Cargo::None},
    {"piston", Kind::Piston, "textures/blocks/piston_top_normal", Cargo::None},
    {"sticky_piston", Kind::Piston, "textures/blocks/piston_top_sticky", Cargo::None},
    {"enchanting_table", Kind::Table, "textures/blocks/enchanting_table_top", Cargo::None},
    {"oak_boat", Kind::Boat, "textures/entity/boat/boat_oak", Cargo::None},
    {"oak_chest_boat", Kind::Boat, "textures/entity/boat/boat_oak", Cargo::Chest},
    {"dark_oak_boat", Kind::Boat, "textures/entity/boat/boat_darkoak", Cargo::None},
    {"dark_oak_chest_boat", Kind::Boat, "textures/entity/boat/boat_darkoak", Cargo::Chest},
    {"birch_boat", Kind::Boat, "textures/entity/boat/boat_birch", Cargo::None},
    {"birch_chest_boat", Kind::Boat, "textures/entity/boat/boat_birch", Cargo::Chest},
    {"jungle_boat", Kind::Boat, "textures/entity/boat/boat_jungle", Cargo::None},
    {"jungle_chest_boat", Kind::Boat, "textures/entity/boat/boat_jungle", Cargo::Chest},
    {"acacia_boat", Kind::Boat, "textures/entity/boat/boat_acacia", Cargo::None},
    {"acacia_chest_boat", Kind::Boat, "textures/entity/boat/boat_acacia", Cargo::Chest},
    {"spruce_boat", Kind::Boat, "textures/entity/boat/boat_spruce", Cargo::None},
    {"spruce_chest_boat", Kind::Boat, "textures/entity/boat/boat_spruce", Cargo::Chest},
    {"mangrove_boat", Kind::Boat, "textures/entity/boat/mangrove_boat", Cargo::None},
    {"mangrove_chest_boat", Kind::Boat, "textures/entity/boat/mangrove_boat", Cargo::Chest},
    {"cherry_boat", Kind::Boat, "textures/entity/boat/cherry_boat", Cargo::None},
    {"cherry_chest_boat", Kind::Boat, "textures/entity/boat/cherry_boat", Cargo::Chest},
    {"pale_oak_boat", Kind::Boat, "textures/entity/boat/pale_oak_boat", Cargo::None},
    {"pale_oak_chest_boat", Kind::Boat, "textures/entity/boat/pale_oak_boat", Cargo::Chest},
    {"poplar_boat", Kind::Boat, "textures/entity/boat/poplar_boat", Cargo::None},
    {"poplar_chest_boat", Kind::Boat, "textures/entity/boat/poplar_boat", Cargo::Chest},
    {"bamboo_raft", Kind::Boat, "textures/entity/boat/bamboo_raft", Cargo::None},
    {"bamboo_chest_raft", Kind::Boat, "textures/entity/boat/bamboo_raft", Cargo::Chest},
    {"minecart", Kind::Minecart, "textures/entity/minecart", Cargo::None},
    {"chest_minecart", Kind::Minecart, "textures/entity/minecart", Cargo::Chest},
    {"tnt_minecart", Kind::Minecart, "textures/entity/minecart", Cargo::Tnt},
    {"hopper_minecart", Kind::Minecart, "textures/entity/minecart", Cargo::Hopper},
    {"command_block_minecart", Kind::Minecart, "textures/entity/minecart", Cargo::Command},
};
struct Profile {
    float scale;
    glm::vec3 offset, rotation, pivot;
};
// Punchy 3.2d profiles are asymmetric. In particular the offhand chest and cart
// have independent origins, and cannot be derived by mirroring the main hand.
inline constexpr Profile tuning[][2]{
    { // Chest
        {0.32000065f, {-0.35999992f,0.109999985f,-0.46999982f}, {0.0f,136.0f,0.0f}, {0.0f,0.0f,0.0f}},
        {0.32000065f, {-0.61f,0.09999999f,-0.4299999f}, {0.0f,-136.0f,0.0f}, {0.0f,0.0f,0.0f}},
    },
    { // Piston
        {0.5700004f, {0.0f,0.0f,0.0f}, {5.0f,18.0f,12.0f}, {-0.09999999f,0.33999994f,-0.24000002f}},
        {0.5700004f, {-0.0f,0.0f,0.0f}, {5.0f,-18.0f,-12.0f}, {0.09999999f,0.33999994f,-0.24000002f}},
    },
    { // Boat
        {0.43000054f, {0.0f,0.0f,0.0f}, {0.0f,-415.0f,0.0f}, {0.0f,0.03f,0.0f}},
        {0.43000054f, {-0.0f,0.0f,0.0f}, {0.0f,415.0f,-0.0f}, {-0.0f,0.03f,0.0f}},
    },
    { // Minecart
        {0.4900005f, {0.0f,0.02f,0.0f}, {0.0f,30.0f,0.0f}, {0.0f,0.0f,0.0f}},
        {0.4900005f, {-0.0f,0.03f,0.16f}, {0.0f,153.0f,-0.0f}, {-0.0f,0.0f,0.0f}},
    },
    { // Table
        {0.5600004f, {-0.14000072f,0.3199999f,0.38999993f}, {-124.0f,-45.0f,-151.0f}, {-0.049999982f,0.020000193f,-0.030000014f}},
        {0.5600004f, {0.14000072f,0.3199999f,0.38999993f}, {-124.0f,45.0f,151.0f}, {0.049999982f,0.020000193f,-0.030000014f}},
    },
};
inline constexpr Profile boatCargo{0.9499998f, {0.04f,-0.21000001f,-0.5099998f}, {0.0f,-92.0f,0.0f}, {0.0f,0.0f,0.0f}};
inline constexpr Profile raftCargo{0.9499998f, {0.04f,0.12f,-0.5099998f}, {0.0f,-90.0f,0.0f}, {0.0f,0.0f,0.0f}};
inline constexpr Profile minecartCargo{0.8299999f, {0.40999988f,0.3799999f,-0.40999988f}, {0.0f,-90.0f,0.0f}, {0.0f,0.0f,0.0f}};
} // namespace punchy::held
