#pragma once

#include "ArmArmorTrim.h"
#include "mc/client/game/IClientInstance.h"
#include "mc/deps/core/file/PathView.h"
#include "mc/deps/core/file/PathBuffer.h"
#include "mc/deps/core/image/Image.h"
#include "mc/deps/core/resource/ResourceLocation.h"
#include "mc/deps/nbt/CompoundTagVariant.h"
#include "mc/resources/ResourcePackManager.h"

namespace punchy::armor {

inline Trim readTrim(Material m,CompoundTag const* tags) {
    if (!tags) return {};
    auto find=[](CompoundTag const& root,std::string_view key,std::string_view lower) {
        auto it=root.mTags.find(key);
        if (it==root.mTags.end()) it=root.mTags.find(lower);
        return it==root.mTags.end() ? nullptr : &it->second.mTagStorage;
    };
    auto data=find(*tags,"Trim","trim");
    auto entry=data ? std::get_if<CompoundTag>(data) : nullptr;
    if (!entry) return {};
    auto pattern=find(*entry,"Pattern","pattern");
    auto inlay=find(*entry,"Material","material");
    auto p=pattern ? std::get_if<StringTag>(pattern) : nullptr;
    auto i=inlay ? std::get_if<StringTag>(inlay) : nullptr;
    return p && i ? trim(m,*p,*i) : Trim{};
}

// One local player and one active chestplate. Resolve CPU texture data only
// when equipment changes, the world changes or the clock restarts. Never
// retain a texture or a pointer to the equipped stack across frames.
inline models::Model const& sleeveTrim(IClientInstance& client, Material m, bool left, bool slim, Trim t, int tick) {
    static models::Model const empty;
    if (!t) return empty;
    struct Cache {
        ResourcePackManager const* packs{};
        ResourcePackStack const* stack{};
        void const* level{};
        Material material{};
        Trim trim{};
        bool slim{};
        int tick{};
        std::array<models::Model,2> arms;
    };
    static thread_local Cache cache;
    auto& packs=client.getResourcePackManager();
    if (packs.mPendingRestack) {
        cache={};
        return empty;
    }
    auto* stack=packs.mFullStack.get();
    auto* level=client.getLevel();
    if (cache.packs!=&packs || cache.stack!=stack || cache.level!=level || cache.material!=m || cache.slim!=slim ||
        cache.trim!=t || tick<cache.tick || std::int64_t(tick)-cache.tick>40) {
        cache={&packs,stack,level,m,t,slim,tick,{}};
        try {
            auto path=patternPath(t);
            auto image=packs.loadTexture(::ResourceLocation{Core::PathView(path.c_str())});
            auto key=packs.loadTexture(::ResourceLocation{Core::PathView("textures/trims/color_palettes/trim_palette")});
            if (image.imageFormat==mce::ImageFormat::RGBA8Unorm && image.mImageBytes.data() &&
                key.imageFormat==mce::ImageFormat::RGBA8Unorm && key.mImageBytes.data() &&
                key.mWidth==8 && key.mHeight==1) {
                for (bool side : {false,true}) {
                    cache.arms[side]=trimModel(m,side,slim,t,image.mWidth,image.mHeight,
                        {image.mImageBytes.data(),image.mImageBytes.size()},
                        {key.mImageBytes.data(),key.mImageBytes.size()});
                }
            }
        } catch(std::exception const&) {
            // A missing or incompatible resource cannot suppress the base layer.
            cache.arms={};
        }
    }
    cache.tick=tick;
    return cache.arms[left];
}
} // namespace punchy::armor
