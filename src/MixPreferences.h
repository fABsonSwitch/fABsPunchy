#pragma once

#include <vector>
#include <array>
#include <cstdint>
#include <map>
#include <string>
#include <algorithm>
#include <cctype>
#include <memory>
#include <string_view>

namespace punchy::mix {
using Text=std::string_view;
template<class T> using Map=std::map<std::string,T,std::less<>>;
inline constexpr Text inherit="punchy_default",stock="pack:punchy:punchy";

inline std::string clean(Text text) {
    auto begin=text.find_first_not_of(" \t\r\n");
    if (begin==Text::npos) return {};
    std::string value(text.substr(begin,text.find_last_not_of(" \t\r\n")-begin+1));
    for (auto& c:value) c=char(std::tolower(static_cast<unsigned char>(c)));
    return value;
}
inline std::string option(Text text) {
    auto id=clean(text);
    if (id.starts_with("pack:")) id.erase(0,5);
    if (id.empty() || id==inherit || id=="vanilla" || id=="mod_resources") return std::string(inherit);
    if (id=="punchy" || id=="punchy:punchy" || id.ends_with(":punchy") ||
        id.ends_with("/punchy") || id.ends_with("\\punchy")) return std::string(stock);
    return "pack:"+id;
}
inline std::string action(Text input) {
    auto id=clean(input);
    std::erase_if(id,[](char c){return c==' ' || c=='_' || c=='-';});
    return id=="miningv2" ? "mining" : id;
}

// Four built-in controls and up to 28 optional actions share one 32-bit
// keyboard snapshot. IDs (never slot numbers) persist across pack changes.
inline constexpr unsigned MaxTriggers=28;
struct Trigger {
    std::string id,title,menu;
    std::uint32_t token{};
    std::array<std::string,2> alias;
    explicit Trigger(std::string name,std::string label)
        : id(std::move(name)),title(std::move(label)),menu("trigger_"+id),token(2166136261u),
          alias{"@"+id+"/right","@"+id+"/left"} {
        for (unsigned char c:id) token=(token^c)*16777619u;
    }
};
struct Preferences {
    Map<std::string> animationPackSelections,animationPackTypeSelections;
    Map<bool> mixSpecificForceOverride;
    static Text choice(Map<std::string> const& map,Text key) {
        auto i=map.find(key);
        return i==map.end() ? inherit : Text(i->second);
    }
    bool forced(Text slot) const {
        auto i=mixSpecificForceOverride.find(slot);
        return i!=mixSpecificForceOverride.end() && i->second;
    }
    void setPack(std::string const& slot,Text source) {
        auto id=option(source);
        if (id==inherit) animationPackSelections.erase(slot);
        else animationPackSelections[slot]=id;
        auto prefix=slot+"|";
        std::erase_if(animationPackTypeSelections,[&](auto const& i){return i.first.starts_with(prefix);});
        if (slot.starts_with("specific:")) {
            if (id==inherit) mixSpecificForceOverride.erase(slot);
            else mixSpecificForceOverride[slot]=true;
        }
    }
    void setAction(std::string const& key,Text source,Text parent) {
        auto id=option(source);
        if (id==inherit || id==parent) animationPackTypeSelections.erase(key);
        else animationPackTypeSelections[key]=id;
    }
};

struct Row {
    enum Mode { Pack, Type, Force } mode{};
    std::string id,label,key,slot,values,parent;
    std::vector<std::string> options;
};
}
