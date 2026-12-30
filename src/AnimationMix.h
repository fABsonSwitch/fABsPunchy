#pragma once
#include "MixPreferences.h"
#include "ClipBank.h"

namespace punchy::mix {
// The importer records the right/left aliases and the original entry key.
// Keep action types separate: the same shears clip can be used for attacking,
// harvesting and right clicking, each with a different pack selected.
struct Entry {
    std::string key;
    Map<Map<clips::Clip const*>> providers;
};
struct Slot {
    std::string id;
    std::vector<std::string> order;
    Map<Entry> actions;
    Text selected(Preferences const& prefs) const {
        auto idPref=prefs.choice(prefs.animationPackSelections,id);
        if (std::find(order.begin(),order.end(),idPref)!=order.end()) return idPref;
        return order.empty() ? inherit : Text(order.front());
    }
    clips::Clip const* get(Preferences const& prefs,Text name,Text type) const {
        auto pick=[&](Entry const& e)->clips::Clip const* {
            auto active=selected(prefs);
            auto asked=prefs.choice(prefs.animationPackTypeSelections,e.key);
            auto provider=e.providers.find(asked);
            if (provider==e.providers.end()) provider=e.providers.find(active);
            if (provider==e.providers.end()) {
                for (auto const& idPack:order) {
                    provider=e.providers.find(idPack);
                    if (provider!=e.providers.end()) break;
                }
            }
            if (provider==e.providers.end()) return nullptr;
            auto p=provider->second.find(name);
            return p==provider->second.end() ? nullptr : p->second;
        };
        if (!type.empty()) {
            auto i=actions.find(type);
            return i==actions.end()?nullptr:pick(i->second);
        }
        for (auto const& [_,entry]:actions)
            if (auto clip=pick(entry)) return clip;
        return nullptr;
    }
};
struct Catalog {
    // All addresses below refer to the owned map nodes. Never copy or mutate
    // the catalogue after publication. Configuration changes only replace prefs.
    Map<clips::Bank> banks;
    Map<Slot> slots;
    Map<Slot const*> specific;
    Map<std::string> family;
    std::vector<Row> rows;
    std::vector<Trigger> triggers;
    Catalog()=default;
    Catalog(Catalog const&)=delete;
    Catalog& operator=(Catalog const&)=delete;

    Slot const* choose(Preferences const& p,Text item,Text kind) const {
        auto s=specific.find(item);
        if (s!=specific.end() && (p.forced(s->second->id) || s->second->order.size()==1)) return s->second;
        auto group=family.find(item);
        auto i=slots.find(group!=family.end()?Text(group->second):kind);
        return i==slots.end()?nullptr:&i->second;
    }
    void buildRows() {
        auto add=[&](Slot const& slot,Row::Mode mode,std::string const& key,std::string label,Entry const* action=nullptr) {
            Row r;
            r.mode=mode;
            r.slot=slot.id;
            r.parent=slot.order.front();
            r.id="animationMix"+std::to_string(rows.size());
            r.label=std::move(label);
            r.key=key;
            if (mode!=Row::Force) {
                r.options.emplace_back(inherit);
                r.values=action?"Use family":"Resource order";
                r.values.push_back('\0');
                for (auto const& id:slot.order) {
                    if (action && !action->providers.contains(id)) continue;
                    r.options.push_back(id);
                    r.values+=id==stock?"Punchy!":id.substr(5);
                    r.values.push_back('\0');
                }
            }
            rows.push_back(std::move(r));
        };
        for (auto const& [id,slot]:slots) {
            bool isSpecific=id.starts_with("specific:");
            if (isSpecific) specific.emplace(id.substr(9),&slot);
            auto label=id.substr(id.find(':')+1);
            std::replace(label.begin(),label.end(),'_',' ');
            if (isSpecific && slot.order.size()>1)
                add(slot,Row::Force,id,"Override family for "+label);
            add(slot,Row::Pack,id,label);
            for (auto const& [_,entry]:slot.actions) {
                if (entry.providers.size()<2) continue;
                add(slot,Row::Type,entry.key,label+" / "+entry.key.substr(id.size()+1),&entry);
            }
        }
    }
};

// Only called with a catalogue, never on a stock-only frame.
inline Text kind(Text id,bool block) {
    if (id.empty() || id=="minecraft:air") return "kind:empty_hand";
    if (id.ends_with("_sword")) return "kind:sword";
    if (id.ends_with("_pickaxe")) return "kind:pickaxe";
    if (id.ends_with("_axe")) return "kind:axe";
    if (id.ends_with("_hoe")) return "kind:hoe";
    if (id.ends_with("_shovel")) return "kind:shovel";
    if (id.ends_with("_spear")) return "kind:spear";
    if (id=="minecraft:trident") return "kind:trident";
    if (id=="minecraft:bow") return "kind:bow";
    if (id=="minecraft:crossbow") return "kind:crossbow";
    if (id=="minecraft:mace") return "kind:mace";
    if (id=="minecraft:shield") return "kind:shield";
    if (id=="minecraft:fishing_rod") return "kind:fishing_rod";
    if (id=="minecraft:goat_horn") return "kind:horns";
    if (id=="minecraft:flint_and_steel") return "kind:flint";
    if (id=="minecraft:snowball" || id=="minecraft:egg" || id=="minecraft:ender_pearl" ||
        id=="minecraft:ender_eye" || id=="minecraft:wind_charge" ||
        id=="minecraft:splash_potion" || id=="minecraft:lingering_potion" || id=="minecraft:experience_bottle")
        return "kind:throw_group";
    return block?"kind:full_block":"kind:ingredient";
}

struct Scope final : clips::MixLookup {
    Catalog const* catalogue{};
    Preferences const& prefs;
    Slot const* hands[2]{};
    clips::MixLookup const* previous{};
    Scope(Catalog const* c,Preferences const& p,clips::Bank const* target)
        : catalogue(c),prefs(p),previous(active) {
        bank=target;
        active=c?this:nullptr;
    }
    Scope(Scope const&)=delete;
    Scope& operator=(Scope const&)=delete;
    ~Scope() { active=previous; }
    void use(Text item,bool left,bool block) {
        if (catalogue) hands[left]=catalogue->choose(prefs,item,kind(item,block));
    }
    clips::Clip const* trigger(std::uint32_t token,bool left) const override {
        if (catalogue && token && hands[left])
            for (auto const& t:catalogue->triggers)
                if (t.token==token) return lookup(t.alias[left],"triggerable",left);
        return nullptr;
    }
    clips::Clip const* lookup(Text name,Text type,bool left) const override {
        return hands[left]?hands[left]->get(prefs,name,type):nullptr;
    }
};
}
