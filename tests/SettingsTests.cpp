// Build the same adapter into a tiny optional menu fixture and the test
// executable. The test can exercise DLL lookup without loading the game.
#define PUNCHY_SETTINGS_TEST
#include "../src/Settings.cpp"
#include <cassert>
#include <cstdio>
#include <limits>
#include <thread>

namespace punchy::settings {
#ifdef PUNCHY_MENU_FIXTURE
extern "C" __declspec(dllexport) Api* ModMenu_GetApi(uint32_t version) {
    static Api api{};
    return version == 1 ? &api : nullptr;
}
#else
namespace {
int categories{}, flags{}, numbers{}, keyCount{}, saves{}, removals{};
bool failSaveRegistration{}, failRemoval{};
decltype(&setItems) setExclusions{};
decltype(&getItems) getExclusions{};
Api::Action onSave{}, onReset{};
Api::Setter<int> power{};
void* powerUser{};

void fixture(Api& api) {
    api.version = 2;
    api.size = sizeof(Api);
    api.beginScreen = [](Text id, Text) {
        assert(std::string_view(id) == "fABsPunchy");
        return 1;
    };
    api.addCategory = [](Text, Text, Text) { ++categories; return 1; };
    api.addBool = [](Text, Text id, Text, Text, Api::Getter<int> get, Api::Setter<int> set, void* user) {
        ++flags;
        if (std::string_view(id) == "enableMod") { power = set; powerUser = user; }
        auto before = get(user);
        set(user, !before);
        assert(get(user) == !before);
        set(user, before);
        return 1;
    };
    api.addFloat = [](Text, Text id, Text, Text, double low, double high, double step, Text format,
                      Api::Getter<double> get, Api::Setter<double> set, void* user) {
        ++numbers;
        std::string_view name(id);
        auto range = [&](double minValue, double maxValue, double increment, Text digits) {
            assert(low == minValue && high == maxValue && step == increment && std::string_view(format) == digits);
        };
        if (name == "animationSpeed") range(.5, 7., .1, "%.1f");
        else if (name == "sprintArmSwingIntensity" || name == "sprintArmSwingSpeed") range(-1., 1., .01, "%.2f");
        else if (name == "inspectVolume") range(0., 1., .05, "%.2f");
        else { assert(name == "items3D"); range(0., 1., 1., "%.0f"); }
        auto initial = get(user);
        set(user, low - 1.);
        assert(std::abs(get(user) - low) < .00001);
        set(user, high + 1.);
        assert(std::abs(get(user) - high) < .00001);
        set(user, initial);
        return 1;
    };
    api.addString = [](Text, Text, Text, Text, uint32_t, decltype(&getItems) get, Api::Setter<Text> set, void*) {
        getExclusions = get;
        setExclusions = set;
        return 1;
    };
    api.addEnum = [](Text, Text, Text, Text, Text labels, Api::Getter<int64_t> get, Api::Setter<int64_t> set, void* user) {
        if (std::string_view(labels) == "Keep current view") {
            assert(get(user) == 0 || get(user) == 1);
            return 1;
        }
        ++keyCount;
        assert(std::string_view(labels) == "Unbound");
        auto index = get(user);
        set(user, -1);
        assert(get(user) == index);
        return 1;
    };
    api.addButton = [](Text, Text, Text, Text, Api::Action click, void*) { onReset = click; return 1; };
    api.setOnSave = [](Text, Api::Action action, void*) {
        ++saves;
        onSave = action;
        return failSaveRegistration ? 0 : 1;
    };
    api.unregister = [](Text) {
        ++removals;
        return failRemoval ? 0 : 1;
    };
}
}

int check() {
    namespace fs = std::filesystem;
    auto dir = fs::current_path() / ("case-" + std::to_string(GetCurrentProcessId()) + "-" + std::to_string(GetTickCount64()));
    auto file = dir / "punchy_config.json";
    assert(!fs::exists(dir));
    assert(start(dir));
    assert(fs::is_regular_file(file) && !registered);
    auto defaults = read();
    assert(defaults->disableNewKeyframeMoves);
    assert(!defaults->disableBoatMinecartRaftModels && !defaults->disableChestModels &&
           !defaults->disablePistonModels && !defaults->disableEnchantingTableModels);
    assert(defaults->enableMod && defaults->showArms && !defaults->disableArmPhysics);
    assert(!defaults->disableResourcePackModelParts);
    assert(!defaults->showEmptyOffhand && !defaults->disableNativeItemPhysics &&
           !defaults->disableBoatFirstPersonAnimations);
    assert(defaults->enableSway && defaults->enableCustomWalk && defaults->enableSprintArmSwing);
    assert(defaults->enableFallArmAnimation && defaults->enableClimbAnimation);
    assert(defaults->enableSwimAnimation && defaults->enableCrawlAnimation);
    assert(defaults->enableElytraFlightAnimation && defaults->enableFreezeShake &&
           defaults->enableFreezeArmOverlay && defaults->enableMud && defaults->enableBurn);
    assert(defaults->enableParticles && defaults->enableModelPartsGlow && defaults->enableBlurGlowAtDark);
    assert(!defaults->disableEnhancedFireArmEffects && defaults->enableCameraAnimations && defaults->renderArmorArmsFP);
    assert(defaults->inspectVolume == 1.f);
    assert(defaults->interfaceSounds);
    assert(!decode({{"interfaceSounds",false}}).interfaceSounds);
    // Wider preview values are clamped individually. Keep unrelated choices.
    auto prior = decode({{"animationSpeed",.1},{"sprintArmSwingIntensity",4.},{"sprintArmSwingSpeed",2.},
                         {"inspectVolume",.45},{"showArms",false}});
    assert(prior.animationSpeed == .5f && prior.sprintArmSwingIntensity == 1.f && prior.sprintArmSwingSpeed == 1.f);
    assert(prior.inspectVolume == .45f && !prior.showArms);
    assert(defaults->animationSpeed == 5.5f && defaults->sprintArmSwingIntensity == 1.f);
    assert(defaults->sprintArmSwingSpeed == 0.f && defaults->inspectKey == 'I' && defaults->inspectOldKey == 'J');
    assert(defaults->inspectReworkKey == 0 && defaults->editorKey == 'P');
    assert(!defaults->blocked("") && !defaults->blocked("minecraft:stick"));
    assert(stop());
    auto original = Json::parse(std::ifstream(file));
    assert(original.at("inspectReworkKey") == 0 && original.at("inspectionBindingsVersion") == 3);
    if (fs::exists("reference.json")) {
        auto reference = Json::parse(std::ifstream("reference.json"));
        for (auto const& [id, value] : original.items())
            if (id != "inspectKey" && reference.contains(id)) assert(reference.at(id) == value);
    }
    original.erase("disableEnhancedFireArmEffects");
    original.erase("renderArmorArmsFP");
    original.erase("enableCameraAnimations");
    original.erase("inspectionBindingsVersion");
    original.erase("inspectReworkKey");
    original["inspectKey"] = int('G');
    std::ofstream(file) << original;
    assert(start(dir) && read()->inspectKey == 'I' && read()->inspectOldKey == 'J' && stop());
    auto upgraded = Json::parse(std::ifstream(file));
    assert(upgraded.at("inspectionBindingsVersion") == 3 && upgraded.at("inspectKey") == int('I'));
    assert(upgraded.at("inspectReworkKey") == 0);
    assert(!upgraded.at("disableEnhancedFireArmEffects").get<bool>());
    assert(upgraded.at("renderArmorArmsFP").get<bool>());
    assert(upgraded.at("enableCameraAnimations").get<bool>());
    for (auto id : {"editorKey", "inspectReworkKey"}) {
        auto custom = original;
        custom[id] = int('I');
        std::ofstream(file) << custom;
        assert(start(dir) && read()->inspectKey == 'G' && read()->inspectOldKey == 'J' && stop());
        auto savedKeys = Json::parse(std::ifstream(file));
        assert(savedKeys.at(id) == int('I') && savedKeys.at("inspectionBindingsVersion") == 3);
        assert(start(dir) && read()->inspectKey == 'G' && stop());
        assert(Json::parse(std::ifstream(file)).at(id) == int('I'));
    }
    upgraded["inspectionBindingsVersion"] = 2;
    upgraded.erase("inspectReworkKey");
    upgraded["inspectKey"] = int('G');
    std::ofstream(file) << upgraded;
    assert(start(dir) && read()->inspectKey == 'G' && !read()->inspectReworkKey && stop());
    upgraded = Json::parse(std::ifstream(file));
    assert(upgraded.at("inspectionBindingsVersion") == 3 && upgraded.at("inspectReworkKey") == 0);
    upgraded["inspectOldKey"] = upgraded["inspectReworkKey"] = int('G');
    std::ofstream(file) << upgraded;
    assert(start(dir) && read()->inspectKey == 'G' && !read()->inspectOldKey && !read()->inspectReworkKey && stop());
    auto repaired = Json::parse(std::ifstream(file));
    assert(repaired.at("inspectOldKey") == 0 && repaired.at("inspectReworkKey") == 0);
    upgraded["inspectKey"] = 0;
    std::ofstream(file) << upgraded;
    assert(start(dir) && !read()->inspectKey && read()->inspectOldKey == 'G' && !read()->inspectReworkKey && stop());
    original["inspectKey"] = int('U');
    std::ofstream(file) << original;
    assert(start(dir) && read()->inspectKey == 'U' && stop());
    original["inspectKey"] = 0;
    std::ofstream(file) << original;
    assert(start(dir) && read()->inspectKey == 0 && stop());
    original["inspectKey"] = int('I');
    original["futureOption"] = "keep";
    original["interfaceSounds"] = false;
    std::ofstream(file) << original;
    auto dll = LoadLibraryW((fs::current_path() / "ModMenuBE.dll").c_str());
    assert(dll);
    auto query = reinterpret_cast<Api*(*)(uint32_t)>(GetProcAddress(dll, "ModMenu_GetApi"));
    assert(query);
    auto api = query(1);
    fixture(*api);
    api->size = 8;
    assert(start(dir) && !registered && stop());
    fixture(*api);
    assert(start(dir) && registered);
    assert(categories == 5 && flags == 32 && numbers == 5 && keyCount == 4 && saves == 1);
    auto legacy=decode({{"builtInModSupport",nullptr},{"apiDisabledIds",nullptr}});
    assert(legacy.providerEnabled("punchy/epicfight") && legacy.apiDisabledIds.empty());
    auto policy=decode({{"builtInModSupport",false},
        {"apiDisabledIds",Json::array({"  example ",nullptr,"", "example", "root/other"})}});
    assert(policy.apiDisabledIds.size()==2 && !policy.providerEnabled("example/swords"));
    assert(!policy.providerEnabled("example") && policy.providerEnabled("examples"));
    assert(!policy.providerEnabled("root/other/deep") && policy.providerEnabled("root"));
    assert(!policy.providerEnabled("punchy/epicfight") && policy.providerEnabled("another_mod"));
    setToggle(&support,0);
    assert(!punchy::providers::enabled("punchy/epicfight") && punchy::providers::enabled("example"));
    setToggle(&support,1);
    punchy::providers::announce("example");
    punchy::providers::announce("example");
    assert(flags==33);
    auto& row=punchy::providers::rows.at("example");
    setProvider(&row,0);
    assert(!punchy::providers::enabled("example/items") && punchy::providers::enabled("example_other"));
    onSave(nullptr);
    auto inFile=decode(Json::parse(std::ifstream(file)));
    assert(!inFile.interfaceSounds);
    original["interfaceSounds"] = true;
    assert(!inFile.providerEnabled("example") && inFile.providerEnabled("punchy/epicfight"));
    setProvider(&row,1);
    assert(punchy::providers::enabled("example/items"));
    assert(getModels(nullptr) == 1.);
    setModels(nullptr, .2);
    setModels(nullptr, std::numeric_limits<double>::quiet_NaN());
    assert(!read()->items3D && read()->showArms && read()->enableMod);
    assert(!getCamera(nullptr));
    setCamera(nullptr, 1);
    setCamera(nullptr, 2);
    assert(getCamera(nullptr) == 1);
    assert(getToggle(&general[3]) == 1);
    setToggle(&general[3], 0);
    assert(read()->disableArmPhysics);
    assert(!read()->disableNativeItemPhysics && getToggle(&general[4]));
    setToggle(&general[4], 0);
    setToggle(&general[3], 1);
    assert(!read()->disableArmPhysics && read()->disableNativeItemPhysics);
    auto& parts = general[std::size(general)-1];
    assert(parts.field == &Config::disableResourcePackModelParts && getToggle(&parts));
    setToggle(&parts, 0);
    assert(read()->disableResourcePackModelParts && read()->disableNativeItemPhysics);
    setToggle(&parts, 1);
    assert(!read()->disableResourcePackModelParts && read()->disableNativeItemPhysics);
    setKey(&binds[3], keys.index('I'));
    assert(read()->editorKey == 'I' && read()->inspectKey == 'P');
    setKey(&binds[3], keys.index('P'));
    assert(read()->editorKey == 'P' && read()->inspectKey == 'I');
    setKey(&binds[3], keys.index('N'));
    setKey(&binds[0], keys.index('J'));
    assert(read()->inspectKey == 'J' && read()->inspectOldKey == 'I');
    setKey(&binds[2], keys.index('J'));
    assert(!read()->inspectKey && read()->inspectOldKey == 'I' && read()->inspectReworkKey == 'J');
    setKey(&binds[0], keys.index('U'));
    setKey(&binds[0], keys.index('J'));
    assert(read()->inspectKey == 'J' && read()->inspectOldKey == 'I' && read()->inspectReworkKey == 'U');
    setKey(&binds[2], keys.index('I'));
    assert(read()->inspectKey == 'J' && read()->inspectOldKey == 'U' && read()->inspectReworkKey == 'I');
    setKey(&binds[1], keys.index('I'));
    assert(read()->inspectKey == 'J' && read()->inspectOldKey == 'I' && read()->inspectReworkKey == 'U');
    setKey(&binds[1], 0);
    assert(!read()->inspectOldKey && keys.index(VK_F6) < 0 && keys.index(VK_F7) < 0);
    setExclusions(nullptr, "stick, mod:token, minecraft:stick");
    char text[6]{};
    getExclusions(nullptr, text, sizeof(text));
    assert(std::string_view(text) == "stick");
    assert(read()->blocked("minecraft:stick") && read()->blocked("mod:token") && read()->itemBlacklist.size() == 2);
    setExclusions(nullptr, "bad:item:syntax");
    assert(read()->blocked("mod:token"));
    text[0] = '\0';
    getExclusions(nullptr, text, sizeof(text));
    assert(std::string_view(text) == "stick");
    setExclusions(nullptr, "  stick,\r\n mod:token\tmod:tools/blue-axe, minecraft:stick ");
    assert(read()->itemBlacklist.size() == 3 && read()->blocked("mod:tools/blue-axe"));
    assert(!read()->blocked("minecraft:stick_2") && !read()->blocked("mod:stick") && !read()->blocked("token"));
    setExclusions(nullptr, " , \n\t ");
    assert(read()->itemBlacklist.empty());
    setExclusions(nullptr, "stick, mod:token");
    setExclusions(nullptr, "minecraft:apple, Bad:#ID");
    assert(read()->itemBlacklist.size() == 2 && !read()->blocked("minecraft:apple") && read()->blocked("mod:token"));
    for (auto& setting : general) {
        if (setting.field != &Config::enableMod) setToggle(&setting, setting.field==&Config::showEmptyOffhand);
    }
    auto& packed=movement[0];
    assert(packed.field==&Config::disableNewKeyframeMoves && !getToggle(&packed));
    setToggle(&packed,1);
    assert(getToggle(&packed) && !read()->disableNewKeyframeMoves);
    for (auto& setting : movement) setToggle(&setting, 0);
    assert(read()->disableNewKeyframeMoves);
    auto& flame=effects[std::size(effects)-1];
    assert(flame.field==&Config::disableEnhancedFireArmEffects && getToggle(&flame));
    setToggle(&flame,0);
    assert(read()->disableEnhancedFireArmEffects && read()->enableBurn);
    setToggle(&flame,1);
    assert(!read()->disableEnhancedFireArmEffects && getToggle(&flame));
    for (auto& setting : effects) setToggle(&setting, 0);
    setNumber(&sliders[0], 7.2);
    setNumber(&sliders[1], -2.5);
    setNumber(&sliders[2], -.43);
    setNumber(&sliders[3], .35);
    for (auto& slider : sliders) {
        auto before = getNumber(&slider);
        setNumber(&slider, std::numeric_limits<double>::quiet_NaN());
        setNumber(&slider, std::numeric_limits<double>::infinity());
        assert(getNumber(&slider) == before);
    }
    auto retained = read();
    std::atomic<bool> go{false};
    std::thread reader([&] {
        go = true;
        for (int i = 0; i < 8000; ++i) {
            auto c = read();
            assert(c->blocked("mod:token") && c->inspectKey == 'J');
        }
    });
    while (!go) std::this_thread::yield();
    for (int i = 0; i < 8000; ++i) power(powerUser, i % 2);
    reader.join();
    power(powerUser, 0);
    assert(retained->enableMod && !read()->enableMod);
    onSave(nullptr);
    assert(!fs::exists(dir / "punchy_config.json.tmp"));
    auto saved = Json::parse(std::ifstream(file));
    assert(saved.at("futureOption") == "keep" && !saved.at("enableMod").get<bool>());
    assert(saved.at("editorKey") == int('N'));
    assert(saved.at("inspectKey") == int('J') && saved.at("inspectOldKey") == 0 && saved.at("inspectReworkKey") == int('U'));
    failRemoval = true;
    assert(!stop());
    failRemoval = false;
    assert(stop() && removals == 2);
    assert(start(dir) && !read()->enableMod && read()->disableArmPhysics && read()->blocked("mod:token"));
    assert(read()->autoPerspective && !read()->items3D);
    assert(read()->inspectKey == 'J' && !read()->inspectOldKey && read()->inspectReworkKey == 'U');
    auto loaded = read();
    assert(loaded->showEmptyOffhand && loaded->disableNativeItemPhysics && loaded->disableBoatFirstPersonAnimations);
    assert(loaded->disableResourcePackModelParts);
    assert(loaded->disableBoatMinecartRaftModels && loaded->disableChestModels &&
           loaded->disablePistonModels && loaded->disableEnchantingTableModels);
    assert(!loaded->showArms && !loaded->enableSway && !loaded->enableCustomWalk && !loaded->enableSprintArmSwing);
    assert(!loaded->enableFallArmAnimation && !loaded->enableClimbAnimation);
    assert(!loaded->enableSwimAnimation && !loaded->enableCrawlAnimation);
    assert(!loaded->enableParticles && !loaded->enableModelPartsGlow && !loaded->enableBlurGlowAtDark);
    assert(loaded->disableEnhancedFireArmEffects && !loaded->enableCameraAnimations && !loaded->renderArmorArmsFP);
    assert(!loaded->enableElytraFlightAnimation && !loaded->enableFreezeShake &&
           !loaded->enableFreezeArmOverlay && !loaded->enableMud && !loaded->enableBurn);
    assert(loaded->inspectVolume == .35f);
    assert(loaded->animationSpeed == 7.f && loaded->sprintArmSwingIntensity == -1.f && loaded->sprintArmSwingSpeed == -.43f);
    char ids[64]{};
    getExclusions(nullptr, ids, sizeof(ids));
    assert(std::string_view(ids) == "minecraft:stick, mod:token");
    setExclusions(nullptr, "minecraft:*_axe, !Minecraft:iron_axe, !mod:, tool?:s*");
    auto rules = read();
    assert(rules->blockedHand("minecraft:iron_axe", "minecraft:stick"));
    assert(!rules->blockedHand("minecraft:stick", "minecraft:iron_axe"));
    assert(rules->blockedHand("minecraft:stick", "MOD:token"));
    assert(rules->blocked("tools:stick") && !rules->blocked("tool:stick"));
    assert(!rules->blocked("minecraft:iron_pickaxe"));
    assert(matchesItemPattern("  M?D  ", "mod:blade") && !matchesItemPattern("*", "Minecraft:AIR"));
    assert(!matchesItemPattern("*", "") && !matchesItemPattern("stick", "minecraft:stick"));
    for (auto name:{"minecraft:*","minecraft:a?r","*","mod:air"}) {
        setExclusions(nullptr,name);
        assert(!read()->emptyHandVanilla);
    }
    setExclusions(nullptr,"air, mod:blade");
    assert(read()->emptyHandVanilla && read()->blocked("mod:blade"));
    onSave(nullptr);
    assert(stop() && start(dir) && read()->emptyHandVanilla);
    assert(!Json::parse(std::ifstream(file)).contains("emptyHandVanilla"));
    setExclusions(nullptr,"minecraft:*_axe, !Minecraft:iron_axe, !mod:, tool?:s*");
    assert(!read()->emptyHandVanilla);
    onSave(nullptr);
    assert(stop() && start(dir));
    assert(read()->blockedHand("minecraft:stick", "mod:blade"));
    getExclusions(nullptr, ids, sizeof(ids));
    assert(std::string_view(ids) == "minecraft:*_axe, !Minecraft:iron_axe, !mod:, tool?:s*");
    setExclusions(nullptr, "mod:");
    assert(read()->blocked("mod:blade") && !read()->blockedHand("minecraft:stick", "mod:blade"));
    onReset(nullptr);
    assert(!read()->autoPerspective && read()->items3D);
    assert(!read()->showEmptyOffhand && !read()->disableNativeItemPhysics && !read()->disableBoatFirstPersonAnimations);
    assert(!read()->disableResourcePackModelParts);
    assert(read()->enableMod && read()->itemBlacklist.empty() && read()->inspectKey == 'I');
    assert(read()->inspectOldKey == 'J' && !read()->inspectReworkKey);
    getExclusions(nullptr, ids, sizeof(ids));
    assert(ids[0] == '\0');
    assert(stop());
    auto restored = Json::parse(std::ifstream(file));
    assert(restored.at("futureOption") == "keep");
    for (auto const& [id, value] : original.items()) assert(restored.at(id) == value);
    // Adding minecraft: to every entry would overflow the menu after a reload.
    std::string compact;
    for (int i = 0; i < 300; ++i) compact += "tool_" + std::to_string(i) + ",";
    assert(start(dir));
    setExclusions(nullptr, compact.c_str());
    assert(read()->itemBlacklist.size() == 300 && stop());
    assert(start(dir));
    char reopened[textLimit]{};
    getExclusions(nullptr, reopened, textLimit);
    assert(parseIds(reopened) == parseIds(compact) && read()->itemBlacklist == parseIds(compact));
    setExclusions(nullptr, std::string(textLimit, 'x').c_str());
    assert(read()->itemBlacklist.size() == 300);
    onReset(nullptr);
    assert(stop());
    auto count=keyCount;
    mix::Trigger one("pack_a","Check edge"),two("pack_b","Flourish");
    assert(start(dir,{}, {one,two}));
    assert(keyCount==count+6 && !read()->triggerKeys[0] && !read()->triggerKeys[1]);
    setKey(&packBinds[0],keys.index('U'));
    setKey(&packBinds[1],keys.index('I'));
    assert(!read()->inspectKey && read()->triggerKeys[1]=='I');
    setKey(&binds[0],keys.index('I'));
    assert(read()->inspectKey=='I' && !read()->triggerKeys[1]);
    setKey(&packBinds[1],keys.index('U'));
    assert(!read()->triggerKeys[0] && read()->triggerKeys[1]=='U');
    assert(stop() && start(dir,{}, {two,one}));
    assert(read()->triggerKeys[0]=='U' && !read()->triggerKeys[1]);
    assert(stop() && start(dir));
    assert(!read()->triggerKeys[0] && !read()->triggerKeys[1]);
    assert(stop() && start(dir,{}, {one,two}) && read()->triggerKeys[1]=='U');
    onReset(nullptr);
    assert(!read()->triggerKeys[1] && stop());
    std::puts("PASS imported shortcuts, stock swaps, uninstalled packs, reorder and reset");
    failSaveRegistration = true;
    assert(!start(dir) && !registered && stop());
    assert(FreeLibrary(dll));
    std::ofstream(file) << "{broken";
    assert(!start(dir) && stop());
    std::string preserved;
    std::ifstream(file) >> preserved;
    assert(preserved == "{broken");
    std::puts("PASS settings defaults, optional menu ABI, keys, blacklist, immutable reads, save, rollback and malformed file");
    return 0;
}
#endif
} // namespace punchy::settings
#ifndef PUNCHY_MENU_FIXTURE
int main() { return punchy::settings::check(); }
#endif
