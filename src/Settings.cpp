#include "Settings.h"
#include "ItemPattern.h"
#include "ProviderControls.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <nlohmann/json.hpp>
#ifndef PUNCHY_SETTINGS_TEST
#include "ll/api/mod/NativeMod.h"
#endif
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <mutex>
#include <span>
#include <stdexcept>

namespace punchy::settings {
// Punchy 3.2d Ids.counts treats a parent and its slash-delimited
// descendants as a family. The master switch affects built-in entries only.
bool Config::providerEnabled(std::string_view id) const noexcept {
    if (!builtInModSupport && id.starts_with("punchy/")) return false;
    for (auto const& off:apiDisabledIds) {
        if (id==off || (id.size()>off.size() && id[off.size()]=='/' && id.starts_with(off))) return false;
    }
    return true;
}
Config::Scope Config::exclusion(std::string_view id) const noexcept {
    for (auto const& rule : itemBlacklist) {
        if (!matchesItemPattern(rule, id)) continue;
        auto both = blacklistApplyDualHanded.find(rule);
        return both != blacklistApplyDualHanded.end() && both->second ? Scope::Both : Scope::Hand;
    }
    return Scope::None;
}
bool Config::blocked(std::string_view id) const noexcept {
    return exclusion(id) != Scope::None;
}
bool Config::blockedHand(std::string_view id, std::string_view other) const noexcept {
    return blocked(id) || exclusion(other) == Scope::Both;
}

namespace {
using Json = nlohmann::ordered_json;
using Text = char const*;
constexpr char mod[] = "fABsPunchy";
std::atomic<std::shared_ptr<Config const>> snapshot{std::make_shared<Config const>()};

void warn(Text message) noexcept {
#ifndef PUNCHY_SETTINGS_TEST
    try {
        if (auto self = ll::mod::NativeMod::current()) self->getLogger().warn("Punchy settings. {}", message);
    } catch (...) {}
#else
    OutputDebugStringA(message);
#endif
}

struct Toggle {
    Text id, label, tip;
    bool Config::* field;
    bool inverse{};
};
Toggle general[]{
    {"enableMod", "Enable Punchy!", "Enable first-person hand and item motion.", &Config::enableMod},
    {"showArms", "Show arms", "Show the hand with a supported held item.", &Config::showArms},
    {"enableSway", "Hand sway", "Allow gentle motion while idle.", &Config::enableSway},
    {"disableArmPhysics", "Arm physics", "Let arms lag and settle when you move.", &Config::disableArmPhysics, true},
    {"disableNativeItemPhysics", "Item physics", "Allow lanterns to swing and shields to react to hits.", &Config::disableNativeItemPhysics, true},
    {"interfaceSounds", "Hand editor sounds", "Play a click for buttons and when you finish changing a slider.",
     &Config::interfaceSounds},
    {"showEmptyOffhand", "Show empty offhand", "Show your free left hand alongside the main hand.", &Config::showEmptyOffhand},
    {"disableBoatMinecartRaftModels", "Held vehicles", "Show boats, rafts and minecarts with their cargo in first person.",
     &Config::disableBoatMinecartRaftModels, true},
    {"disableChestModels", "Held chests", "Open the lid of a held chest when you fall.", &Config::disableChestModels, true},
    {"disablePistonModels", "Held pistons", "Extend pistons while falling or standing on redstone components.",
     &Config::disablePistonModels, true},
    {"disableEnchantingTableModels", "Held enchanting tables", "Show the floating book and its moving pages.",
     &Config::disableEnchantingTableModels, true},
    {"disableResourcePackModelParts", "Resource pack model parts",
     "Use articulated models for supported 3D items. Turn this off to keep their static models.",
     &Config::disableResourcePackModelParts, true},
};
Toggle support{"builtInModSupport","Built-in mod support",
    "Let a compatible Epic Fight client share idle combat hands and use the combat camera preference.",
    &Config::builtInModSupport};
Toggle movement[]{
    {"disableNewKeyframeMoves", "Resource pack movement", "Use the pack's first-person sprint, jump and landing animations. Off uses built-in motion.",
     &Config::disableNewKeyframeMoves, true},
    {"enableCustomWalk", "Walking motion", "Use Punchy's walking animation.", &Config::enableCustomWalk},
    {"enableSprintArmSwing", "Sprint arm swing", "Swing the arms while sprinting.", &Config::enableSprintArmSwing},
    {"enableFallArmAnimation", "Falling", "Animate the arms while falling.", &Config::enableFallArmAnimation},
    {"enableClimbAnimation", "Climbing", "Animate the arms on ladders and vines.", &Config::enableClimbAnimation},
    {"enableSwimAnimation", "Swimming", "Animate the arms while swimming.", &Config::enableSwimAnimation},
    {"enableCrawlAnimation", "Crawling", "Animate the arms while crawling.", &Config::enableCrawlAnimation},
    {"enableElytraFlightAnimation", "Elytra flight", "Spread your arms while gliding with an elytra.", &Config::enableElytraFlightAnimation},
    {"enableCameraAnimations", "Camera animations", "Follow the first-person camera movement when mounting a horse.", &Config::enableCameraAnimations},
    {"disableBoatFirstPersonAnimations", "Rowing", "Animate your arms when steering a boat or raft.", &Config::disableBoatFirstPersonAnimations, true},
};
Toggle effects[]{
    {"enableFreezeShake", "Shivering", "Let your hands shake as you freeze.", &Config::enableFreezeShake},
    {"enableFreezeArmOverlay", "Frost", "Show frost on cold hands.", &Config::enableFreezeArmOverlay},
    {"enableMud", "Mud", "Show mud after digging in muddy blocks.", &Config::enableMud},
    {"enableBurn", "Heat", "Show a burn mark while holding a hot item.", &Config::enableBurn},
    {"renderArmorArmsFP", "Armour sleeves", "Show your chestplate on your arms in first person.", &Config::renderArmorArmsFP},
    {"enableParticles", "Item particles", "Show leaves, petals and droplets from items in first person.",
     &Config::enableParticles},
    {"enableModelPartsGlow", "Particle lighting", "Let held-item particles stay bright in dim light.",
     &Config::enableModelPartsGlow},
    {"enableBlurGlowAtDark", "Glow in the dark", "Show particles that packs mark for low light. Ordinary glows stay visible.",
     &Config::enableBlurGlowAtDark},
    {"disableEnhancedFireArmEffects", "Arm flames", "Show flames on your arms while you are on fire.",
     &Config::disableEnhancedFireArmEffects, true},
};
struct Slider {
    Text id, label, tip;
    float Config::* field;
    double low, high, step;
    Text format;
};
Slider sliders[]{
    {"animationSpeed", "Animation speed", "5.5 is normal. Changes visual speed only, leaving gameplay timing unchanged.", &Config::animationSpeed, .5, 7., .1, "%.1f"},
    {"sprintArmSwingIntensity", "Sprint swing intensity", "Zero or less disables the sprint swing.",
     &Config::sprintArmSwingIntensity, -1., 1., .01, "%.2f"},
    {"sprintArmSwingSpeed", "Sprint swing speed", "-1 stops the sprint cycle. Zero is the normal pace.",
     &Config::sprintArmSwingSpeed, -1., 1., .01, "%.2f"},
    {"inspectVolume", "Inspection volume", "Volume of sword and pickaxe inspection sounds. Set to zero to mute.",
     &Config::inspectVolume, 0., 1., .05, "%.2f"},
};

struct Keys {
    std::vector<int> codes{0};
    std::string choices{"Unbound\0", 8};
    void add(int key, std::string const& label) {
        codes.push_back(key);
        choices += label;
        choices += '\0';
    }
    Keys() {
        for (int k = 'A'; k <= 'Z'; ++k) {
            std::string label(1, char(k));
            if (k == 'G') label += " (may conflict)";
            if (k == 'K' || k == 'Y') label += " (Epic Fight)";
            if (k == 'L') label += " (Lamium)";
            if (k == 'M') label += " (maps)";
            if (k == 'U') label += " (Punchy! Moves)";
            add(k, label);
        }
        for (int i = 0; i < 10; ++i) add(VK_NUMPAD0 + i, "Numpad " + std::to_string(i));
        for (int i = 9; i <= 12; ++i) add(VK_F1 + i - 1, i==9?"F9 (Physics Pro)":"F" + std::to_string(i));
    }
    int64_t index(int code) const {
        auto it = std::find(codes.begin(), codes.end(), code);
        return it == codes.end() ? -1 : it - codes.begin();
    }
};
Keys const keys;
struct Binding {
    Text id, label;
    int Config::* field;
    std::size_t slot{};
    decltype(auto) key(auto& c) const { return field ? (c.*field) : (c.triggerKeys[slot]); }
};
std::vector<mix::Trigger> triggers;
std::vector<Binding> packBinds;
Binding binds[]{
    {"inspectKey", "Inspect weapon", &Config::inspectKey},
    {"inspectOldKey", "Sword inspection (classic)", &Config::inspectOldKey},
    {"inspectReworkKey", "Sword inspection (reworked)", &Config::inspectReworkKey},
    {"editorKey", "Hand Editor", &Config::editorKey},
};
constexpr int bindingVersion = 3;

constexpr uint32_t textLimit = 4096;
std::vector<std::string> parseIds(std::string_view text, Config::Dual* dual = nullptr) {
    std::vector<std::string> ids;
    if (dual) dual->clear();
    constexpr std::string_view separators = ", \t\n\r";
    while (!text.empty()) {
        auto first = text.find_first_not_of(separators);
        if (first == text.npos) break;
        text.remove_prefix(first);
        auto next = text.find_first_of(separators);
        std::string id(text.substr(0, next));
        bool both = id.starts_with('!');
        if (both) id.erase(0, 1);
        if (id.empty()) throw std::invalid_argument("Missing item pattern.");
        if (id.find(':') == id.npos && id.find_first_of("*?") == id.npos) id.insert(0, "minecraft:");
        auto colon = id.find(':');
        if (!colon || colon != id.rfind(':') ||
            id.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_:./-*?") != id.npos)
            throw std::invalid_argument("Invalid item pattern.");
        if (std::find(ids.begin(), ids.end(), id) == ids.end()) {
            if (dual && both) dual->emplace(id, true);
            ids.push_back(std::move(id));
        }
        if (next == text.npos) break;
        text.remove_prefix(next);
    }
    return ids;
}
std::string asText(Config const& c, bool compact = false) {
    std::string text;
    for (auto const& rule : c.itemBlacklist) {
        if (!text.empty()) text += compact ? "," : ", ";
        auto both = c.blacklistApplyDualHanded.find(rule);
        if (both != c.blacklistApplyDualHanded.end() && both->second) text += '!';
        std::string_view id = rule;
        // In Java JSON a bare name specifies a namespace. In the menu
        // preserve the original shortcut for vanilla item names.
        bool bare = id.find(':') == id.npos;
        if (compact && id.starts_with("minecraft:") && id.size() > 10 && id.find_first_of("*?") == id.npos)
            id.remove_prefix(10);
        text += id;
        if (bare && id.find_first_of("*?") == id.npos) text += ':';
    }
    if (!compact && text.size() >= textLimit) return asText(c, true);
    return text;
}

void updateEmptyHand(Config& c) {
    c.emptyHandVanilla=std::find(c.itemBlacklist.begin(),c.itemBlacklist.end(),"minecraft:air")!=c.itemBlacklist.end();
}
Config decode(Json const& data) {
    if (!data.is_object()) throw std::invalid_argument("Expected a JSON object.");
    Config c;
    c.autoPerspective = data.value("autoPerspective", false);
    c.items3D = data.value("items3D", true);
    // Java omits true and empty values, and also accepts explicit null.
    c.builtInModSupport=!data.contains("builtInModSupport") || data["builtInModSupport"]!=false;
    if (data.contains("apiDisabledIds") && data["apiDisabledIds"].is_array()) {
        for (auto const& value:data["apiDisabledIds"]) {
            if (!value.is_string()) continue;
            auto id=value.get<std::string>();
            constexpr std::string_view spaces=" \r\n\t\v\f";
            auto first=id.find_first_not_of(spaces);
            if (first==id.npos) continue;
            id=id.substr(first,id.find_last_not_of(spaces)+1-first);
            auto& ids=c.apiDisabledIds;
            if (std::find(ids.begin(),ids.end(),id)==ids.end()) ids.push_back(std::move(id));
        }
    }
    for (auto group : {std::span<Toggle>(general), std::span<Toggle>(movement), std::span<Toggle>(effects)})
        for (auto const& t : group) c.*t.field = data.value(t.id, c.*t.field);
    for (auto const& s : sliders) c.*s.field = float(std::clamp(data.value(s.id, double(c.*s.field)), s.low, s.high));
    for (auto const& b : binds) {
        if (!data.contains(b.id)) continue;
        auto const& raw = data.at(b.id);
        if (!raw.is_number_integer() || raw < 0 || raw > 255 || keys.index(raw.get<int>()) < 0)
            throw std::invalid_argument("Unsupported shortcut.");
        c.*b.field = raw.get<int>();
    }
    // Only unversioned previews used G/J as the default pair.
    // Do not claim a shortcut already assigned to another action.
    int const replacement = Config{}.inspectKey;
    if (!data.contains("inspectionBindingsVersion") && c.inspectKey == 'G' && c.inspectOldKey == 'J' &&
        c.editorKey != replacement && c.inspectReworkKey != replacement)
        c.inspectKey = replacement;
    // Hand-edited files may duplicate a key. Keep its first assignment.
    if (c.inspectKey == c.inspectOldKey) c.inspectOldKey = 0;
    if (c.inspectReworkKey == c.inspectKey || c.inspectReworkKey == c.inspectOldKey) c.inspectReworkKey = 0;
    if (c.editorKey == c.inspectKey || c.editorKey == c.inspectOldKey || c.editorKey == c.inspectReworkKey) c.editorKey = 0;
    if (data.contains("triggerKeys") && data.at("triggerKeys").is_object()) {
        auto const& saved=data.at("triggerKeys");
        for (auto const& b:packBinds) {
            auto i=saved.find(b.id);
            if (i==saved.end() || !i->is_number_integer() || *i<=0 || *i>255) continue;
            int code=i->get<int>();
            if (keys.index(code)<0 || std::any_of(std::begin(binds),std::end(binds),
                [&](auto const& stock){return stock.key(c)==code;}) ||
                std::find(c.triggerKeys.begin(),c.triggerKeys.end(),code)!=c.triggerKeys.end()) continue;
            b.key(c)=code;
        }
    }
    if (data.contains("itemBlacklist")) data.at("itemBlacklist").get_to(c.itemBlacklist);
    updateEmptyHand(c);
    if (data.contains("blacklistApplyDualHanded")) data.at("blacklistApplyDualHanded").get_to(c.blacklistApplyDualHanded);
    auto& m=c.animationMix;
    auto packs=[&](Text key,auto& dst) {
        if (!data.contains(key) || !data.at(key).is_object()) return;
        for (auto const& [id,entry]:data.at(key).items()) {
            if (!entry.is_string()) continue;
            auto source=mix::option(entry.get<std::string>());
            if (source!=mix::inherit) dst[mix::clean(id)]=std::move(source);
        }
    };
    packs("animationPackSelections",m.animationPackSelections);
    packs("animationPackTypeSelections",m.animationPackTypeSelections);
    if (data.contains("mixSpecificForceOverride") && data.at("mixSpecificForceOverride").is_object())
        for (auto const& [id,flag]:data.at("mixSpecificForceOverride").items())
            if (flag==true) m.mixSpecificForceOverride[mix::clean(id)]=true;
    return c;
}
void encode(Json& data, Config const& c) {
    for (auto group : {std::span<Toggle>(general), std::span<Toggle>(movement), std::span<Toggle>(effects)})
        for (auto const& t : group) data[t.id] = c.*t.field;
    for (auto const& s : sliders) data[s.id] = std::round(double(c.*s.field) * 10000.) / 10000.;
    for (auto const& b : binds) data[b.id] = c.*b.field;
    if (!packBinds.empty()) {
        auto& saved=data["triggerKeys"];
        if (!saved.is_object()) saved=Json::object();
        for (auto const& b:packBinds) saved[b.id]=b.key(c);
    }
    if (!data.contains("inspectionBindingsVersion") || data.at("inspectionBindingsVersion") < bindingVersion)
        data["inspectionBindingsVersion"] = bindingVersion;
    data["autoPerspective"] = c.autoPerspective;
    data["items3D"] = c.items3D;
    if (c.builtInModSupport) data.erase("builtInModSupport");
    else data["builtInModSupport"]=false;
    if (c.apiDisabledIds.empty()) data.erase("apiDisabledIds");
    else data["apiDisabledIds"]=c.apiDisabledIds;
    data["itemBlacklist"] = c.itemBlacklist;
    data["blacklistApplyDualHanded"] = c.blacklistApplyDualHanded;
    auto saveMix=[&](Text key,auto const& values) {
        if (!values.empty() || data.contains(key)) data[key]=values;
    };
    saveMix("animationPackSelections",c.animationMix.animationPackSelections);
    saveMix("animationPackTypeSelections",c.animationMix.animationPackTypeSelections);
    saveMix("mixSpecificForceOverride",c.animationMix.mixSpecificForceOverride);
}

// Only menu changes and file I/O use this mutex. The render and swing
// hooks read a shared immutable snapshot and never hold an I/O lock.
std::mutex editor;
std::filesystem::path path;
Json document;
std::string draft;
bool dirty{}, writable{};

bool saveLocked() {
    if (!dirty || !writable) return true;
    encode(document, *read());
    auto temp = path;
    temp += L".tmp";
    std::filesystem::create_directories(path.parent_path());
    std::ofstream output(temp, std::ios::binary | std::ios::trunc);
    output << document.dump(2) << '\n';
    output.close();
    if (!output || !MoveFileExW(temp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
        return false;
    dirty = false;
    return true;
}
void save(void*) noexcept {
    try {
        std::lock_guard lock(editor);
        if (saveLocked()) return;
    } catch (...) {}
    warn("Could not save punchy_config.json. The previous file was kept.");
}

template<class Change>
void edit(Change change) noexcept {
    try {
        std::lock_guard lock(editor);
        auto next = std::make_shared<Config>(*read());
        change(*next);
        snapshot.store(std::move(next));
        dirty = true;
    } catch (...) { warn("Setting ignored. Check the value and try again."); }
}
int getToggle(void* p) {
    auto& t = *static_cast<Toggle*>(p);
    return (*read()).*t.field != t.inverse;
}
void setToggle(void* p, int value) {
    auto& t = *static_cast<Toggle*>(p);
    edit([&](Config& c) { c.*t.field = bool(value) != t.inverse; });
}
double getNumber(void* p) { return (*read()).*static_cast<Slider*>(p)->field; }
void setNumber(void* p, double value) {
    auto& s = *static_cast<Slider*>(p);
    if (std::isfinite(value)) edit([&](Config& c) { c.*s.field = float(std::clamp(value, s.low, s.high)); });
}
double getModels(void*) { return read()->items3D ? 1. : 0.; }
void setModels(void*, double value) {
    if (std::isfinite(value)) edit([=](Config& c) { c.items3D = value >= .5; });
}
int64_t getCamera(void*) { return read()->autoPerspective ? 1 : 0; }
void setCamera(void*, int64_t index) {
    if (index == 0 || index == 1) edit([=](Config& c) { c.autoPerspective = index == 1; });
}
int64_t getKey(void* p) { return keys.index(static_cast<Binding*>(p)->key(*read())); }
void setKey(void* p, int64_t index) {
    if (index < 0 || size_t(index) >= keys.codes.size()) return;
    auto& selected=*static_cast<Binding*>(p);
    edit([&](Config& c) {
        auto key = keys.codes[size_t(index)];
        auto swap=[&](Binding const& b) {
            if (key && &b!=&selected && b.key(c)==key) b.key(c)=selected.key(c);
        };
        for (auto const& b:binds) swap(b);
        for (auto const& b:packBinds) swap(b);
        selected.key(c)=key;
    });
}
void getItems(void*, char* out, uint32_t capacity) {
    if (!out || !capacity) return;
    std::lock_guard lock(editor);
    out[draft.copy(out, capacity - 1)] = '\0';
}
void setItems(void*, Text value) {
    if (!value || std::string_view(value).size() >= textLimit) return;
    edit([&](Config& c) {
        if (draft.size() >= textLimit) throw std::invalid_argument("Edit the full list in punchy_config.json.");
        c.itemBlacklist = parseIds(value, &c.blacklistApplyDualHanded);
        updateEmptyHand(c);
        draft = value;
    });
}
void reset(void*) { edit([](Config& c) { c = {}; draft.clear(); }); }

// ModMenuBE C ABI, version 1 prefix. Only the controls used by Punchy
// are required. Newer tables can add entries after unregister.
struct Api {
    using Action = void(*)(void*);
    template<class T> using Getter = T(*)(void*);
    template<class T> using Setter = void(*)(void*, T);
    uint32_t version, size;
    int (*beginScreen)(Text, Text);
    int (*addCategory)(Text, Text, Text);
    int (*addHeader)(Text, Text);
    int (*addBool)(Text, Text, Text, Text, Getter<int>, Setter<int>, void*);
    int (*addInt)(Text, Text, Text, Text, int64_t, int64_t, Getter<int64_t>, Setter<int64_t>, void*);
    int (*addFloat)(Text, Text, Text, Text, double, double, double, Text, Getter<double>, Setter<double>, void*);
    int (*addString)(Text, Text, Text, Text, uint32_t, decltype(&getItems), Setter<Text>, void*);
    int (*addEnum)(Text, Text, Text, Text, Text, Getter<int64_t>, Setter<int64_t>, void*);
    int (*addButton)(Text, Text, Text, Text, Action, void*);
    int (*setOnSave)(Text, Action, void*);
    int (*setExternalScreen)(Text, Action, void*);
    int (*setMetadata)(Text, Text);
    int (*unregister)(Text);
};
bool registered{};
struct Menu {
    HMODULE dll{};
    Api const* lookup() {
        if (!GetModuleHandleExW(0, L"ModMenuBE.dll", &dll)) return nullptr;
        using Query = Api const*(*)(uint32_t);
        auto query = reinterpret_cast<Query>(GetProcAddress(dll, "ModMenu_GetApi"));
        auto api = query ? query(1) : nullptr;
        if (!api || !api->version || api->size < sizeof(Api) || !api->unregister) return nullptr;
        return api;
    }
    ~Menu() { if (dll) FreeLibrary(dll); }
};

int getProvider(void* p) {
    auto const& id=static_cast<providers::Row*>(p)->id;
    auto cfg=read();
    return std::find(cfg->apiDisabledIds.begin(),cfg->apiDisabledIds.end(),id)==cfg->apiDisabledIds.end();
}
void setProvider(void* p,int value) {
    auto const& id=static_cast<providers::Row*>(p)->id;
    edit([&](Config& c) {
        std::erase(c.apiDisabledIds,id);
        if (!value) c.apiDisabledIds.push_back(id);
    });
}
void addProvider(providers::Row& row) noexcept {
    // ModMenuBE copies strings and permits registration from any thread.
    // Keep the provider category last so integrations loaded later can join.
    try {
        Menu menu;
        auto api=menu.lookup();
        if (api && api->addBool && api->addBool(mod,row.option.c_str(),row.id.c_str(),
            "Allow this provider to set item grips. Disabling a parent also disables its subgroups.",
            getProvider,setProvider,&row)) return;
    } catch (...) {}
    warn("Could not add an item provider to the compatibility menu.");
}

std::vector<mix::Row> mixRows;
int64_t getMix(void* user) {
    auto const& row=*static_cast<mix::Row*>(user);
    auto snapshotNow=read();
    auto const& prefs=snapshotNow->animationMix;
    auto option=mix::Preferences::choice(row.mode==mix::Row::Pack?prefs.animationPackSelections:
                                        prefs.animationPackTypeSelections,row.key);
    auto i=std::find(row.options.begin(),row.options.end(),option);
    return i==row.options.end()?0:i-row.options.begin();
}
void setMix(void* user,int64_t index) {
    auto const& row=*static_cast<mix::Row*>(user);
    if (index<0 || std::size_t(index)>=row.options.size()) return;
    edit([&](Config& c) {
        auto& prefs=c.animationMix;
        auto const& id=row.options[std::size_t(index)];
        if (row.mode==mix::Row::Pack) prefs.setPack(row.key,id);
        else {
            auto parent=prefs.choice(prefs.animationPackSelections,row.slot);
            prefs.setAction(row.key,id,parent==mix::inherit?mix::Text(row.parent):parent);
        }
    });
}
int getMixForce(void* user) {
    return read()->animationMix.forced(static_cast<mix::Row*>(user)->key);
}
void setMixForce(void* user,int value) {
    edit([&](Config& c) {
        auto const& key=static_cast<mix::Row*>(user)->key;
        auto& flags=c.animationMix.mixSpecificForceOverride;
        if (value) flags[key]=true;
        else flags.erase(key);
    });
}
bool configure(Api const& api) {
    if (!api.beginScreen || !api.addCategory || !api.addBool || !api.addFloat || !api.addString ||
        !api.addEnum || !api.addButton || !api.setOnSave || !api.beginScreen(mod, "fABs Punchy!")) return false;
    registered = true;
    auto switches = [&](std::span<Toggle> group) {
        for (auto& t : group)
            if (!api.addBool(mod, t.id, t.label, t.tip, getToggle, setToggle, &t)) return false;
        return true;
    };
    auto slider = [&](Slider& s) {
        return api.addFloat(mod, s.id, s.label, s.tip, s.low, s.high, s.step, s.format, getNumber, setNumber, &s);
    };
    if (!api.addCategory(mod, "general", "General") || !switches(general) || !slider(sliders[0]) || !slider(sliders[3]) ||
        !api.addFloat(mod, "items3D", "3D Items", "0 = normal items, 1 = compatible 3D models. Hand motion stays on.",
                      0., 1., 1., "%.0f", getModels, setModels, nullptr) ||
        !api.addEnum(mod, "autoPerspective", "Combat camera",
                     "With a compatible Epic Fight client, switch to rear view for combat and return afterward.",
                     "Keep current view\0Third person in combat\0", getCamera, setCamera, nullptr) ||
        !api.addString(mod, "itemBlacklist", "Excluded items", "First match wins. Try minecraft:*_axe, mod: or !minecraft:stick for both hands.",
                       textLimit, getItems, setItems, nullptr) ||
        !api.addButton(mod, "reset", "Restore defaults", "Reset motion, exclusions and key bindings. Saved hand profiles are kept.", reset, nullptr) ||
        !api.addCategory(mod, "movement", "Movement") || !switches(movement) ||
        !slider(sliders[1]) || !slider(sliders[2]) ||
        !api.addCategory(mod, "arm_effects", "Arm effects") || !switches(effects) ||
        !api.addCategory(mod, "keys", "Shortcuts")) return false;
    for (auto& b : binds)
        if (!api.addEnum(mod, b.id, b.label, "Choose Unbound to disable. Reusing a key swaps the two bindings.",
                         keys.choices.c_str(), getKey, setKey, &b)) return false;
    for (auto& b:packBinds) {
        if (!api.addEnum(mod,triggers[b.slot].menu.c_str(),b.label,"Imported animation. Choose Unbound to disable. Reusing a key swaps the two bindings.",
                         keys.choices.c_str(),getKey,setKey,&b)) return false;
    }
    if (!mixRows.empty()) {
        if (!api.addCategory(mod,"animationMix","Mix animation packs")) return false;
        for (auto& r:mixRows) {
            if (r.mode==mix::Row::Force) {
                if (!api.addBool(mod,r.id.c_str(),r.label.c_str(),"Use this item's animation choices instead of its family.",
                                 getMixForce,setMixForce,&r)) return false;
            } else if (!api.addEnum(mod,r.id.c_str(),r.label.c_str(),
                r.mode==mix::Row::Pack?"Changing the pack clears this row's action overrides.":
                                       "Choose a pack for this action only.",
                r.values.c_str(),getMix,setMix,&r)) return false;
        }
    }
    if (!api.addCategory(mod,"compat","Compatibility") ||
        !api.addBool(mod,support.id,support.label,support.tip,getToggle,setToggle,&support) ||
        !api.setOnSave(mod,save,nullptr)) return false;
    providers::listen(addProvider);
    return true;
}

bool load(std::filesystem::path const& dir) {
    std::lock_guard lock(editor);
    dirty = writable = false;
    draft.clear();
    snapshot.store(std::make_shared<Config const>());
    path = dir / L"punchy_config.json";
    document = Json::object();
    if (std::filesystem::exists(path)) {
        std::ifstream input(path, std::ios::binary);
        if (!input) return false;
        document = Json::parse(input);
        auto c = decode(document);
        dirty = !document.contains("inspectionBindingsVersion") || document.at("inspectionBindingsVersion") < bindingVersion;
        for (auto const& b : binds)
            if (!document.contains(b.id) || document.at(b.id) != c.*b.field) dirty = true;
        draft = asText(c);
        snapshot.store(std::make_shared<Config const>(std::move(c)));
    } else dirty = true;
    writable = true;
    return saveLocked();
}
} // namespace

std::shared_ptr<Config const> read() noexcept { return snapshot.load(); }

bool start(std::filesystem::path const& dir,std::vector<mix::Row> rows,std::vector<mix::Trigger> controls) noexcept {
    if (registered) return true;
    providers::filter.store([](std::string_view id) noexcept { return read()->providerEnabled(id); });
    mixRows=std::move(rows);
    try {
        if (controls.size()>mix::MaxTriggers) return false;
        packBinds.clear();
        triggers=std::move(controls);
        for (auto const& t:triggers)
            packBinds.push_back({t.id.c_str(),t.title.c_str(),nullptr,packBinds.size()});
        if (!load(dir)) {
            warn("Cannot access punchy_config.json. Check the config directory.");
            return false;
        }
    } catch (...) {
        warn("Could not load punchy_config.json. Using defaults and leaving the original untouched.");
        return false;
    }
    try {
        Menu menu;
        if (auto api = menu.lookup()) {
            if (configure(*api)) return true;
            if (registered && api->unregister(mod)) registered = false;
            warn("ModMenuBE registration failed. File settings remain active.");
            return false;
        }
        return true;
    } catch (...) {
        warn("ModMenuBE unavailable. File settings remain active.");
        return false;
    }
}

bool stop() noexcept {
    try {
        providers::listen(nullptr);
        if (registered) {
            Menu menu;
            auto api = menu.lookup();
            if (menu.dll && (!api || !api->unregister(mod))) return false;
            registered = false;
        }
        save(nullptr);
        return true;
    } catch (...) { return false; }
}
} // namespace punchy::settings
