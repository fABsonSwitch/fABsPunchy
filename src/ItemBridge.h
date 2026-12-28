#pragma once
#include "../include/fABsPunchy/ItemApi.h"
#include "Motion.h"
#include <glm/gtc/matrix_transform.hpp>
#include <memory>
#include <string>

namespace punchy::items {
struct Binding {
    std::string provider, id;
    Grip grip;
    glm::mat4 transform;
};
using Handle = std::shared_ptr<Binding const>;
Handle lookup(std::string_view id);

// The pass holds the binding alive through the draw, even during a reload.
class Draw {
public:
    Draw(Binding const& binding, uint32_t subclient, uint64_t actor, int32_t tick,
         bool inspecting, glm::mat4 const& socket, glm::mat4 const& model);
    ~Draw();
    Draw(Draw const&) = delete;
    Draw& operator=(Draw const&) = delete;
    Binding const& binding;
    PunchyItemPoseV1 pose{};
private:
    Draw const* previous;
};
} // namespace punchy::items
