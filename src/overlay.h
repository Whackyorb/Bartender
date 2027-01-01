#pragma once
#include "editor.h"
#include "scaleform.h"

namespace bartender {
// The flat cursor, HUD strip and HUD list each use a private movie. Neither
// HUDMenu nor DialogueMenu gets an extra display child or shader target.
struct Overlay {
    gfx::Movie movie;
    using Value = gfx::Value;
    // The movie root tints the artwork and stock cursor together.
    static constexpr int ink = 0x080808, bright = 0xffffff, dim = 0xbcbcbc;
    static constexpr int warning = 0, question = 1, yes = 2, no = 3, fields = 4;

    static void path(char* out, int index, const char* suffix) {
        const char* prefix = "root.bartender.t";
        while (*prefix) *out++ = *prefix++;
        *out++ = char('0'+index/10);
        *out++ = char('0'+index%10);
        do { *out++ = *suffix; } while (*suffix++);
    }
    bool property(int i, const char* name, const Value& v) const {
        char key[64];
        path(key,i,name);
        return movie.set(key,v);
    }
    bool field(int i) const {
        Value v;
        return movie.create(v,"flash.text.TextField") && property(i,"",v) &&
               property(i,".visible",Value(false)) && property(i,".selectable",Value(false)) &&
               property(i,".mouseEnabled",Value(false)) && movie.call("root.bartender.addChild",&v,1);
    }
    bool build() const {
        Value layer[] = {{},Value(0)};
        if (!movie.clip("root.Cursor_mc") || !movie.create(layer[0],"flash.display.MovieClip") ||
            !movie.set("root.bartender",layer[0]) ||
            !movie.set("root.bartender.mouseChildren",Value(false)) ||
            !movie.set("root.bartender.mouseEnabled",Value(false))) return false;
        for (int i=0; i<fields; ++i) if (!field(i)) return false;
        // Keep the stock cursor above every editor control.
        return movie.call("root.addChildAt",layer,2);
    }
    bool cursor(int x, int y) const {
        return movie.set("root.Cursor_mc.x",Value(x)) && movie.set("root.Cursor_mc.y",Value(y));
    }
    template<size_t N>
    bool bars(const Rect (&rects)[N], int colour, double opacity=1) const {
        Value fill[] = {Value(colour),Value(opacity)};
        if (!movie.call("root.bartender.graphics.beginFill",fill,2)) return false;
        for (auto& b : rects) {
            Value box[] = {Value(b.x),Value(b.y),Value(b.w),Value(b.h)};
            if (!movie.call("root.bartender.graphics.drawRect",box,4)) return false;
        }
        return movie.call("root.bartender.graphics.endFill");
    }
    bool paint(Rect b, int colour, double opacity=1) const {
        return bars({b},colour,opacity);
    }
    bool label(int index, Rect r, const char* text, int colour) const {
        char key[64], html[192], *out = html;
        const char* parts[] = {"<p align='center'>",
            "<font face='$MAIN_Font' size='19'>",text,"</font></p>"};
        for (auto part : parts)
            while (*part && out < html+sizeof(html)-1) *out++ = *part++;
        *out = 0;
        path(key,index,".htmlText");
        return property(index,".x",Value(r.x)) && property(index,".y",Value(r.y+(r.h-26)/2)) &&
               property(index,".width",Value(r.w)) && property(index,".height",Value(27)) &&
               movie.text(key,html) && property(index,".textColor",Value(colour)) &&
               property(index,".visible",Value(true));
    }

    bool brackets(Rect r, bool hot) const {
        if (!r.valid()) return true;
        // A single narrow stroke with a small down-right shadow on the flat layer.
        const double l = limit(rounded(r.x)-3,0,1275);
        const double t = limit(rounded(r.y)-3,0,715);
        const double right = limit(rounded(r.x+r.w)+3,l+5,1280);
        const double bottom = limit(rounded(r.y+r.h)+3,t+5,720);
        const double length = limit((right-l < bottom-t ? right-l : bottom-t)*.35,2,10.5);
        const double stroke = 1.4;
        for (int side=0; side<2; ++side) {
            for (int edge=0; edge<2; ++edge) {
                double x = side ? right-stroke : l, y = edge ? bottom-stroke : t;
                double hx = side ? right-length : l, vy = edge ? bottom-length : t+stroke;
                if (!bars({{hx+1,y+1,length,stroke},
                    {x+1,vy+1,stroke,length-stroke}},0,.9)) return false;
                if (!bars({{hx,y,length,stroke},{x,vy,stroke,length-stroke}},hot ? bright : dim)) return false;
            }
        }
        return true;
    }

    // If the stock message box cannot populate, the already running
    // cursor movie can still show the question without another menu load.
    bool confirm(Editor& e) const {
        const Rect choices[] = {{415,348,450,36},{415,391,450,36}};
        if (!paint({368,264,544,192},bright) || !paint({371,267,538,186},ink) ||
            !label(question,{380,284,520,36},resetQuestion,bright)) return false;
        for (int i=0;i<2;++i) {
            const bool selected = i == e.selectedAnswer;
            if (selected && !paint({604,choices[i].y+2,72,32},bright)) return false;
            if (!label(yes+i,choices[i],i ? "No" : "Yes",selected ? ink : bright)) return false;
        }
        e.answers[0] = choices[0];
        e.answers[1] = choices[1];
        return true;
    }

    bool draw(Editor& e) const {
        if (!movie.call("root.bartender.graphics.clear")) return false;
        for (int i=0;i<fields;++i) if (!property(i,".visible",Value(false))) return false;
        if (e.confirmReset) return !e.backupPrompt || confirm(e);
        if (e.active >= 0) {
            if (e.guideX >= 0 && !paint({double(rounded(e.guideX)),0,1,720},bright,.68)) return false;
            if (e.guideY >= 0 && !paint({0,double(rounded(e.guideY)),1280,1},bright,.68)) return false;
        }
        if (!e.list) {
            for (int i=e.first; i<e.end; ++i) {
                if (!e.shown(i) || (e.hot != i && !e.sample(i))) continue;
                if (!brackets(e.items[i].extent,e.hot == i)) return false;
            }
        }
        if (e.error && (!paint({934,4,282,26},ink,.85) ||
            !label(warning,{934,4,282,26},"Could not save Bartender.ini",bright))) return false;
        return true;
    }
};
}
