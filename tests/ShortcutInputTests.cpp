#include "ShortcutInput.h"
#include <algorithm>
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
void orderedKeys() {
    // The modifier was delivered by Bedrock. The OS poll is already clear.
    constexpr int mods[]{0x10,0x11,0x12,0x5b,0x5c,0xa0,0xa1,0xa2,0xa3,0xa4,0xa5};
    for(int mod:mods) for(int key:std::array<int,10>{'P','K','L','M','I','J','U','Y','N',0x78}) {
        for(bool upFirst:{false,true}) for(int slot=0;slot<4;++slot) {
            Keys keys{};
            keys[slot]=key;
            unsigned bit=1u<<slot;
            ShortcutInput input;
            input.frame(keys,1,0,false);
            assert(!input.event(keys,mod,true,true,false));
            assert(!input.event(keys,key,true,false,false));
            if (upFirst) {
                input.event(keys,mod,false,false,false);
                assert(!input.event(keys,key,true,false,false)); // repeat
                input.event(keys,key,false,false,false);
            } else {
                input.event(keys,key,false,false,false);
                input.event(keys,mod,false,false,false);
            }
            assert(!input.frame(keys,1,0,false));
            assert(input.event(keys,key,true,false,false)==(slot==3));
            assert(input.frame(keys,1,bit,false)==(slot==3?0:bit));
        }
    }
    for(int other:std::array<int,14>{'K','L','M','N','Y','U','G','F',0x30,0x74,0x75,0x76,0x77,0x78}) {
        ShortcutInput input;
        input.frame(standard,1,0,false);
        assert(!input.event(standard,other,true,false,false));
        assert(!input.frame(standard,1,0,false));
    }
    for(bool editorFirst:{false,true}) {
        ShortcutInput input;
        input.frame(standard,1,0,false);
        if (!editorFirst) input.event(standard,'I',true,false,false);
        assert(input.event(standard,'P',true,false,false));
        if (editorFirst) input.event(standard,'I',true,false,false);
        assert(!input.frame(standard,1,9,false));
        assert(!input.frame(standard,1,1,false));
    }
    ShortcutInput input;
    input.frame(standard,1,0,false);
    input.event(standard,0xa2,true,false,false); // left Ctrl
    input.event(standard,0xa3,true,false,false); // right Ctrl
    input.event(standard,0xa2,false,false,false);
    assert(!input.event(standard,'P',true,false,false));
    input.event(standard,'P',false,false,false);
    input.event(standard,0x11,false,false,false); // generic release
    assert(input.event(standard,'P',true,false,false));
    input.event(standard,0x11,true,false,false);
    input.frame(standard,0,0,false); // release lost on focus change
    input.frame(standard,1,0,false);
    assert(input.event(standard,'P',true,false,false));
    std::puts("PASS 880 event-only modifier chords, unrelated defaults, dual Ctrl, simultaneous editor and inspection");
}
void simultaneousKeys() {
    // K, L and M belong to other clients. Exercise every order, both
    // without modifiers and with an event-only Ctrl chord.
    std::array<int,4> keys{'K','L','M','P'};
    int attempts{};
    do {
        for (bool ctrl:{false,true}) {
            ShortcutInput input;
            input.frame(standard,1,0,false);
            if (ctrl) input.event(standard,0x11,true,false,false);
            for (int key:keys)
                assert(input.event(standard,key,true,false,false)==(!ctrl && key=='P'));
            assert(!input.frame(standard,1,8,false));
            if (ctrl) input.event(standard,0x11,false,false,false);
            for (int key:keys) {
                assert(!input.event(standard,key,true,false,false));
                assert(!input.event(standard,key,false,false,false));
            }
            assert(!input.frame(standard,1,0,false));
            assert(input.event(standard,'P',true,false,false));
            ++attempts;
        }
    } while (std::next_permutation(keys.begin(),keys.end()));
    assert(attempts==48);
    std::puts("PASS 48 simultaneous P K L M sequences, Ctrl and plain, including repeats");
}
void numpad() {
    for(int i=0;i<4;++i) for(int key=0x60;key<=0x69;++key) {
        ShortcutInput input;
        Keys keys{};
        keys[i]=key;
        unsigned bit=1u<<i;
        bool reserved=key!=0x60;
        assert(ShortcutInput::hasLookKey(keys)==reserved);
        input.frame(keys,1,0,false,true);
        assert(input.event(keys,key,true,false,false)==(!reserved && i==3));
        assert(input.frame(keys,1,bit,false,true)==(!reserved && i!=3 ? bit : 0));
        assert(!input.frame(keys,1,bit,false,false));
        assert(!input.event(keys,key,true,false,false)); // no trigger until release
        input.event(keys,key,false,false,false);
        assert(input.event(keys,key,true,false,false)==(i==3));
        assert(input.frame(keys,1,bit,false)==(i==3 ? 0 : bit));
    }
    std::puts("PASS 40 numpad assignments across keyboard modes without changing saved keys");
}
int main() {
    orderedKeys();
    simultaneousKeys();
    numpad();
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
