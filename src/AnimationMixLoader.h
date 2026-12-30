#pragma once

#include "AnimationMix.h"
#include <nlohmann/json.hpp>
#include <fstream>
#include <stdexcept>

namespace punchy::mix {
inline std::shared_ptr<Catalog> load(std::filesystem::path const& root) {
    auto file=root/"catalog.json";
    if (!std::filesystem::exists(file)) return {};
    auto require=[](bool ok) {if (!ok) throw std::runtime_error("Invalid optional animation mix");};
    require(std::filesystem::file_size(file)<=1024*1024);
    std::ifstream stream(file,std::ios::binary);
    auto data=nlohmann::json::parse(stream);
    auto result=std::make_shared<Catalog>();
    auto const& packs=data.at("packs");
    require(data.at("schema")==1 && packs.is_array() && !packs.empty() && packs.size()<=16);
    auto valid=[](std::string const& value) {
        return !value.empty() && value.size()<=160 &&
            std::all_of(value.begin(),value.end(),[](unsigned char c){return c>=32 && c!=127 && c!='|';});
    };
    std::size_t keys{},entries{};
    auto accept=[&](std::string const& id,auto const& slots,clips::Bank const* bank) {
        require(slots.is_object());
        for (auto const& [name,actions]:slots.items()) {
            require(valid(name) && (name.starts_with("kind:") || name.starts_with("specific:")) &&
                    actions.is_object() && !actions.empty());
            auto& slot=result->slots[name];
            slot.id=name;
            slot.order.push_back(id);
            for (auto const& [type,aliases]:actions.items()) {
                require(valid(type) && aliases.is_object() && !aliases.empty());
                auto& entry=slot.actions[action(type)];
                entry.key=name+"|"+type;
                auto& provider=entry.providers[id];
                for (auto const& [to,from]:aliases.items()) {
                    require(valid(to) && ++entries<=8192);
                    clips::Clip const* selected=nullptr;
                    if (bank) {
                        auto i=bank->clips.find(from.template get<std::string>());
                        require(i!=bank->clips.end() && i->second.renderable);
                        selected=&i->second;
                    }
                    require(provider.emplace(to,selected).second);
                }
            }
        }
    };
    for (std::size_t i=0;i<packs.size();++i) {
        auto const& p=packs.at(i);
        auto id=option(p.at("id").get<std::string>());
        require(valid(id) && id!=inherit && id!=stock);
        // Never resolve a filesystem path from user-editable pack or item IDs.
        auto [it,ok]=result->banks.emplace(id,clips::Bank::read(root/std::to_string(i)));
        require(ok);
        keys+=it->second.keys;
        require(keys<=262144);
        accept(id,p.at("slots"),&it->second);
    }
    accept(std::string(stock),data.at("stock"),nullptr);
    result->family=data.at("families").get<Map<std::string>>();
    require(result->slots.size()<=256 && !result->slots.empty());
    result->buildRows();
    require(result->rows.size()<=512);
    return result;
}
} // namespace punchy::mix
