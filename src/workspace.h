#pragma once
#include "hud.h"

namespace bartender {
// Only numbers cross the HUD and dialogue movies.
// A frame can arrive before or after the cursor moved, so keep bounds
// relative to the original registration point, independent of the offset.
struct Remote {
    Widget live;
    Rect box;
    double x, y, sx, sy;
    bool ready, interactive;

    void capture(const Widget& w) {
        double f = w.shown.factor();
        sx = w.scaleX; sy = w.scaleY;
        x = w.groupX+sx*(w.localX-w.shown.x);
        y = w.groupY+sy*(w.localY-w.shown.y);
        box = {(w.extent.x-x-sx*w.shown.x)/f,(w.extent.y-y-sy*w.shown.y)/f,
               w.extent.w/f,w.extent.h/f};
        ready = box.valid();
    }
    bool project(Widget& w) const {
        // Use the keyboard wheel's initial footprint until its showButton
        // timelines settle and the private movie reports the real bounds.
        const Rect r = ready ? box : listPreview ? replyListBox :
                       w.sampleBounds.valid() ? w.sampleBounds : replyWheelBox;
        w.scaleX = ready ? sx : 1;
        w.scaleY = ready ? sy : 1;
        w.groupX = ready ? x : 640;
        w.groupY = ready ? y : 468;
        // A wide live page may have been temporarily fitted to the screen.
        // Project that fitted position until a new pointer command arrives.
        if (ready && w.shown == live.saved) w.shown = live.shown;
        if (!ready) {
            // A position saved for the wheel may put the wider sample
            // beyond an edge. Fit the display without rewriting the INI.
            double k = w.shown.factor();
            Rect sample{w.groupX+w.shown.x+k*r.x,w.groupY+w.shown.y+k*r.y,k*r.w,k*r.h};
            w.shown = w.move(w.shown,sample,0,0);
        }
        w.localX = w.shown.x;
        w.localY = w.shown.y;
        double f = w.shown.factor();
        w.grip = w.extent = {w.groupX+w.scaleX*w.localX+f*r.x,w.groupY+w.scaleY*w.localY+f*r.y,
                            f*r.w,f*r.h};
        w.present = ready;
        return true;
    }

    void repliesFrame(Hud& ui, bool editing, bool hidden, Offset offset) {
        ready = false;
        const bool active = interactive = ui.choices(live.concealed);
        if (live.concealed || (active && hidden)) ui.hide(replies,live,active && hidden);
        if (!active) {
            if (!ui.fading && live.shown.moved()) ui.position(replies,live,{});
            return;
        }
        live.saved = offset;
        if (offset.moved()) ui.fit(live);
        else if (live.shown.moved()) ui.position(replies,live,{});
        if (editing && ui.measure(replies,live)) capture(live);
    }

};

struct Workspace : Hud {
    Remote& choicesPage;
    bool position(int i, Widget& w, Offset offset) const {
        if (i != replies) return Hud::position(i,w,offset);
        w.shown = offset;
        return true;
    }
    void hide(int i, Widget& w, bool conceal) const {
        if (i != replies) Hud::hide(i,w,conceal);
    }
    void fit(Widget& w) const { w.shown = w.saved; }
    bool measure(int i, Widget& w) const {
        return i == replies ? choicesPage.project(w) : Hud::measure(i,w);
    }
};
}
