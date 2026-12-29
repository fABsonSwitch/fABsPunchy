#pragma once
#include "ThirdPerson.h"
#include <utility>

namespace punchy {
// Scope to one renderFirstPerson. Never assign an ItemStack or change the
// player's equipment. Keep every heap-owned field on the renderer's stack.
template<class Stack> class OffhandCache {
    Stack* masked{};
    Stack const** selected{};
    decltype(Stack::mItem) weak{};
    decltype(Stack::mBlock) block{};
    decltype(Stack::mCount) count{};
    decltype(Stack::mAuxValue) aux{};
    void const* data{};
public:
    OffhandCache()=default;
    OffhandCache(OffhandCache const&)=delete;
    OffhandCache& operator=(OffhandCache const&)=delete;
    ~OffhandCache(){ restore(); }
    void restore() noexcept {
        auto* cache=std::exchange(masked,nullptr);
        if(!cache)return;
        // A later renderer can install a different item during this draw.
        if(!cache->mItem && !cache->mCount && !cache->mBlock &&
           cache->mAuxValue==aux && cache->mUserData.get()==data) {
            cache->mBlock=block;
            cache->mCount=count;
            cache->mItem=std::move(weak);
        }
        *selected=cache;
    }
    bool mask(Stack& cache,Stack const*& attachment,Stack const& equipped) {
        if(masked || &cache!=attachment || &cache==&equipped || !third::equipped(equipped,cache))
            return false;
        masked=&cache;
        selected=&attachment;
        attachment=&equipped;
        aux=cache.mAuxValue;
        data=cache.mUserData.get();
        weak=std::move(cache.mItem);
        count=std::exchange(cache.mCount,0);
        block=std::exchange(cache.mBlock,nullptr);
        if(cache.isNull())return true;
        restore();
        return false;
    }
};
} // namespace punchy
