#pragma once
#include "hud.h"
#include "diagnostics.h"

namespace bartender {
inline bool mouseEvent(gfx::Movie movie, const char* path, const char* name, int delta = 0) {
    Value type, event;
    if (!movie.string(type,name) || !movie.construct(event,"flash.events.MouseEvent",&type,1)) return false;
    if (delta && !event.put("delta",Value(delta))) return false;
    return movie.call(path,&event,1);
}

// PipboyMenu redirects its hints to the shared ButtonBarMenu. Use a
// private instance so the game's current button bindings are untouched.
struct HintBar {
    gfx::Movie movie;
    bool build(Value& bar) const {
        return movie.get("root.ButtonBarHolder_mc.ButtonHintBar_mc",bar) && bar.is(10) &&
               movie.set("root.bartender",bar) && movie.set("root.PromptMenuPanel_mc.visible",Value(false)) &&
               movie.set("root.ButtonBarHolder_mc.mouseChildren",Value(false)) &&
               movie.set("root.ButtonBarHolder_mc.visible",Value(true));
    }
    bool hint(const char* slot, const char* text, const char* key, int x) const {
        Value args[] = {{},{},{},{},Value(1),{}};
        args[5].type = 1; // null callback, the editor handles click vs drag
        Value data, button;
        Value platform[] = {Value(0),Value(false)};
        return movie.string(args[0],text) && movie.string(args[1],key) &&
               movie.string(args[2],"") && movie.string(args[3],"") &&
               movie.construct(data,"Shared.AS3.BSButtonHintData",args,6) &&
               movie.create(button,"Shared.AS3.BSButtonHint") &&
               movie.set(slot,button) && movie.set("root.btHint",button) &&
               movie.call("root.btGroup.addChild",&button,1) &&
               movie.call("root.btHint.SetPlatform",platform,2) &&
               movie.set("root.btHint.ButtonHintData",data) &&
               movie.call("root.btHint.redrawUIComponent") &&
               movie.set("root.btHint.x",Value(x));
    }
    bool populate() const {
        Value index(2), holder;
        Value platform[] = {Value(0),Value(false)};
        return movie.call("root.bartender.SetPlatform",platform,2) &&
               movie.invoke("root.bartender.getChildAt",holder,&index,1) && holder.is(10) &&
               movie.set("root.btGroup",holder) &&
               hint("root.btReset","RESET","R",0) &&
               hint("root.btElements","HUD ELEMENTS","H",int(Panel::extra)) &&
               movie.call("root.bartender.redrawUIComponent");
    }
    bool draw(const Editor& e, int& hover) const {
        auto r = e.panel.strip();
        Value yes(true);
        if (!movie.set("root.ButtonBarHolder_mc.x",Value(r.x+r.w*.5)) ||
            !movie.set("root.ButtonBarHolder_mc.y",Value(r.y+r.h)) ||
            !movie.call("root.bartender.UpdateBrackets",&yes,1)) return false;
        const int next = e.panel.dragging ? -1 : e.hoverAction;
        if (next != hover) {
            if (hover == Panel::clear) mouseEvent(movie,"root.btReset.dispatchEvent","mouseOut");
            if (hover == Panel::elements) mouseEvent(movie,"root.btElements.dispatchEvent","mouseOut");
            if (next == Panel::clear) mouseEvent(movie,"root.btReset.dispatchEvent","mouseOver");
            if (next == Panel::elements) mouseEvent(movie,"root.btElements.dispatchEvent","mouseOver");
            hover = next;
        }
        return true;
    }
};

// Use the game's OptionsList and SettingsOptionItem. It owns text, stepper
// arrows, selection, wheel scrolling, viewport limits and both chevrons.
struct SettingsList {
    gfx::Movie movie;
    bool build(Value& layer) const {
        // StartMenuBase registers these as siblings. Keep the stock frame
        // and the options list together on the same local shader target.
        Value list, frame;
        return movie.set("root.Menu_mc.visible",Value(false)) &&
               movie.get("root.Menu_mc.BackgroundAndBrackets_mc.LoadPanelBrackets_mc",frame) && frame.is(10) &&
               movie.get("root.Menu_mc.OptionsPanel_mc.Fader_mc.List_mc",list) && list.is(10) &&
               movie.create(layer,"flash.display.MovieClip") &&
               movie.set("root.bartender",layer) && movie.set("root.btList",list) && movie.set("root.btFrame",frame) &&
               movie.set("root.bartender.mouseChildren",Value(false)) &&
               movie.set("root.bartender.mouseEnabled",Value(false)) &&
               movie.call("root.addChild",&layer,1) && movie.call("root.bartender.addChild",&frame,1) &&
               movie.set("root.btFrame.visible",Value(true)) && movie.set("root.btFrame.alpha",Value(1)) &&
               movie.set("root.btFrame.x",Value(2)) && movie.set("root.btFrame.y",Value(1.5)) &&
               movie.call("root.bartender.addChild",&list,1) &&
               movie.set("root.btList.x",Value(16)) && movie.set("root.btList.y",Value(59));
    }
    bool populate(const Editor& e) const {
        static constexpr const char* names[] = {
            "Health","Radiation","Location","Action points","Ammo","Grenades",
            "Flashlight","Status effects","Compass","Critical meter","Subtitles",
            "Stealth","Enemy health","Reticle","Loot","Interaction prompt",
            "Experience","Quest updates","Messages","Dialogue"
        };
        static_assert(sizeof(names)/sizeof(*names)==count);
        Value values, no, yes, entries;
        if (!movie.array(values) || !movie.string(no,"NO") || !movie.string(yes,"YES") ||
            !values.append(no) || !values.append(yes) || !movie.array(entries)) return false;
        for (int i=0; i<count; ++i) {
            Value row, text;
            if (!movie.construct(row,nullptr) || !movie.string(text,names[i]) ||
                !row.put("text",text) || !row.put("ID",Value(1000+i)) ||
                !row.put("movieType",Value(1)) || !row.put("options",values) ||
                !row.put("value",Value(int(e.shown(i)))) || !entries.append(row)) return false;
        }
        Value platform[] = {Value(0),Value(false)};
        return movie.call("root.btList.SetPlatform",platform,2) &&
               movie.set("root.btList.allowWheelScrollNoSelectionChange",Value(true)) &&
               movie.set("root.btList.allowValueOverwrite",Value(true)) &&
               movie.set("root.btList.entryList",entries) && movie.call("root.btList.InvalidateData");
    }
    bool measure(Panel& p) const {
        Hud hud{movie};
        Value n;
        double shown;
        if (!movie.get("root.btList.itemsShown",n) || !n.numeric(shown) || shown < 1 || shown > count) return false;
        auto local = [&](const char* path, Rect& r) {
            if (!hud.bounds(path,r)) return false;
            r.x -= p.list.x; r.y -= p.list.y;
            return true;
        };
        for (auto& row : p.rows) row = {};
        for (int i=0; i<int(shown); ++i) {
            Value index(i), row, id;
            double item;
            if (!movie.invoke("root.btList.GetClipByIndex",row,&index,1) || !row.is(10) ||
                !movie.set("root.btRow",row) || !movie.get("root.btRow.itemIndex",id) ||
                !id.numeric(item) || item < 0 || item >= count ||
                !local("root.btRow.getBounds",p.rows[int(item)])) return false;
        }
        p.up = p.down = {};
        if (movie.flag("root.btList.ScrollUp.visible") && !local("root.btList.ScrollUp.getBounds",p.up)) return false;
        if (movie.flag("root.btList.ScrollDown.visible") && !local("root.btList.ScrollDown.getBounds",p.down)) return false;
        return true;
    }
    bool press(int index, bool expected) const {
        Value value;
        double current;
        return movie.set("root.btList.selectedIndex",Value(index)) &&
               movie.call("root.btList.onListItemPressed") &&
               movie.get("root.btList.selectedEntry.value",value) &&
               value.numeric(current) && current == int(expected);
    }
    bool keyEvent(int key, bool down) const {
        Value args[] = {{},Value(true),Value(false),Value(0),Value(key)};
        Value event;
        return movie.string(args[0],down ? "keyDown" : "keyUp") &&
               movie.construct(event,"flash.events.KeyboardEvent",args,5) &&
               movie.call(down ? "root.btList.onKeyDown" : "root.btList.onKeyUp",&event,1);
    }
    bool navigate(Editor& e, U32& displayed) const {
        Panel& p = e.panel;
        const int key = p.key;
        p.key = 0;
        const bool initial = e.hoverRow < 0 || !p.rows[e.hoverRow].valid();
        if (initial) e.hoverRow = p.firstRow();
        if (e.hoverRow < 0 || !movie.set("root.btList.selectedIndex",Value(e.hoverRow))) return false;
        const bool step = key == vkLeft || key == vkRight;
        if (!key || (initial && !step)) return true;
        if (step && !e.items[e.hoverRow].measured) return true;
        Value selected;
        double row;
        if (!keyEvent(key,true) || !keyEvent(key,false) ||
            !movie.get("root.btList.selectedIndex",selected) || !selected.numeric(row) ||
            row < 0 || row >= count || row != int(row)) return false;
        e.hoverRow = int(row);
        if (!p.rows[e.hoverRow].valid() && !measure(p)) return false;
        if (step) {
            Value result;
            double current;
            if (!movie.get("root.btList.selectedEntry.value",result) ||
                !result.numeric(current) || (current != 0 && current != 1)) return false;
            if (bool(current) != e.shown(e.hoverRow)) {
                p.change = e.hoverRow;
                p.value = bool(current);
                displayed ^= bit(e.hoverRow);
                sound("UIMenuOK");
            }
        }
        return true;
    }
    bool draw(Editor& e, bool opened, U32& displayed, int& hover) const {
        Panel& p = e.panel;
        if (!movie.set("root.bartender.x",Value(p.list.x)) ||
            !movie.set("root.bartender.y",Value(p.list.y))) return false;
        U32 checked = 0;
        for (int i=0;i<count;++i) if (e.shown(i)) checked |= bit(i);
        // Let a single click advance the stock stepper in place. External
        // HUD changes may affect several entries at once and need a full sync.
        int index = p.activation;
        p.activation = -1;
        const bool stepped = !opened && index >= 0 && (checked ^ displayed) == bit(index) &&
                             press(index,e.shown(index));
        const bool refresh = !stepped && checked != displayed;
        if (refresh && !populate(e)) { logEvent("Settings entries unavailable"); return false; }
        displayed = checked;
        const int first = p.firstRow();
        const bool scroll = p.wheel || p.arrow;
        while (p.wheel) {
            int step = p.wheel > 0 ? 1 : -1;
            if (!mouseEvent(movie,"root.btList.onMouseWheel","mouseWheel",step)) return false;
            p.wheel -= step;
        }
        if (p.arrow) {
            const char* path = p.arrow == Panel::earlier ? "root.btList.ScrollUp.dispatchEvent" :
                                                          "root.btList.ScrollDown.dispatchEvent";
            p.arrow = 0;
            if (!mouseEvent(movie,path,"click")) return false;
        }
        if ((opened || refresh || scroll) && !measure(p)) { logEvent("Settings rows unavailable"); return false; }
        if (p.keyboard && !navigate(e,displayed)) {
            // Leave the mouse usable if a replacement movie does not
            // expose the stock key handlers. Reconcile partial key events.
            logEvent("Settings keyboard unavailable");
            p.clearInput();
            if (!populate(e) || !measure(p)) return false;
        }
        if (!p.keyboard) {
            int hit = p.dragging ? -1 : p.hit(e.cursorX,e.cursorY,true);
            e.hoverRow = hit >= 0 && e.items[hit].measured ? hit : -1;
            if (!movie.set("root.btList.selectedIndex",Value(e.hoverRow))) return false;
        }
        if (!opened && !p.held && index < 0 &&
            (scroll ? first != p.firstRow() : e.hoverRow >= 0 && hover != e.hoverRow))
            sound("UIMenuFocus");
        hover = e.hoverRow;
        return true;
    }
};
}
