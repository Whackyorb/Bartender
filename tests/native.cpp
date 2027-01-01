#include "input.h"
#include "layout.h"
#include "runtime.h"
#include <cassert>
#include <cstring>
#include <fstream>
#include <iostream>
#include <vector>

using namespace bartender;
constexpr Screen hud = Screen::hud, dialogue = Screen::dialogue, none = Screen::none;

static void controls() {
    Input input{};
    Mouse m{};
    Keyboard k{};
    for (U32 n=0; n<2048; ++n) {
        Input::setKeys(k,n);
        assert(Input::keys(k)==n);
    }
    constexpr Byte chord = 1 | Input::b, esc = Input::esc;
    m.now = 1;
    m.dx = 66;
    m.wheel = -120;
    assert(!input.keyboard(0,hud) && !input.mouse(m));
    assert(m.dx == 66 && m.now == 1 && m.wheel == -120 && !input.sample(hud));

    // Keys begun in other menus and B by itself pass through.
    assert(input.keyboard(1,none) == 1);
    assert(input.keyboard(chord,hud) == chord && !input.sample(hud));
    assert(input.keyboard(0,hud) == 0);
    assert(input.keyboard(Input::b,hud) == Input::b);
    assert(!input.keyboard(0,hud));
    assert(input.keyboard(esc,hud)==esc);
    input.keyboard(0,hud);

    assert(input.keyboard(Input::leftKey,hud)==Input::leftKey);
    assert(input.keyboard(Input::rightKey,hud)==Input::rightKey);
    assert(input.keyboard(Input::reset,hud)==Input::reset);
    assert(input.keyboard(Input::h,hud)==Input::h);
    assert(!input.keyboard(0,hud));
    // Standalone Ctrl cannot start editing or capture a click.
    assert(!input.keyboard(1,hud) && !input.keyboard(1,hud));
    assert(!input.mouse(m) && m.now && m.dx && !input.sample(hud));
    assert(input.keyboard(0,hud)==1 && !input.keyboard(0,hud));

    // One toggle per B press, even with both modifiers held.
    assert(!input.keyboard(2,hud) && !input.keyboard(2|Input::b,hud));
    assert(!input.keyboard(3|Input::b,hud) && input.sample(hud)>0);
    assert(!input.keyboard(0,hud) && input.sample(hud)>0);
    assert(!input.keyboard(Input::reset,hud) && (input.sample(hud)&(1<<29)));
    assert(!input.keyboard(0,hud) && !(input.sample(hud)&(1<<29)));
    assert(!input.keyboard(Input::h,hud) && (input.sample(hud) & (1<<24)));
    assert(!input.keyboard(0,hud) && !(input.sample(hud) & (1<<24)));
    assert(!input.keyboard(esc,hud,true) && (input.sample(hud)&(1<<25)));
    assert(!input.keyboard(esc,hud,false) && input.owner == hud);
    assert(!input.keyboard(Input::up,hud,true) && (input.sample(hud)&(1<<26)));
    assert(!input.keyboard(Input::downKey,hud,true) && (input.sample(hud)&(1<<27)));
    assert(!input.keyboard(Input::leftKey,hud) && (input.sample(hud)&(1u<<30)));
    assert(!input.keyboard(Input::rightKey,hud) && (input.sample(hud)&(1u<<31)));
    assert(input.sample(hud)!=cancelled);
    assert(!input.keyboard(Input::enter,hud,true) && (input.sample(hud)&(1<<28)));
    assert(!input.keyboard(0,hud));
    m = {};
    m.dx = 40; m.dy = -21; m.now = 1; m.wheel = 60;
    assert(input.mouse(m)==0);
    assert(!m.dx && !m.dy && !m.now && !m.wheel && m.cursorX == -1 && m.cursorY == -1);
    assert(input.sample(hud) == ((1<<23) | (1<<21) | (349<<11) | 660));
    assert(!input.sample(dialogue));
    m.wheel = 180;
    assert(input.mouse(m)==2 && !input.mouse(m));
    m.wheel = -120;
    assert(input.mouse(m)==-1);
    m.now = 1;
    input.mouse(m);
    assert(!input.keyboard(esc,hud) && !input.sample(hud));
    assert(!input.keyboard(esc,hud)); // Esc stays masked until physical release
    m.now = 1; m.dx = -5;
    input.mouse(m);
    assert(!m.now && m.dx == -5);
    input.mouse(m);
    m.now = 1;
    input.mouse(m);
    assert(m.now == 1);

    input.keyboard(0,dialogue);
    assert(!input.keyboard(chord,dialogue) && input.sample(dialogue)>0);
    assert(!input.keyboard(1,dialogue));
    m.now = 2; m.dx = INT32_MAX; m.dy = INT32_MIN;
    input.mouse(m);
    assert(input.sample(dialogue) == ((1<<23) | (2<<21) | 1279));
    assert(!input.keyboard(chord,dialogue) && !input.sample(dialogue));
    assert(!input.keyboard(Input::b,dialogue) && !input.keyboard(0,dialogue));
    input.mouse(m);
    // Losing eligibility cancels, a held chord cannot re-open the editor.
    assert(!input.keyboard(chord,hud) && input.sample(hud)>0);
    assert(!input.keyboard(chord,none) && input.sample(hud)==cancelled);
    assert(!input.keyboard(chord,dialogue) && input.sample(dialogue)==cancelled);
    input.keyboard(0,hud);
    input.keyboard(chord,hud);
    m.now = m.previous = 1;
    input.mouse(m);
    assert(m.now == 1 && !(input.sample(hud) & (1<<21)));
    assert(!input.keyboard(0,hud) && input.sample(hud)>0);
    assert(!input.keyboard(0,dialogue) && input.sample(hud)==cancelled);
}

