#include "OffhandCache.h"
#include <cassert>
#include <memory>
#include <iostream>
#include <vector>
using punchy::OffhandCache;
struct Item {
    int id;
};
struct Stack {
    std::unique_ptr<Item> mItem;
    void const* mBlock;
    unsigned char mCount{1};
    short mAuxValue;
    std::unique_ptr<int> mUserData;
    std::vector<int> enchants{4,8,2};
    bool ignore{};
    Stack(int id=8,short aux=7,int nbt=17,void const* block=nullptr):mItem(std::make_unique<Item>(id)),mBlock(block),mAuxValue(aux),mUserData(std::make_unique<int>(nbt)){}
    Stack(Stack const&)=delete;
    Stack(Stack&&)=delete;
    Stack& operator=(Stack const&)=delete;
    Stack& operator=(Stack&&)=delete;
    int getId() const {return mItem->id;}
    short getAuxValue() const {return mAuxValue;}
    bool isNull() const {return !ignore && (!mItem || !mCount);}
    bool sameItemAndAuxAndBlockData(Stack const& s)const{return mBlock==s.mBlock;}
    bool hasSameUserData(Stack const& s)const{return *mUserData==*s.mUserData;}
};
int main(){
    int blockId;
    int cases=0,success=0,masked=0;
    for(bool block:{false,true})for(bool bank:{false,true})for(bool flat:{false,true})
    for(bool missing:{false,true})for(bool native:{false,true})for(bool transfer:{false,true})
    for(bool compiled:{false,true})for(bool shown:{false,true})for(bool submitted:{false,true}){
        auto tag=block?&blockId:nullptr;
        Stack cached{8,7,17,tag},equipped{8,7,17,tag},other;
        cached.mCount=23;
        auto* data=cached.mUserData.get();
        auto* item=cached.mItem.get();
        auto* extra=cached.enchants.data();
        Stack const* ptr=&cached;
        auto* live=equipped.mItem.get();
        bool canDraw=!missing && !native && !transfer && compiled && shown && (flat||bank);
        bool drew=canDraw && submitted;
        auto nativeDraw=0;
        {
            OffhandCache<Stack> guard;
            if(drew){
                assert(guard.mask(cached,ptr,equipped));
                assert(!guard.mask(cached,ptr,equipped));
                assert(!guard.mask(other,ptr,equipped));
                assert(ptr==&equipped && ptr->getId()==8);
                assert(!cached.mBlock && !cached.mItem && !cached.mCount);
                assert(cached.mUserData.get()==data && cached.enchants.data()==extra);
                ++masked;
            }
            if(!cached.isNull())++nativeDraw;
            assert(nativeDraw+int(drew)==1);
            guard.restore();guard.restore();
            assert(ptr==&cached && cached.mCount==23 && cached.mBlock==tag);
            if(drew)++success;
        }
        assert(cached.mUserData.get()==data && cached.mItem.get()==item && cached.enchants.data()==extra);
        assert(equipped.mItem.get()==live && equipped.mCount==1);
        ++cases;
    }
    Stack a,b,x{9},y{8,3},z{8,7,12},other;
    Stack const* selected=&a;
    auto item=a.mItem.get();
    auto userdata=a.mUserData.get();
    {
        OffhandCache<Stack> guard;
        assert(!guard.mask(a,selected,a));
        for(auto ptr:{&x,&y,&z})assert(!guard.mask(a,selected,*ptr));
        assert(!guard.mask(other,selected,b));
        a.ignore=true;
        assert(!guard.mask(a,selected,b));
        a.ignore=false;
        assert(a.mItem.get()==item && a.mUserData.get()==userdata && selected==&a);
    }
    try{
        OffhandCache<Stack> scope;
        assert(scope.mask(a,selected,b));
        assert(a.isNull() && selected==&b);
        throw 1;
    }catch(int){}
    assert(a.mItem.get()==item && a.mUserData.get()==userdata && selected==&a);
    {
        OffhandCache<Stack> scope;
        assert(scope.mask(a,selected,b));
        a.mItem=std::make_unique<Item>(37);
        a.mCount=63;
    }
    assert(a.getId()==37 && a.mCount==63 && selected==&a);
    {
        OffhandCache<Stack> scope;
        a.mCount=1;
        b.mItem->id=37;
        assert(scope.mask(a,selected,b));
        a.mUserData.reset();
    }
    assert(a.isNull() && !a.mUserData && selected==&a);
    std::cout<<"PASS "<<cases<<" callback states, "<<masked<<" positive masks, "<<(cases-success)
             <<" native fallbacks, noncopyable stacks, NBT identity, nested draw, actor alias, mismatched metadata,"
             <<" normal unwind, early release, exceptional exit and cache change.\n";
}
