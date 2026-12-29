#include "ShortcutInput.h"
#include <cassert>
#include <cstdio>

using punchy::ShortcutInput;
using Keys=ShortcutInput::Keys;
constexpr Keys standard{'I','J',0,'P'};

void cycle(Keys keys,int index) {
    int key=keys[index];
    unsigned mask=1u<<index;
    ShortcutInput input;
    assert(!input.frame(keys,1,0,false));
    // Modifier down, action down, modifier up, auto-repeat, action up.
    assert(!input.event(keys,key,true,true,false));
    assert(!input.frame(keys,1,mask,true));
    for(int i=0;i<5;++i) {
        assert(!input.event(keys,key,true,false,false));
        assert(!input.frame(keys,1,mask,false));
    }
    assert(!input.event(keys,key,false,false,false));
    assert(!input.frame(keys,1,0,false));
    // Reverse release order, both releases before the next render.
    assert(!input.event(keys,key,true,true,false));
    assert(!input.event(keys,key,false,true,false));
    assert(!input.frame(keys,1,0,false));
    // A real unmodified press must work immediately after that chord.
    bool editor=mask==ShortcutInput::editor;
    assert(input.event(keys,key,true,false,false)==editor);
    assert(!input.event(keys,key,true,false,false));
    unsigned inspect=editor?0:mask;
    assert(input.frame(keys,1,mask,false)==inspect);
    assert(input.frame(keys,1,mask,false)==inspect);
    assert(!input.event(keys,key,false,false,false));
    assert(!input.frame(keys,1,0,false));
    // Polling cannot start a key consumed by another listener.
    assert(!input.frame(keys,1,mask,true));
    assert(!input.frame(keys,1,mask,false));
    assert(!input.event(keys,key,true,false,false));
    assert(!input.frame(keys,1,0,false));
    // A short press must survive a complete down/up between renders.
    assert(input.event(keys,key,true,false,false)==editor);
    assert(!input.event(keys,key,false,false,false));
    assert(input.frame(keys,1,0,false)==inspect);
    assert(!input.frame(keys,1,0,false));
    // Do not manufacture a press when focus returns or the local player changes.
    assert(!input.frame(keys,0,mask,false));
    assert(!input.frame(keys,1,mask,false));
    assert(!input.event(keys,key,true,false,false));
    assert(!input.frame(keys,2,mask,false));
    assert(!input.event(keys,key,true,false,false));
    assert(!input.frame(keys,2,mask,false));
    assert(!input.event(keys,key,false,false,false));
    assert(!input.frame(keys,2,0,false));
    assert(input.event(keys,key,true,false,false)==editor);
    assert(!input.frame(keys,3,0,false));
}
int main() {
    int total{};
    for(int code=1;code<=123;++code) {
        if(!((code>='A'&&code<='Z') || (code>=96&&code<=105) || code>=120))continue;
        for(int i=0;i<4;++i) {
            Keys keys{};
            keys[i]=code;
            cycle(keys,i);
            ++total;
        }
    }
    assert(total==160);
    ShortcutInput input;
    input.frame(standard,1,0,false);
    assert(!input.event(standard,0,true,false,false));
    assert(!input.event(standard,'G',true,false,false));
    assert(!input.frame(standard,1,0,false));
    input.event(standard,'I',true,false,false);
    Keys other{'J','I','P','R'};
    assert(!input.frame(other,1,2,false));
    assert(!input.event(other,'I',true,false,false));
    assert(!input.frame(other,1,2,false));
    input.event(other,'I',false,false,false);
    input.event(other,'I',true,false,false);
    assert(input.frame(other,1,2,false)==ShortcutInput::classic);
    input.event(other,'P',true,false,false);
    assert(input.frame(other,1,6,false)==(ShortcutInput::classic|ShortcutInput::rework));
    // Modal shortcut closes only on a distinct press. Repeats do not reopen.
    assert(input.event(other,'R',true,false,false));
    assert(!input.frame(other,0,8,false));
    assert(!input.event(other,'R',true,false,true));
    assert(!input.event(other,'R',false,false,true));
    assert(!input.event(other,'R',true,true,true));
    assert(!input.event(other,'R',true,false,true));
    input.event(other,'R',false,false,true);
    assert(input.event(other,'R',true,false,true));
    assert(!input.frame(other,1,8,false));
    assert(!input.event(other,'R',true,false,false));
    assert(!input.frame({},0,0,false));
    std::printf("PASS %d remaps, chords, fast taps, repeat, modal, focus and owner changes\n",total);
}
