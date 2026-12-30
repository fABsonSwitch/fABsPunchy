#pragma once
#include "HandHistory.h"
#include <charconv>
#include <optional>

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
    std::size_t anchor{},caret{};
    int field{-1};
    bool invalid{};
    std::uint64_t closing{};

    void close() noexcept { field=-1;invalid=false;closing=0; }
    void open(int index,float current) {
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
            if(code=='A'){anchor=0;caret=text.size();}
            return;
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
                if(code==0x08 && lo)--lo;
                if(code==0x2e && hi<text.size())++hi;
            }
            text.erase(lo,hi-lo);
            caret=anchor=lo;invalid=false;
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
        text.replace(lo,hi-lo,1,c);caret=anchor=lo+1;invalid=false;
    }
};
} // namespace punchy::editor
