#pragma once
#include "ll/api/event/input/MouseInputEvent.h"
#include "ll/api/event/render/UIRenderEvent.h"
#include "mc/client/gui/GuiData.h"
#include "mc/client/sound/SoundEngine.h"
#include "mc/client/gui/screens/SceneFactory.h"
#include "mc/client/gui/screens/UIScene.h"
#include "mc/client/gui/screens/interfaces/ISceneStack.h"
#include "mc/client/gui/CaretMeasureData.h"
#include "mc/client/gui/TextMeasureData.h"
#include "mc/deps/input/RectangleArea.h"
#include "mc/world/item/ItemTag.h"
#include "HandAdjustment.h"
#include "HandHistory.h"
#include "SliderText.h"
#include <cstdio>
#include <deque>

namespace punchy::editor {
using profiles::Target;
using profiles::Scope;
struct Held {
    std::string id, group;
    std::vector<std::string> tags;
};
inline std::string_view groupOf(std::string_view id) {
    if (id == "minecraft:air" || id.empty()) return "Empty hand";
    if (id.ends_with("_pickaxe")) return "Pickaxes";
    if (id.ends_with("_axe")) return "Axes";
    if (id.ends_with("_hoe")) return "Hoes";
    if (id.ends_with("_shovel")) return "Shovels";
    if (id.ends_with("_sword")) return "Swords";
    if (id.ends_with("_spear")) return "Spears";
    if (id.ends_with("_greatsword")) return "Greatswords";
    if (id.ends_with("_tachi")) return "Tachi";
    if (id.ends_with("_dagger")) return "Daggers";
    if (id.ends_with("_longsword")) return "Longswords";
    return id.substr(0,id.find(':'));
}
inline Held describe(ItemStack const& stack) {
    Held held;
    held.id=stack.isNull()?"minecraft:air":stack.getTypeName();
    held.group=groupOf(held.id);
    if (!stack.isNull() && stack.mItem)
        for (auto const& tag:*stack.mItem->mTags) held.tags.push_back(tag.getString());
    return held;
}
struct Panel {
    Held held[2];
    Target target{Target::Item};
    Scope scope{Scope::Item};
    bool off{},close{},error{},pressed{};
    std::uint64_t savedUntil{};
    int first{},drag{-1},selected{},rows{};
    float dragStart{},clickPitch{};
    History history;
    EditorKeys keys;
    ValueClick lastValue;
    SliderText typed;
    size_t tag{};
    float x{},y{},scale{1},width{},originX{};
    std::string_view key() const {
        auto const& h=held[off];
        if(scope==Scope::Tag) return h.tags.empty()?std::string_view{}:h.tags[tag%h.tags.size()];
        if(scope==Scope::Group) return h.group;
        if(scope==Scope::All) return "All items";
        return h.id;
    }
    int count() const {return target==Target::Item?10:7;}
    void resetScroll(){history.commit();typed.close();lastValue={};first=selected=0;tag=0;drag=-1;}
    void scroll(int by){
        if(by){typed.close();lastValue={};}
        first=std::clamp(first+by,0,std::max(0,count()-rows));
    }
    void set(int i,float value) {
        auto r=profiles::range(target,i);
        profiles::set(target,scope,key(),off,i,sliderValue(value,r));
    }
    void slide() {
        if(drag<0 || width<=22)return;
        auto r=profiles::range(target,drag);
        set(drag,std::lerp(r.min,r.max,std::clamp((x-originX-11)/(width-22),0.f,1.f)));
    }
    void finishDrag() {
        // StepSlider.onRelease clicks once only when the final value changed.
        if (drag>=0 && profiles::get(target,scope,key(),off)[drag]!=dragStart)
            clickPitch=1.6f;
        drag=-1;
    }
    void adjust(int code) {
        if(drag>=0 || !profiles::editable(target,scope,selected))return;
        auto value=profiles::get(target,scope,key(),off)[selected];
        history.begin(target,scope,key(),off,selected);
        set(selected,sliderKey(value,profiles::range(target,selected),code,keys.shift()));
        history.commit();
    }
    void finish(){finishDrag();history.commit();}
    void reset(int field=-1) {
        if(drag>=0)return;
        history.begin(target,scope,key(),off);
        profiles::reset(target,scope,key(),off,field);
        history.commit();
    }
    void openValue(){
        if(drag<0 && profiles::editable(target,scope,selected))
            typed.open(selected,profiles::get(target,scope,key(),off)[selected]);
    }
    void commitValue(){
        if(typed.closing)return;
        auto requested=typed.parse();
        if(!requested){typed.invalid=true;return;}
        int field=typed.field;
        auto bounds=profiles::range(target,field);
        float value=sliderValue(*requested,bounds);
        history.begin(target,scope,key(),off,field);
        bool ok=profiles::set(target,scope,key(),off,field,value);
        history.commit();
        if(!ok){typed.invalid=true;return;}
        double scalePerUnit=std::round(1./bounds.step);
        if(*requested<std::round(bounds.min*scalePerUnit)/scalePerUnit ||
           *requested>std::round(bounds.max*scalePerUnit)/scalePerUnit){
            typed.open(field,value);
            typed.closing=History::now()+300;
        }else typed.close();
    }
    void save(){
        if(drag>=0)finish();
        error=!profiles::save();
        if(!error){
            history.clear();
            savedUntil=History::now()+1400;
        }
    }
    void draw(UIRenderContext& ui,IClientInstance& client,float w,float h,bool click,bool right) {
        static constexpr char const* labels[]{"Offset X","Offset Y","Offset Z","Rotation X","Rotation Y","Rotation Z","Scale","Pivot X","Pivot Y","Pivot Z"};
        mce::Color border(.055f,.055f,.06f,1.f),bg(.245f,.245f,.255f,1.f),light(.84f,.84f,.86f,1.f),white(1.f,1.f,1.f,1.f),gold(1.f,.73f,.08f,1.f);
        // Leave the hand being edited visible.
        if(typed.closing && History::now()>=typed.closing)typed.close();
        if(right)lastValue={};
        width=std::min(236.f,w*.48f);
        originX=off ? w-width-4 : 0;
        auto a=width;
        auto hover=[&](float l,float t,float b,float d){return x>=originX+l && x<originX+l+b && y>=t && y<t+d;};
        float footer=(a-17)/3;
        bool pending=typed.field>=0;
        if(click && pending && (hover(9,h-21,footer,14) || hover(11+2*footer,h-21,footer,14))) {
            commitValue();
            if(typed.invalid || typed.closing)click=false;
        } else if(click || right) typed.close();
        auto box=[&](float l,float t,float b,float d,mce::Color c){
            l+=originX;
            RectangleArea area{l*scale,(l+b)*scale,t*scale,(t+d)*scale};
            ui.fillRectangle(area,c,1.f);
        };
        auto text=[&](float l,float t,float b,std::string s,mce::Color c,bool center=false){
            l+=originX;
            auto align=center?::ui::TextAlignment::Center : ::ui::TextAlignment::Left;
            ui.drawDebugText(RectangleArea{l*scale,(l+b)*scale,t*scale,(t+11)*scale},std::move(s),c,1.f,align,
              TextMeasureData{scale,0.f,false,false,false,align},CaretMeasureData{-1,false});
        };
        auto button=[&](float l,float t,float b,std::string name,bool active=false,bool available=true){
            bool hot=available&&hover(l,t,b,14);
            box(l,t,b,14,hot?white:border);
            box(l+1,t+1,b-2,12,active?gold:available?light:bg);
            text(l,t+3,b,std::move(name),available?border:light,true);
            if(hot && click && !active)clickPitch=1.f;
            return hot&&click;
        };
        box(4,4,a-4,h-8,border);box(5,5,a-6,h-10,bg);
        box(5,5,a-6,18,light);text(5,10,a-6,"HAND EDITOR",border,true);
        if(button(9,27,43,"Main",!off)&&off){off=false;scope=Scope::Item;target=held[off].id=="minecraft:air"?Target::Arm:Target::Item;resetScroll();}
        if(button(53,27,40,"Off",off)&&!off){off=true;scope=Scope::Item;target=held[off].id=="minecraft:air"?Target::Arm:Target::Item;resetScroll();}
        auto cfg=settings::read();
        bool line=fishing::editable(held[off].id,off,
            cfg->showArms && !cfg->blocked(held[off].id),fishing::lineHookReady.load()) &&
            ((cfg->items3D && fishing::tip.load()) || attachable::nativeTool(client,fishing::rod).line);
        if (!line && target==Target::Line) {target=Target::Item;resetScroll();}
        auto cell=(a-99)/(line?3:2);
        auto tab=[&](int i,Target t,std::string s,bool ok){
            if(button(96+i*cell,27,cell-1,s,target==t,ok)){
                target=t;if(t==Target::Line)scope=Scope::Item;
                resetScroll();
            }
        };
        tab(0,Target::Item,"Item",held[off].id!="minecraft:air");
        tab(1,Target::Arm,"Arm",true);
        if (line) tab(2,Target::Line,"Line",true);

        auto filter=[&](int i,Scope s,std::string name,bool ok){
            auto col=(a-15)/4;
            if(button(10+i*col,44,col-1,name,scope==s,ok)){
                if(scope==Scope::Tag&&s==scope){
                    ++tag;
                    if(held[off].tags.size()>1)clickPitch=1.f;
                }
                else {scope=s;resetScroll();}
            }
        };
        filter(0,Scope::Item,"Item",true);
        filter(1,Scope::Tag,"Tag",target!=Target::Line && !held[off].tags.empty());
        filter(2,Scope::Group,"Group",target!=Target::Line);
        filter(3,Scope::All,"All",target!=Target::Line);
        auto name=std::string(key());
        auto limit=size_t((a-20)/6);
        if(name.size()>limit)name="..."+name.substr(name.size()-limit+3);
        text(10,62,a-20,name,gold);
        rows=std::max(1,int((h-134)/24)); scroll(0);
        auto values=profiles::get(target,scope,key(),off);
        for(int j=0;j<rows&&first+j<count();++j){
            int i=j+first;
            float t=76+j*24.f;
            bool ok=profiles::editable(target,scope,i);
            bool hot=ok&&hover(9,t,a-18,23);
            if(hot && click && hover(a-61,t,52,11)){
                selected=i;
                if(lastValue.press(i,x,y))openValue();
            }else if(hot&&click){
                lastValue={};
                history.begin(target,scope,key(),off,i);
                dragStart=values[i];
                selected=drag=i;
                slide();
                if(!pressed)finish();
            }
            if(hot&&right)reset(i);
            auto r=profiles::range(target,i);
            char buf[32]; std::snprintf(buf,sizeof(buf),"%.3f",double(values[i]));
            text(11,t,a-73,labels[i],!ok?light:hot||i==selected?gold:white);
            if(typed.field==i){
                box(a-125,t-1,116,12,border);
                text(a-125,t,116,typed.visible(),typed.invalid||typed.closing?gold:white,true);
            }else text(a-61,t,52,buf,white,true);
            box(11,t+13,a-22,5,border);
            float pos=std::clamp((values[i]-r.min)/(r.max-r.min),0.f,1.f)*(a-22);
            if(ok)box(11+pos-2,t+11,4,9,hot?gold:light);
        }
        if(button(9,h-55,19,"<"))scroll(-rows);
        if(button(a-25,h-55,19,">"))scroll(rows);
        bool saved=!profiles::dirty() && savedUntil>History::now();
        text(31,h-52,a-59,error?"Save failed":saved?"Saved":std::to_string(first+1)+" - "+std::to_string(std::min(first+rows,count()))+" / "+std::to_string(count()),error?gold:white,true);
        if(button(9,h-38,50,"Reset"))reset();
        if(button(60,h-38,a-66,"Mirror to other hand")){
            history.begin(target,scope,key(),!off);
            profiles::mirror(target,scope,key(),off);
            history.commit();
        }
        bool dirty=profiles::dirty() || pending;
        if(button(9,h-21,footer,"Save",false,dirty))save();
        if(button(10+footer,h-21,footer,"Discard",false,dirty))close=true;
        if(button(11+2*footer,h-21,footer,"Done")){
            save();
            close=!error;
        }
        ui.flushText(0.f,std::nullopt);
    }
};

inline std::atomic<AbstractScene*> dialog{};
inline std::atomic_bool requested{},closing{};
inline std::mutex lock;
inline Panel panel;
// Mouse input can arrive between two UI draws. Retain both endpoints of
// short drags and the original target of a click, including at high DPI.
struct Pointer {
    int button;
    float x{-1.f},y{-1.f};
};
inline std::deque<Pointer> pointers;
inline Pointer samplePointer(int button){
    Pointer result{button};
    HWND window=GetForegroundWindow();
    DWORD pid{};
    GetWindowThreadProcessId(window,&pid);
    POINT point{};
    RECT rc{};
    if(pid==GetCurrentProcessId() && GetCursorPos(&point) && ScreenToClient(window,&point) &&
        GetClientRect(window,&rc) && rc.right>0 && rc.bottom>0 && PtInRect(&rc,point)){
        result.x=float(point.x)/rc.right;
        result.y=float(point.y)/rc.bottom;
    }
    return result;
}
inline ll::event::ListenerPtr uiListener,mouseListener;
inline bool available{},tickHook{},behindHook{},exitHook{};
inline auto stack(IClientInstance& c){
    return c.getSceneFactory().mUseClientInstanceStack?c.getClientSceneStack():c.getMainSceneStack();
}
// A paused editor may remain in the scene stack below Playback, another
// mod's settings, or a system dialog. Only the top scene owns input.
inline bool ownsInput(){
    auto scene=dialog.load();
    if(!scene || closing.load())return false;
    auto client=ll::service::getClientInstance();
    if(!client)return false;
    return stack(*client)->getTopScene()==scene;
}
inline void suspendInput(){
    std::lock_guard guard(lock);
    panel.keys={};
    panel.lastValue={};
    panel.pressed=false;
    pointers.clear();
    if(panel.drag>=0){
        panel.drag=-1;
        panel.history.commit();
    }
}
LL_TYPE_INSTANCE_HOOK(Behind,ll::memory::HookPriority::Normal,UIScene,&UIScene::$renderGameBehind,bool){
    return static_cast<AbstractScene*>(this)==dialog.load()||origin();
}
LL_TYPE_INSTANCE_HOOK(Exit,ll::memory::HookPriority::Normal,UIScene,&UIScene::$onScreenExit,
 void,bool pop,bool transition,std::shared_ptr<AbstractScene> next){
    auto me=static_cast<AbstractScene*>(this);
    if(pop&&dialog.compare_exchange_strong(me,nullptr)){
        profiles::cancel();
        closing=false;
    }
    origin(pop,transition,std::move(next));
}
LL_TYPE_INSTANCE_HOOK(Tick,ll::memory::HookPriority::Normal,LocalPlayer,&LocalPlayer::$normalTick,void){
    origin();
    if(!requested.exchange(false)||dialog.load()||!isAlive()||!mClient.getMouseGrabbed()||
        !mClient.isInGameInputEnabled()||unsigned(getClientSubId())!=0||!hasRuntimeID())return;
    if(epicModal())return;
    auto view=viewFor(0,getRuntimeID().rawID,mTickCount);
    if(view.owner==Owner::Combat||view.owner==Owner::Legacy||view.owner==Owner::Moves)return;
    auto page=mClient.getSceneFactory().createCommonDialogInfoScreen("Hand Editor","");
    if(!page)return;
    {
        std::lock_guard guard(lock);
        panel=Panel{};
        panel.held[0]=describe(getCarriedItem());
        panel.held[1]=describe(getOffhandSlot());
        if(getCarriedItem().isNull())panel.target=Target::Arm;
        pointers.clear();
    }
    closing=false;
    dialog=page.get();
    stack(mClient)->pushScreen(page,false);
}
inline bool key(int code,bool down,int shortcut){
    if(!dialog.load())return false;
    std::lock_guard guard(lock);
    auto edit=panel.keys.key(code,down);
    if(!down)return false;
    if(panel.typed.field>=0){
        if(code==VK_ESCAPE)panel.typed.close();
        else if(code==VK_RETURN)panel.commitValue();
        else panel.typed.key(code,panel.keys);
        return true;
    }
    if(edit!=EditorKeys::None){
        if(panel.drag>=0)panel.finish();
        panel.history.step(edit==EditorKeys::Redo);
        return true;
    }
    if(code==VK_ESCAPE||(shortcut&&code==shortcut))panel.close=true;
    if(code==VK_SPACE && code!=shortcut)panel.openValue();
    if(code==VK_RETURN){
        if(profiles::dirty())panel.clickPitch=1.f;
        panel.save();
    }
    if(code==VK_LEFT||code==VK_RIGHT||code==VK_HOME||code==VK_END||code==VK_PRIOR||code==VK_NEXT)
        panel.adjust(code);
    if(code==VK_UP||code==VK_DOWN){
        panel.selected=std::clamp(panel.selected+(code==VK_UP?-1:1),0,panel.count()-1);
        if(panel.selected<panel.first)panel.first=panel.selected;
        if(panel.selected>=panel.first+panel.rows)panel.scroll(1);
    }
    return true;
}
inline void mouse(ll::event::MouseInputEvent& e){
    if(!dialog.load())return;
    auto action=e.actionButtonId();
    if(action==0||action==7 || !ownsInput())return;
    std::lock_guard guard(lock);
    auto data=e.buttonData();
    if(action==4&&data)panel.scroll(data>0?-1:1);
    if(action==1 || (action==2 && data)){
        if(pointers.size()>=32)pointers.clear();
        pointers.push_back(samplePointer(data?action:0));
    }
    e.cancel();
}
inline void render(ll::event::BeforeUIRenderEvent& e){
    auto scene=dialog.load();
    if(!scene)return;
    auto& ui=e.uiRenderContext();
    if(stack(ui.mClient)->getTopScene()!=scene){suspendInput();return;}
    e.cancel();
    UIScene const& current=ui.mCurrentScene;
    if(static_cast<AbstractScene const*>(&current)!=scene)return;
    auto& view=e.screenView();
    auto size=view.mSize.get();
    bool close=false;
    float pitch{};
    {
        std::lock_guard guard(lock);
        if(size.x<100||size.y<80)close=true;
        else {
            panel.scale=std::min({size.x/400.f,size.y/244.f,1.25f});
            auto point=view.mPointerLocationPrevious.get();
            Pointer input{-1};
            if(!pointers.empty()){
                input=pointers.front();
                pointers.pop_front();
                if(input.button!=2)panel.pressed=input.button==1;
            }
            panel.x=(input.x>=0?input.x*size.x:point.x)/panel.scale;
            panel.y=(input.y>=0?input.y*size.y:point.y)/panel.scale;
            panel.slide();
            if(!panel.pressed && panel.drag>=0)panel.finish();
            panel.draw(ui,ui.mClient,size.x/panel.scale,size.y/panel.scale,input.button==1,input.button==2);
            close=panel.close;
            pitch=panel.clickPitch;
            panel.clickPitch=0;
        }
    }
    // Sound playback stays on the render thread, outside the input lock.
    if(pitch>0 && settings::read()->interfaceSounds) {
        try { ui.mClient.getSoundEngine()->playUI("random.click",.25f,pitch); }
        catch (...) {} // The editor also works with sound disabled.
    }
    if(close&&!closing.exchange(true))stack(ui.mClient)->schedulePopScreen(1);
}
inline bool start(std::filesystem::path const& dir){
    available=profiles::start(dir);
    if(!available)return true;
    behindHook=Behind::hook(true)==0;
    exitHook=Exit::hook(true)==0;
    tickHook=Tick::hook(true)==0;
    if(!(behindHook&&exitHook&&tickHook))return false;
    auto& bus=ll::event::EventBus::getInstance();
    uiListener=bus.emplaceListener<ll::event::BeforeUIRenderEvent>(render);
    mouseListener=bus.emplaceListener<ll::event::MouseInputEvent>(mouse,ll::event::EventPriority::Highest);
    return uiListener&&mouseListener;
}
inline bool stop(){
    requested=false;
    auto& bus=ll::event::EventBus::getInstance();
    if(uiListener&&bus.removeListener(uiListener))uiListener.reset();
    if(mouseListener&&bus.removeListener(mouseListener))mouseListener.reset();
    if(tickHook&&Tick::unhook())tickHook=false;
    if(exitHook&&Exit::unhook())exitHook=false;
    if(behindHook&&Behind::unhook())behindHook=false;
    dialog=nullptr;
    profiles::stop();
    return !uiListener&&!mouseListener&&!tickHook&&!exitHook&&!behindHook;
}
inline profiles::Pose resolve(profiles::Snapshot const& data,ItemStack const& item,bool off){
    auto id=item.isNull()?std::string{"minecraft:air"}:item.getTypeName();
    std::vector<std::string_view> tags;
    if(!item.isNull()&&item.mItem&&!data.scopes[size_t(Scope::Tag)].empty())
        for(auto const& tag:*item.mItem->mTags)tags.emplace_back(tag.getString());
    return data.resolve(id,off,groupOf(id),tags);
}
} // namespace punchy::editor
