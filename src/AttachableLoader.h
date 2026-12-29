#pragma once
#include "AttachableMesh.h"
#include "mc/client/game/IClientInstance.h"
#include "mc/deps/core/file/PathView.h"
#include "mc/deps/core/file/PathBuffer.h"
#include "mc/deps/core/resource/ResourceLocation.h"
#include "mc/resources/ResourcePackManager.h"

namespace punchy::attachable {
inline models::Library loadNative(IClientInstance& client) {
    models::Library library;
    auto& packs=client.getResourcePackManager();
    for(auto k:{Kind::Trident,Kind::Shield}) {
        try {
            auto file=k==Kind::Trident?"models/entity/trident.geo.json":"models/entity/shield.geo.json";
            std::string source;
            if (packs.load(::ResourceLocation{Core::PathView(file)},source))
                library.emplace(k==Kind::Trident?"minecraft:trident":"minecraft:shield",readNative(k,source));
        } catch(std::exception const&) {
            // Missing or incompatible model. Native renderer remains owner.
        }
    }
    return library;
}
} // namespace punchy::attachable
