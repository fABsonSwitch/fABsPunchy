#pragma once
#include "AttachableMesh.h"
#include "GrappleModel.h"
#include "NativeToolPose.h"
#include "FishingLine.h"
#include "OffhandSprite.h"
#include "mc/client/game/IClientInstance.h"
#include "mc/deps/core/file/PathView.h"
#include "mc/deps/core/file/PathBuffer.h"
#include "mc/deps/core/resource/ResourceLocation.h"
#include "mc/resources/ResourcePackManager.h"
#include "mc/deps/core/image/Image.h"

namespace punchy::attachable {
inline models::Library loadNative(IClientInstance& client,std::string_view only={}) {
    models::Library library;
    auto& packs=client.getResourcePackManager();
    auto load=[&](std::string const& file,std::string& data) {
        return packs.load(::ResourceLocation{Core::PathView(file.c_str())},data);
    };
    for(auto k:{Kind::Trident,Kind::Shield}) {
        auto id=k==Kind::Trident?"minecraft:trident":"minecraft:shield";
        if (!only.empty() && only!=id) continue;
        try {
            auto file=k==Kind::Trident?"models/entity/trident.geo.json":"models/entity/shield.geo.json";
            std::string source;
            if (k==Kind::Shield &&
                (!load("attachables/shield.entity.json",source) || !stockShield(source))) continue;
            source.clear();
            if (load(file,source)) library.emplace(id,readNative(k,source));
        } catch(std::exception const&) {
            // Missing or incompatible model. Native renderer remains owner.
        }
    }
    for (auto asset : spears) {
        if (!only.empty() && only!=asset.id) continue;
        try {
            std::string geo,entity;
            auto name=std::string{asset.id.substr(10)};
            if (!load("models/entity/spear.geo.json",geo) ||
                !load("attachables/"+name+".entity.json",entity) || !stockSpear(asset,geo,entity)) continue;
            // Decode through the active Bedrock pack stack. Draw with the
            // original resource path, keeping all texture data in the client.
            auto path=std::string{asset.texture};
            auto image=packs.loadTexture(::ResourceLocation{Core::PathView(path.c_str())});
            if (image.imageFormat!=mce::ImageFormat::RGBA8Unorm || !image.mImageBytes.data()) continue;
            auto alpha=spearAlpha(image.mWidth,image.mHeight,
                                  {image.mImageBytes.data(),image.mImageBytes.size()});
            if (alpha) library.emplace(asset.id,spearMesh(asset,*alpha));
        } catch(std::exception const&) {
            // Invalid or replaced resources keep their normal renderer.
        }
    }
    auto addSprite=[&](std::string_view key,std::string const& path,glm::mat4 const& display,unsigned expected=0) {
            auto image=packs.loadTexture(::ResourceLocation{Core::PathView(path.c_str())});
            unsigned n=image.mWidth;
            if (image.imageFormat!=mce::ImageFormat::RGBA8Unorm || !image.mImageBytes.data() ||
                n!=image.mHeight || (expected ? n!=expected : (n!=16 && n!=32 && n!=64)) ||
                image.mImageBytes.size()!=4*n*n) return;
            std::vector<unsigned char> alpha(n*n);
            for (size_t i=0;i<alpha.size();++i) alpha[i]=image.mImageBytes.data()[4*i+3];
            library.emplace(std::string{key},spriteMesh(path,display,int(n),alpha));
    };
    try {
        if (only==grappleId) {
            std::string geo,entity;
            if (load("models/entity/parcool.grappling_hook.geo.json",geo) &&
                load("attachables/parcool.grappling_hook.json",entity)) {
                auto model=grappleModel(entity,geo);
                if (!model.empty()) library.emplace(grappleId,std::move(model));
            }
        } else if (only==fishing::rod) {
            std::string source;
            if (load("attachables/fishing_rod.json",source) ||
                load("attachables/fishing_rod.entity.json",source) ||
                load("attachables/fishing_rod.player.json",source)) return library;
            auto pose=rodDisplay();
            addSprite(fishing::rod,"textures/items/fishing_rod_uncast",pose);
            addSprite(fishing::castModel,"textures/items/fishing_rod_cast",pose);
        } else if (only=="minecraft:spyglass") {
            std::string geometry,definition;
            if (!load("models/entity/spyglass.geo.json",geometry) ||
                !load("attachables/spyglass.json",definition) || !stockSpyglass(geometry,definition)) return library;
            auto image=packs.loadTexture(::ResourceLocation{Core::PathView("textures/entity/spyglass")});
            if (image.imageFormat==mce::ImageFormat::RGBA8Unorm && image.mImageBytes.data() &&
                image.mWidth==image.mHeight && image.mWidth && image.mWidth%16==0)
                library.emplace(std::string{only},spyglassMesh());
        } else if (only.ends_with(leftKey)) {
            auto id=only.substr(0,only.size()-leftKey.size());
            auto path=leftTexture(id);
            if (path.empty()) return library;
            auto name=std::string{id.substr(10)};
            std::string source;
            if (load("attachables/"+name+".json",source) ||
                load("attachables/"+name+".entity.json",source) ||
                load("attachables/"+name+".player.json",source)) return library;
            if (load("attachables/epicfight."+name+".json",source) &&
                epicToolTexture(id,source)!=path) return library;
            addSprite(only,path,leftDisplay(id));
        } else if (auto weapon=epicWeapon(only); handheld(only) || weapon) {
            std::string entity;
            if (load("attachables/epicfight."+std::string{only.substr(10)}+".json",entity)) {
                auto path=epicToolTexture(only,entity);
                if (!path.empty()) {
                    if (weapon) addSprite(only,path,epicDisplay(*weapon),weapon->pixels);
                    else addSprite(only,path,handheldDisplay(only));
                }
            }
        } else for (auto const& frame:rangedFrames) {
            if (only!=frame.texture) continue;
            addSprite(only,std::string{frame.texture},rangedDisplay(frame.key.starts_with("minecraft:crossbow")));
            break;
        }
    } catch (std::exception const&) {
        // Keep the native draw for missing or incompatible resources.
    }
    return library;
}

// Flat mode still needs the wrist and the correct line anchor. The active
// resource stack supplies both rod textures and the in-hand spyglass.
struct NativeTool {
    std::shared_ptr<models::Library const> models;
    std::shared_ptr<glm::vec3 const> line;
};

inline NativeTool nativeTool(IClientInstance& client,std::string_view id) {
    struct Cache {
        IClientInstance const* client{};
        ResourcePackStack const* stack{};
        std::optional<NativeTool> rod,spyglass;
    };
    if (id!=fishing::rod && id!="minecraft:spyglass") return {};
    static thread_local Cache cache;
    auto& packs=client.getResourcePackManager();
    if (packs.mPendingRestack) return {};
    auto* stack=packs.mFullStack.get();
    if (cache.client!=&client || cache.stack!=stack) cache={&client,stack,{},{}};
    auto& entry=id==fishing::rod ? cache.rod : cache.spyglass;
    if (!entry) {
        entry.emplace();
        auto assets=loadNative(client,id);
        if (!assets.contains(id)) return {};
        if (id==fishing::rod) {
            auto cast=assets.find(fishing::castModel);
            if (cast==assets.end()) return {};
            auto tip=rodSpriteTip(cast->second);
            if (!tip) return {};
            entry->line=std::make_shared<glm::vec3 const>(*tip);
        }
        entry->models=std::make_shared<models::Library const>(std::move(assets));
    }
    return *entry;
}

inline models::Model const* nativeModel(IClientInstance& client,std::string_view id) {
    struct Cache {
        IClientInstance const* client{};
        ResourcePackStack const* stack{};
        models::Library models;
    };
    static thread_local Cache cache;
    auto& packs=client.getResourcePackManager();
    if (packs.mPendingRestack) return nullptr;
    auto* stack=packs.mFullStack.get();
    if (cache.client!=&client || cache.stack!=stack) cache={&client,stack,{}};
    auto it=cache.models.find(id);
    if (it==cache.models.end()) {
        auto found=loadNative(client,id);
        it=cache.models.try_emplace(std::string{id}).first;
        if (auto model=found.find(id);model!=found.end()) it->second=std::move(model->second);
    }
    return it->second.empty()?nullptr:&it->second;
}
} // namespace punchy::attachable