static void settings() {
    for (int x : {-4095, -1280, -1, 0, 1, 51, 120, 4095}) {
        Offset value{x, -x};
        char text[16];
        value.format(text);
        auto result = Offset::parse(text);
        assert(result.x == x && result.y == -x);
        assert(result == value && result.moved() == (x != 0));
    }
    for (int zoom : {-50,-5,0,5,100}) {
        Offset value{-4095,-4095,zoom};
        char text[16];
        value.format(text);
        assert(Offset::parse(text)==value);
    }
    assert(Offset::parse("0,0,125").zoom==25);
    assert(!Offset::parse("2,3").zoom);
    for (const char* s : {"4,2,","1,2,49","2,3,201","1,2,75,","1", ",", "1,", "", "0,8x", "0,-4096", "1,4096", "--1,42", "99999999999,1"})
        assert(!Offset::parse(s).moved());
}

static U32 read32(const Byte* p) {
    U32 n;
    std::memcpy(&n,p,sizeof(n));
    return n;
}

static void audit(const char* exe) {
    std::ifstream file(exe,std::ios::binary);
    assert(file && "Provide a path to Fallout4.exe");
    Byte header[4096];
    file.read(reinterpret_cast<char*>(header),sizeof(header));
    assert(file && !std::memcmp(header,"MZ",2));
    const auto pe = read32(header + 0x3c);
    assert(pe < 2048 && !std::memcmp(header+pe,"PE\0\0",4));
    const auto sections = read32(header+pe+4) >> 16;
    const auto table = pe+24+(read32(header+pe+20) & 65535);
    assert(table + sections*40 <= sizeof(header));
    std::vector<Byte> image(0x2800000);
    for (U32 i=0; i<sections; i++) {
        auto* s = header + table + 40*i;
        U32 addr = read32(s+12), size = read32(s+16);
        if (addr >= image.size()) continue;
        file.seekg(read32(s+20));
        file.read(reinterpret_cast<char*>(image.data()+addr),std::min(size_t(size),image.size()-addr));
        assert(file);
    }
    // Rebase only the two absolute pointers checked by the plugin.
    for (auto rva : {keyboardSlot, mouseSlot}) {
        uintptr_t address;
        std::memcpy(&address,image.data()+rva,sizeof(address));
        assert(address >= 0x140000000 && address < 0x140000000+image.size());
        auto* actual = image.data() + (address - 0x140000000);
        std::memcpy(image.data()+rva,&actual,sizeof(actual));
    }
    assert(compatible(image.data()) && matches(image.data(),hudSignatures) && matches(image.data(),paletteSignatures) && matches(image.data(),warningSignatures));
    assert(matches(image.data(),listSignatures));
    assert(matches(image.data(),maskSignatures));
    assert(supportsMultipliers(image.data()));
    image[enableMultipliers] = 0xe8;
    assert(!supportsMultipliers(image.data()));
    image[enableMultipliers] = 0xe9;
    assert(supportsMultipliers(image.data()));
    image[enableMultipliers+5] ^= 1;
    assert(!supportsMultipliers(image.data()) && compatible(image.data()));
    assert(matches(image.data(),soundSignatures));
    image[playUISound] ^= 1;
    assert(!matches(image.data(),soundSignatures) && compatible(image.data()));
    image[gfxPushBack] ^= 1;
    assert(!matches(image.data(),listSignatures) && compatible(image.data()));
    image[setHUDColor] ^= 1;
    assert(!matches(image.data(),hudSignatures) && compatible(image.data()));
    image[mousePoll] ^= 1;
    assert(!compatible(image.data()));
    std::cout << "Runtime signatures and both device slots match.\n";
}

int main(int argc, char** argv) {
    if (argc == 2) audit(argv[1]);
    else {
        controls();
        settings();
        std::cout << "Control capture, release ordering, cancellation, reset shortcut and layout parsing passed.\n";
    }
}
