#pragma once
#include "HandHistory.h"
#include <charconv>
#include <optional>
#include <deque>

namespace punchy::editor {
// Java Row opens the value editor only on a double click inside the
// value cell. Distances are in scaled UI coordinates, never screen pixels.
struct ValueClick {
    int last{-1};
    float x{},y{};
    std::uint64_t at{};
    bool press(int field,float px,float py,std::uint64_t stamp=History::now()) {
        bool twice=field==last && stamp-at<=300 && std::abs(px-x)<=3 && std::abs(py-y)<=3;
        last=twice?-1:field; x=px;y=py;at=stamp;
        return twice;
    }
};

struct SliderText {
    static constexpr std::size_t limit=16;
    std::string text;
    // Java TextField undo is separate from whole-pose history. It never
    // restores a prior selection or changes the pose until Enter.
    std::deque<std::string> history;
    void replace(std::size_t lo,std::size_t hi,char c=0) {
        if((c && (hi-lo!=1 || text[lo]!=c)) || (!c && hi>lo)) {
            if(history.size()==50)history.pop_front();
            history.emplace_back(text);
            if(c)text.replace(lo,hi-lo,1,c);
            else text.erase(lo,hi-lo);
        }
        caret=anchor=lo+std::size_t(c!=0);
        invalid=false;
    }
    std::size_t anchor{},caret{};
    int field{-1};
    bool invalid{};
    std::uint64_t closing{};

    void close() noexcept { field=-1;invalid=false;closing=0; }
    void open(int index,float current) {
        history.clear();
        char buf[32]{};
        auto result=std::to_chars(buf,buf+sizeof(buf),current,std::chars_format::fixed,3);
        text.assign(buf,result.ptr);
        while(text.ends_with('0'))text.pop_back();
        if(text.ends_with('.'))text.pop_back();
        if(text=="-0")text="0";
        anchor=0;caret=text.size();field=index;invalid=false;closing=0;
    }
    std::string visible() const {
        auto shown=text;
        if(anchor==caret)shown.insert(caret,"|");
        else {
            shown.insert(std::max(anchor,caret),"]");
            shown.insert(std::min(anchor,caret),"[");
        }
        return shown;
    }
    std::optional<double> parse() const {
        // Format.decimal accepts a decimal comma or point in any locale.
        auto s=text;
        std::replace(s.begin(),s.end(),',','.');
        if(s.empty())return {};
        auto first=s.data(),end=first+s.size();
        if(*first=='+' && (++first==end || *first=='-' || *first=='+'))return {};
        double v{};
        auto r=std::from_chars(first,end,v);
        if(r.ec!=std::errc{} || r.ptr!=end || !std::isfinite(v))return {};
        return v;
    }
    void key(int code,EditorKeys const& held) {
        if(closing)return;
        if(held.ctrl()) {
            if(code=='A'){anchor=0;caret=text.size();return;}
            if(code=='Z' && !held.shift() && !history.empty()){
                text=std::move(history.back());
                history.pop_back();
                anchor=caret=std::min(caret,text.size());
                invalid=false;
                return;
            }
            // Accepted numeric strings have no whitespace, so a Ctrl
            // word boundary is the beginning or end of the field.
            if(code==0x25)code=0x24;
            if(code==0x27)code=0x23;
            if(code!=0x24 && code!=0x23 && code!=0x08 && code!=0x2e)return;
        }
        auto lo=std::min(anchor,caret),hi=std::max(anchor,caret);
        if(code==0x24||code==0x23||code==0x25||code==0x27) {
            if(code==0x24)caret=0;
            else if(code==0x23)caret=text.size();
            else if(hi!=lo && !held.shift())caret=code==0x25?lo:hi;
            else if(code==0x25){if(caret)--caret;}
            else if(caret<text.size())++caret;
            if(!held.shift())anchor=caret;
            return;
        }
        if(code==0x08 || code==0x2e) {
            if(lo==hi) {
                if(code==0x08 && lo)lo=held.ctrl()?0:lo-1;
                if(code==0x2e && hi<text.size())hi=held.ctrl()?text.size():hi+1;
            }
            replace(lo,hi);
            return;
        }
        char c{};
        if(code>='0' && code<='9' && !held.shift())c=char(code);
        else if(code>=0x60 && code<=0x69)c=char('0'+code-0x60);
        else if(code==0x6d || code==0xbd)c='-';
        else if(code==0x6b || code==0xbb)c='+';
        else if(code==0x6e || code==0xbe)c='.';
        else if(code==0xbc)c=',';
        else if(code=='E')c='e';
        if(!c || (lo==hi && text.size()>=limit))return;
        replace(lo,hi,c);
    }
};
} // namespace punchy::editor
