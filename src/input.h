#pragma once
#include <stddef.h>
#include <stdint.h>

namespace bartender {
using Byte = uint8_t;
using U32 = uint32_t;
enum class Screen { none, hud, dialogue };

// The device manager polls the keyboard, then the mouse. Each poll copies
// "now" to "previous" itself. Only mask the current sample during that call.
struct Keyboard {
    Byte reserved[0x70], previous[256], now[256];
};
struct Mouse {
    Byte reserved[0x70], previous, now;
    int16_t wheel;
    int32_t dx, dy, cursorX, cursorY;
};
static_assert(offsetof(Keyboard, now) == 0x170 && sizeof(Keyboard) == 0x270);
static_assert(offsetof(Mouse, dx) == 0x74 && offsetof(Mouse, cursorY) == 0x80);

constexpr int leftCtrl = 0xa2, rightCtrl = 0xa3, keyB = 0x42, keyH = 0x48, keyR = 0x52, escape = 0x1b;
constexpr U32 cancelled = UINT32_MAX;
constexpr int vkLeft = 0x25, vkUp = 0x26, vkRight = 0x27, vkDown = 0x28;

struct Input {
    Screen owner;
    int x, y, remainder;
    U32 physical, blocked, standalone;
    Byte swallowed;
    bool aborted;
    static constexpr U32 ctrl = 3, b = 4, esc = 8, h = 16, up = 32, downKey = 64, enter = 128, reset = 256;
    static constexpr U32 leftKey = 512, rightKey = 1024;

    static U32 keys(const Keyboard& k) {
        return (k.now[leftCtrl] ? 1 : 0) | (k.now[rightCtrl] ? 2 : 0) |
               (k.now[keyB] ? b : 0) | (k.now[escape] ? esc : 0) | (k.now[keyH] ? h : 0) |
               (k.now[vkUp] ? up : 0) | (k.now[vkDown] ? downKey : 0) | (k.now[0x0d] ? enter : 0) |
               (k.now[vkLeft] ? leftKey : 0) | (k.now[vkRight] ? rightKey : 0) |
               (k.now[keyR] ? reset : 0);
    }
    static void setKeys(Keyboard& k, U32 bits) {
        k.now[leftCtrl] = bits & 1;
        k.now[rightCtrl] = (bits >> 1) & 1;
        k.now[keyB] = (bits & b) != 0;
        k.now[escape] = (bits & esc) != 0;
        k.now[keyH] = (bits & h) != 0;
        k.now[vkUp] = (bits & up) != 0;
        k.now[vkDown] = (bits & downKey) != 0;
        k.now[vkLeft] = (bits & leftKey) != 0;
        k.now[vkRight] = (bits & rightKey) != 0;
        k.now[0x0d] = (bits & enter) != 0;
        k.now[keyR] = (bits & reset) != 0;
    }

    U32 keyboard(U32 keys, Screen allowed, bool modal = false) {
        const U32 down = keys & ~physical;
        const bool editing = owner != Screen::none;
        blocked &= keys;
        // Defer an eligible standalone Ctrl until release so the chord
        // never also toggles sneak. Leave keys begun in other menus alone.
        if ((down & ctrl) && !(physical & ctrl) && (editing || allowed != Screen::none)) {
            if (!editing) standalone = down & ctrl;
            blocked |= keys & ctrl;
        }
        if (blocked & ctrl || standalone) blocked |= keys & ctrl;
        bool toggle = (down & b) && (keys & ctrl) && (blocked & ctrl);
        if (editing) {
            blocked |= keys & ~(h|reset);
            blocked |= down & (h|reset);
            if (allowed != owner || (!modal && (down & esc)) || toggle) {
                aborted = allowed != owner;
                owner = Screen::none;
            }
        } else if (toggle && allowed != Screen::none && !(keys & esc) && !swallowed) {
            owner = allowed;
            blocked |= keys & ~(h|reset);
            standalone = 0;
            aborted = false;
            x = 1280;
            y = 720;
            remainder = 0;
        }
        U32 output = keys & ~blocked;
        if (allowed == Screen::none || editing) standalone = 0;
        if (!(keys & ctrl)) {
            output |= standalone;
            standalone = 0;
        }
        physical = keys;
        return output;
    }

    static int move(int position, int32_t delta, int extent) {
        const int64_t next = int64_t(position) + delta;
        return next < 0 ? 0 : next >= extent ? extent-1 : int(next);
    }

    int mouse(Mouse& m) {
        int steps = 0;
        swallowed &= m.now;
        if (owner != Screen::none) {
            // Don't synthesize a gameplay click when closing during a drag.
            swallowed |= m.now & ~m.previous;
            x = move(x, m.dx, 2560);
            y = move(y, m.dy, 1440);
            // BSPCMouseDevice receives signed raw WHEEL_DELTA units.
            remainder += m.wheel;
            steps = remainder / 120;
            remainder %= 120;
            m.dx = m.dy = m.wheel = 0;
            m.cursorX = m.cursorY = -1;
        }
        m.now &= ~swallowed;
        return steps;
    }

    U32 sample(Screen screen) const {
        if (aborted) return cancelled;
        if (owner == Screen::none || owner != screen) return 0;
        return ((blocked & (up|downKey|enter|reset|leftKey|rightKey)) << 21) | ((blocked & esc) ? 1<<25 : 0) |
               ((blocked & h) ? 1<<24 : 0) | (1 << 23) | ((swallowed & 3) << 21) | ((y/2) << 11) | (x/2);
    }
};
}
