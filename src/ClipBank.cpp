#include "ClipBank.h"
#include <nlohmann/json.hpp>
#include <charconv>
#include <fstream>
#include <stdexcept>

namespace punchy::clips {
namespace {
using Json = nlohmann::json;
void require(bool ok) {
    if (!ok) throw std::runtime_error("Malformed first-person animation cache");
}
Json load(std::filesystem::path const& file) {
    require(std::filesystem::file_size(file) <= (32u << 20));
    std::ifstream stream(file, std::ios::binary);
    return Json::parse(stream);
}
glm::vec3 vectorOf(Json const& value) {
    require(value.is_array() && value.size() == 3);
    glm::vec3 result{value.at(0).get<float>(), value.at(1).get<float>(), value.at(2).get<float>()};
    require(curve::detail::finite(result) && glm::all(glm::lessThanEqual(glm::abs(result), glm::vec3{1.e10f})));
    return result;
}
curve::Mode interpolation(std::string const& name) {
    if (name == "linear") return curve::Mode::Linear;
    if (name == "catmullrom") return curve::Mode::CatmullRom;
    if (name == "easeInOutSine") return curve::Mode::InOutSine;
    if (name == "easeOutBack") return curve::Mode::OutBack;
    throw std::runtime_error("Unknown animation interpolation");
}
std::vector<curve::Key> channel(Json const& value, bool scale) {
    std::vector<curve::Key> result;
    if (value.is_array() || (scale && value.is_number())) {
        auto v = value.is_number() ? glm::vec3(value.get<float>()) : vectorOf(value);
        result.push_back({0.f, v, v});
    } else {
        require(value.is_object() && !value.empty() && value.size() <= 65536);
        result.reserve(value.size());
        for (auto const& [stamp, data] : value.items()) {
            curve::Key key;
            auto end = stamp.data() + stamp.size();
            auto parsed = std::from_chars(stamp.data(), end, key.time);
            require(parsed.ec == std::errc{} && parsed.ptr == end && key.time >= 0.f);
            if (data.is_object()) {
                key.post = vectorOf(data.at("post"));
                key.pre = data.contains("pre") ? vectorOf(data.at("pre")) : key.post;
                key.mode = interpolation(data.value("lerp_mode", data.value("easing", "linear")));
            } else key.pre = key.post = vectorOf(data);
            result.push_back(key);
        }
        std::sort(result.begin(), result.end(), [](auto& a, auto& b){ return a.time < b.time; });
    }
    require(curve::valid(result));
    return result;
}
constexpr char const* names[Count] = {"camera", "right_arm", "left_arm", "itemgrip_right", "itemgrip_left"};
} // namespace

Bank Bank::read(std::filesystem::path const& root) {
    Bank result;
    auto idx = load(root / "index.json");
    auto data = load(root / "animations" / "player.animation.json");
    require(idx.at("schema") == 1 && idx.at("group") == "first" && data.at("format_version") == "1.8.0");
    auto& animations = data.at("animations");
    auto& skeleton = idx.at("skeleton");
    auto bone = [&](std::string const& name) -> Json const& {
        for (auto const& node : skeleton) if (node.at("name") == name) return node;
        throw std::runtime_error("Missing joint " + name);
    };
    result.rig.camera = vectorOf(bone("camera").at("pivot"));
    for (unsigned i = 0; i < 2; ++i) {
        std::string side = i ? "left" : "right";
        auto& dst = result.rig.sides[i];
        auto& arm = bone(side + "_arm");
        auto& item = bone("item_" + side);
        auto& grip = bone("itemgrip_" + side);
        require(arm.at("parent") == "body" && item.at("parent") == side + "_arm" &&
                grip.at("parent") == "item_" + side && grip.at("pivot") == item.at("pivot"));
        dst.shoulder = vectorOf(arm.at("pivot"));
        dst.wrist = vectorOf(grip.at("pivot"));
        dst.rest = vectorOf(arm.at("rotation"));
    }
    for (auto const& [id, meta] : idx.at("clips").items()) {
        auto const eventsOnly = meta.contains("events_only");
        auto const& source = eventsOnly ? meta.at("events_only") : animations.at(id);
        auto const nameKey = meta.at("name").get<std::string>();
        Clip clip;
        clip.length = source.at("animation_length").get<float>();
        clip.speed = meta.at("initial_speed").get<float>();
        clip.loop = source.contains("loop") && source.at("loop") == true;
        clip.holdLast = source.contains("loop") && source.at("loop") == "hold_on_last_frame";
        clip.v2 = meta.at("v2").get<bool>();
        // PoseHandler.quatFromEulerBase picks its default order by clip name.
        clip.legacyXYZ = !clip.v2 && (nameKey.find("mace") != std::string::npos ||
            nameKey.find("trident") != std::string::npos || nameKey.find("crossbow") != std::string::npos);
        clip.potionSource = meta.contains("source") &&
            meta.at("source") == "assets/minecraft/punchy/animations/potion.animation.json";
        require(clip.length > 0 && clip.length <= 3600 && clip.speed > 0 && clip.speed <= 100);
        for (auto kind : {Cue::Timeline, Cue::Sound}) {
            const char* field = kind == Cue::Timeline ? "timeline" : "sound_effects";
            if (!meta.contains(field)) continue;
            require(meta.at(field).is_object());
            for (auto const& [stamp, value] : meta.at(field).items()) {
                float time{};
                auto end = stamp.data() + stamp.size();
                auto parsed = std::from_chars(stamp.data(), end, time);
                require(parsed.ec == std::errc{} && parsed.ptr == end && time >= 0 && time <= clip.length);
                if (kind == Cue::Timeline && value.is_array()) {
                    for (auto const& command : value)
                        clip.cues.push_back({time, kind, command.get<std::string>()});
                } else {
                    auto const& text = kind == Cue::Timeline ? value : value.at("effect");
                    clip.cues.push_back({time, kind, text.get<std::string>()});
                }
            }
        }
        std::stable_sort(clip.cues.begin(), clip.cues.end(), [](auto& a, auto& b){ return a.time < b.time; });
        if (eventsOnly) {
            require(!animations.contains(id) && !clip.cues.empty());
            clip.renderable = false;
            require(result.eventsOnly.emplace(nameKey, std::move(clip)).second);
            continue;
        }
        auto& bones = source.at("bones");
        for (auto const& [name, tracks] : bones.items()) {
            auto it = std::find(std::begin(names), std::end(names), name);
            require(it != std::end(names));
            auto& target = clip.tracks[it - names];
            for (auto const& [kind, track] : tracks.items()) {
                require(kind == "position" || kind == "rotation" || kind == "scale");
                auto& destination = kind == "position" ? target.position : kind == "rotation" ? target.rotation : target.scale;
                auto eased = meta.contains("eased") && meta.at("eased").contains(name) &&
                             meta.at("eased").at(name).contains(kind);
                destination = channel(eased ? meta.at("eased").at(name).at(kind) : track, kind == "scale");
                for (auto const& key : destination) {
                    // The supplied pet clip hides its prop by moving it outside
                    // the view. Keep the original track for interpolation, but
                    // never send these extreme coordinates to the renderer.
                    if (nameKey == "hamster_pet" && it - names == LeftGrip && kind == "position" &&
                        (key.time == 11.0833f || key.time == 11.375f) &&
                        key.pre == glm::vec3{7777777777.02f, 0.f, .5f} && key.pre == key.post &&
                        key.mode == curve::Mode::Linear) {
                        clip.offscreenGrip = true;
                        continue;
                    }
                    float limit = kind == "scale" ? 64.f : kind == "position" ? 4096.f : 1.e6f;
                    if (glm::any(glm::greaterThan(glm::max(glm::abs(key.pre), glm::abs(key.post)), glm::vec3(limit))))
                        clip.renderable = false;
                }
                result.keys += destination.size();
                // PunchyAnimationLoader.readChannel accepts arrays and keyed objects only.
                // Count and validate scalar scale records, then use the identity fallback.
                // Explicit [0,0,0] vectors and animated zero scales still hide the item.
                if (kind == "scale" && track.is_number()) destination.clear();
            }
            if (clip.potionSource && !clip.v2) {
                // 3.2d reads one post vector per legacy key. Its keyframe builder
                // shares an explicit position spline with rotation at that time.
                for (auto* channel : {&target.position, &target.rotation, &target.scale})
                    for (auto& key : *channel) key.pre = key.post;
                for (auto const& pos : target.position) {
                    if (pos.mode != curve::Mode::CatmullRom) continue;
                    auto rot = std::lower_bound(target.rotation.begin(), target.rotation.end(), pos.time,
                        [](auto const& key, float t) { return key.time < t; });
                    if (rot != target.rotation.end() && rot->time == pos.time) rot->mode = pos.mode;
                }
            }
        }
        require(result.clips.emplace(nameKey, std::move(clip)).second);
    }
    require(!result.clips.empty() && result.clips.size() == animations.size() &&
            result.keys == idx.at("counts").at("keys").get<std::size_t>());
    return result;
}

float Clip::time(float elapsed) const noexcept {
    if (!(length > 0) || !std::isfinite(elapsed) || elapsed <= 0) return 0.f;
    double t = double(elapsed) * speed;
    return float(loop ? std::fmod(t, length) : std::min(t, double(length)));
}

glm::mat4 Channels::local(float t, glm::vec3 pivot, glm::vec3 rest) const {
    // A missing track with no bind rotation contributes the identity.
    if (position.empty() && rotation.empty() && scale.empty() && rest==glm::vec3{}) return glm::mat4{1};
    auto delta = curve::sampleValidated(position, t, glm::vec3{0});
    auto angles = glm::radians(rest + curve::sampleValidated(rotation, t, glm::vec3{0}));
    auto size = curve::sampleValidated(scale, t, glm::vec3{1});
    // Same pivot convention as the articulated Epic Fight exporter.
    auto m = glm::translate(glm::mat4{1}, pivot + delta);
    if (angles.z!=0.f) m = glm::rotate(m, -angles.z, {0,0,1});
    if (angles.y!=0.f) m = glm::rotate(m,  angles.y, {0,1,0});
    if (angles.x!=0.f) m = glm::rotate(m, -angles.x, {1,0,0});
    return glm::translate(glm::scale(m, size), -pivot);
}

Hand Bank::sample(Clip const& clip, float t, bool left) const {
    auto const& s = rig.sides[left];
    auto const& tracks = clip.tracks;
    auto camera = tracks[Camera].local(t, rig.camera);
    // Bind space depends only on the shoulder pivot and rest rotation.
    // Key by value so a changed pack or a new bank cannot reuse stale data.
    struct Bind { glm::vec3 pivot{}, rest{}; glm::mat4 inverse{1}; };
    static thread_local std::array<Bind, 2> last{};
    auto& bind = last[left];
    if (bind.pivot != s.shoulder || bind.rest != s.rest) {
        bind = {s.shoulder, s.rest, glm::inverse(Channels{}.local(0, s.shoulder, s.rest))};
    }
    auto arm = camera * tracks[left ? LeftArm : RightArm].local(t, s.shoulder, s.rest);
    auto const& inverseBind = bind.inverse;
    auto const& grip = tracks[left ? LeftGrip : RightGrip];
    if (left && clip.offscreenGrip) {
        auto p = curve::sampleValidated(grip.position, t, glm::vec3{0});
        if (glm::any(glm::greaterThan(glm::abs(p), glm::vec3(4096.f))))
            return {arm * inverseBind, arm * inverseBind, false};
    }
    auto item = arm * grip.local(t, s.wrist);
    return {arm * inverseBind, item * inverseBind};
}
} // namespace punchy::clips
