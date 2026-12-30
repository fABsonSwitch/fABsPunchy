#include "ItemBridge.h"
#include "ProviderControls.h"
#include <glm/gtc/type_ptr.hpp>
#include <map>
#include <mutex>
#include <shared_mutex>

namespace punchy::items {
namespace {
std::shared_mutex guard;
std::map<std::string, Handle, std::less<>> bindings;
thread_local Draw const* active{};

bool name(std::string_view s, bool path = false) {
    return !s.empty() && std::all_of(s.begin(), s.end(), [path](char c) {
        return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ||
               c == '_' || c == '-' || c == '.' || (path && c == '/');
    });
}
}

Handle lookup(std::string_view id) {
    std::shared_lock lock(guard);
    auto it = bindings.find(id);
    // A disabled provider keeps its registration and can resume without
    // a DLL reload. An existing render pass keeps its original snapshot.
    return it == bindings.end() || !providers::enabled(it->second->provider) ? nullptr : it->second;
}

Draw::Draw(Binding const& b, uint32_t slot, uint64_t actor, int32_t tick,
           bool inspecting, glm::mat4 const& socket, glm::mat4 const& model)
    : binding(b), previous(active) {
    pose.size = sizeof(pose);
    pose.subclient = slot;
    pose.actor = actor;
    pose.tick = tick;
    pose.inspecting = inspecting;
    std::copy_n(glm::value_ptr(socket),16,pose.socket);
    std::copy_n(glm::value_ptr(model),16,pose.model);
    active = this;
}
Draw::~Draw() { active = previous; }

extern "C" __declspec(dllexport) int32_t Punchy_RegisterGripV1(
    char const* provider, char const* item, PunchyGripV1 const* spec) noexcept try {
    if (!provider || !item || !spec || spec->size != sizeof(*spec) ||
        spec->style > PunchyItemShovel || !(spec->scale >= .01f && spec->scale <= 16.f)) return 0;
    std::string_view owner(provider), id(item);
    auto split = id.find(':');
    if (owner.size() > 128 || !name(owner,true) || owner.starts_with("punchy/") ||
        owner.front()=='/' || owner.back()=='/' || owner.find("//")!=owner.npos ||
        id.size() > 256 || split == id.npos ||
        !name(id.substr(0,split)) || !name(id.substr(split+1),true)) return 0;
    auto grip = gripFor(id);
    // Special native interactions and reserved Epic Fight items stay with their owner.
    if (grip == Grip::Fist || (grip == Grip::Reserved &&
        (id.starts_with("minecraft:") || id.starts_with("epicfight:")))) return 0;
    if (grip == Grip::Reserved) grip = Grip::General;
    constexpr Grip styles[]{Grip::General,Grip::General,Grip::Blade,Grip::Hammer,Grip::Pick,Grip::Shovel};
    if (spec->style) grip = styles[spec->style];
    for (float x : spec->offset) if (!(std::abs(x) <= 128.f)) return 0;
    for (float a : spec->degrees) if (!(std::abs(a) <= 360.f)) return 0;
    auto m = glm::translate(glm::mat4(1),glm::make_vec3(spec->offset)/16.f);
    for (int i=2; i>=0; --i)
        m = glm::rotate(m,glm::radians(spec->degrees[i]),glm::mat3(1)[i]);
    auto entry = std::make_shared<Binding>(Binding{provider,item,grip,glm::scale(m,glm::vec3(spec->scale))});
    std::unique_lock lock(guard);
    auto it = bindings.find(id);
    if (it != bindings.end() && it->second->provider != owner) return 0;
    bindings.insert_or_assign(entry->id,entry);
    lock.unlock();
    providers::announce(entry->provider);
    return 1;
} catch (...) { return 0; }

extern "C" __declspec(dllexport) uint32_t Punchy_RemoveGripsV1(char const* provider) noexcept try {
    if (!provider) return 0;
    std::unique_lock lock(guard);
    return uint32_t(std::erase_if(bindings,[&](auto const& p){ return p.second->provider == provider; }));
} catch (...) { return 0; }

extern "C" __declspec(dllexport) int32_t Punchy_ItemPoseV1(
    char const* provider, char const* item, PunchyItemPoseV1* out) noexcept {
    if (!active || !provider || !item || !out || out->size != sizeof(*out) ||
        active->binding.provider != provider || active->binding.id != item) return 0;
    *out = active->pose;
    return 1;
}
} // namespace punchy::items
