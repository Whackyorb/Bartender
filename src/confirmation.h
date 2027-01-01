#pragma once
#include "hud.h"

namespace bartender {
// A private instance of the installed MessageBoxMenu. The movie lays out
// the question, entries and frame. Bartender owns the paused input stream
// and never adds an answer to the game's global message box queue.
struct Confirmation {
    gfx::Movie movie;

    bool populate() const {
        Value options;
        if (!movie.array(options)) return false;
        const char* labels[] = {"Yes","No"};
        for (auto text : labels) {
            Value answer, label;
            if (!movie.construct(answer,nullptr) || !movie.string(label,text) ||
                !answer.put("text",label) || !options.append(answer)) return false;
        }
        return movie.set("root.Menu_mc.mouseChildren",Value(false)) &&
               movie.set("root.Menu_mc.mouseEnabled",Value(false)) &&
               movie.text("root.Menu_mc.bodyText",resetQuestion) &&
               movie.set("root.Menu_mc.buttonArray",options) &&
               movie.call("root.Menu_mc.InvalidateMenu") &&
               movie.set("root.Menu_mc.BGRectBlack_mc.visible",Value(true)) &&
               movie.set("root.Menu_mc.BGRectBlack_mc.alpha",Value(.85)) &&
               movie.set("root.Menu_mc.visible",Value(true));
    }

    bool measure(Editor& e) const {
        Hud hud{movie};
        Rect rows[2]{};
        for (int i=0; i<2; ++i) {
            Value index(i), clip;
            if (!movie.invoke("root.Menu_mc.List_mc.GetClipByIndex",clip,&index,1) ||
                !clip.is(10) || !movie.set("root.btRow",clip) ||
                !hud.bounds("root.btRow.getBounds",rows[i]) || !Hud::onScreen(rows[i])) return false;
        }
        if (rows[1].y < rows[0].y+rows[0].h) return false;
        e.answers[0] = rows[0];
        e.answers[1] = rows[1];
        return true;
    }
};
}
