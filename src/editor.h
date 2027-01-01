#pragma once
#include "input.h"
#include "layout.h"

namespace bartender {
// Play the game's named UI descriptors on the movie thread. No audio files
// or menu sound settings are owned by the editor.
inline void (*menuSound)(const char*);
inline void sound(const char* name) { if (menuSound) menuSound(name); }

inline double limit(double n, double low, double high) {
    return n < low ? low : n > high ? high : n;
}
inline int rounded(double n) { return int(n < 0 ? n-0.5 : n+0.5); }
struct Rect {
    double x, y, w, h;
    bool valid() const { return w > 0 && h > 0 && w <= 4096 && h <= 4096; }
    bool contains(double px, double py) const {
        return px >= x && py >= y && px < x+w && py < y+h;
    }
    Rect intersect(Rect b) const {
        const double l = x > b.x ? x : b.x, t = y > b.y ? y : b.y;
        return {l,t,(x+w < b.x+b.w ? x+w : b.x+b.w)-l,(y+h < b.y+b.h ? y+h : b.y+b.h)-t};
    }
    bool differs(Rect b) const {
        auto changed = [](double n) { return n > .1 || n < -.1; };
        return changed(x-b.x) || changed(y-b.y) || changed(w-b.w) || changed(h-b.h);
    }
    Rect include(Rect b) const {
        if (!b.valid()) return *this;
        if (!valid()) return b;
        double l = x < b.x ? x : b.x, t = y < b.y ? y : b.y;
        return {l,t,(x+w > b.x+b.w ? x+w : b.x+b.w)-l,(y+h > b.y+b.h ? y+h : b.y+b.h)-t};
    }
};

// Paths match the controls under HUDMenu::AddHUDObject. The custom grips
// separate overlapping elements such as the compass and subtitles.
struct Control {
    const char *key, *parent, *path;
    struct { int16_t x, y, w, h; } grip; // integral hints, measured bounds stay double
    const char *second, *third;
};
#define ITEM(group,clip) "root." group "_mc", "root." group "_mc." clip "_mc"
inline constexpr Control controls[] = {
    {"Health",ITEM("LeftMeters","HPMeter"),{},nullptr,nullptr},
    {"Radiation",ITEM("LeftMeters","RadsMeter"),{-143,-26,163,31},nullptr,nullptr},
    {"Location",ITEM("LeftMeters","LocationText"),{},nullptr,nullptr},
    {"ActionPoints",ITEM("RightMeters","ActionPointMeter"),{},"root.RightMeters_mc.FatigueWarning_mc",nullptr},
    {"Ammo",ITEM("RightMeters","AmmoCount"),{},nullptr,nullptr},
    {"Grenades",ITEM("RightMeters","ExplosiveAmmoCount"),{},nullptr,nullptr},
    {"Light",ITEM("RightMeters","FlashLightWidget"),{},nullptr,nullptr},
    {"Effects",ITEM("RightMeters","HUDActiveEffectsWidget"),{},nullptr,nullptr},
    {"Compass",ITEM("BottomCenterGroup","CompassWidget"),{-180,-27,360,51},nullptr,nullptr},
    {"Critical",ITEM("BottomCenterGroup","CritMeter"),{},nullptr,nullptr},
    {"Subtitles",ITEM("BottomCenterGroup","SubtitleText"),{-275,-120,550,57},nullptr,nullptr},
    {"Stealth",ITEM("TopCenterGroup","StealthMeter"),{},nullptr,nullptr},
    {"Enemy",ITEM("TopCenterGroup","EnemyHealthMeter"),{},nullptr,nullptr},
    {"Crosshair",ITEM("CenterGroup","HUDCrosshair"),{},nullptr,nullptr},
    {"Loot",ITEM("CenterGroup","QuickContainerWidget"),{-135,-36,270,115},nullptr,nullptr},
    {"Prompt",ITEM("CenterGroup","RolloverWidget"),{-162,-46,325,106},nullptr,nullptr},
    {"Experience",ITEM("HUDNotificationsGroup","XPMeter"),{},nullptr,nullptr},
    {"Quests",ITEM("HUDNotificationsGroup","QuestUpdates"),{0,0,500,60},
        "root.HUDNotificationsGroup_mc.ObjectiveUpdates_mc","root.HUDNotificationsGroup_mc.QuestVaultBoy_mc"},
    {"Messages",ITEM("HUDNotificationsGroup","Messages"),{0,-41,330,130},
        "root.HUDNotificationsGroup_mc.TutorialText_mc","root.HUDNotificationsGroup_mc.PromptMessageHolder_mc"},
    // Dialogue bounds come from the active response buttons only.
    {"Dialogue","root.Menu_mc","root.Menu_mc.FadeHolder_mc",{},nullptr,nullptr}
};
#undef ITEM
constexpr int count = sizeof(controls)/sizeof(controls[0]), replies = count-1;

constexpr int radiation = 1, grenades = 5, flashlight = 6, effects = 7, compassBar = 8, captions = 10,
              enemy = 12, loot = 14, quests = 17, messages = 18;
constexpr U32 bit(int i) { return 1u<<i; }
// Centre on the full hint strip, then shift just enough to fit the viewport.
struct Panel {
    static constexpr Rect home{1032,32,176,32};
    // The hint labels extend about five units below the 32-unit brackets.
    static constexpr double width = 372, height = 310, gap = 6;
    static constexpr int elements = -2, margin = -3, clear = -4, earlier = -5, later = -6;
    static constexpr double extra = 112;
    Rect strip() const { return {button.x-extra,button.y,button.w+extra,button.h}; }
    Rect resetButton() const { return {button.x-extra,button.y,extra,button.h}; }
    Rect button, list, startButton, startList;
    Offset saved;
    // Rectangles relative to the stock list travel with its drag anchor.
    Rect rows[count], up, down;
    int wheel, arrow, activation;
    // Only the Settings movie operates the list. The live HUD consumes
    // the resulting row and value on its next advance.
    int key, change, repeat;
    U32 nextRepeat;
    bool keyboard, value;
    int pressX, pressY, pressed;
    bool held, dragging;

    int firstRow() const {
        for (int i=0;i<count;++i) if (rows[i].valid()) return i;
        return -1;
    }
    void clearInput() {
        wheel = arrow = key = repeat = 0;
        activation = change = -1;
        keyboard = false;
    }
    bool navigate(int buttons, int down, U32 now) {
        // Arrow presses arrive in the editor sample one bit below their
        // device masks. Only vertical movement repeats while held.
        constexpr int vertical = (Input::up|Input::downKey)>>1;
        constexpr int horizontal = (Input::leftKey|Input::rightKey)>>1;
        int press = down & (vertical|horizontal);
        if (!(buttons & repeat)) repeat = 0;
        if (press) {
            repeat = press & vertical;
            nextRepeat = now+350;
        } else if (repeat && int32_t(now-nextRepeat) >= 0) {
            press = repeat;
            nextRepeat = now+90;
        } else return false;
        if (press & (press-1)) { repeat = 0; return false; }
        key = press == (Input::up>>1) ? vkUp : press == (Input::downKey>>1) ? vkDown :
              press == (Input::leftKey>>1) ? vkLeft : vkRight;
        keyboard = true;
        return true;
    }
    void layout() {
        const Rect bar = strip();
        // At least one of the two vertical placements always fits.
        static_assert(2*(height+gap)+home.h <= 718-2);
        const double below = bar.y+bar.h+gap;
        list = {limit(bar.x+(bar.w-width)*.5,2,1278-width),
                below+height <= 718 ? below : bar.y-gap-height,width,height};
    }
    void reset(Offset offset) {
        held = dragging = false;
        clearInput();
        for (auto& row : rows) row = {};
        up = down = {};
        saved = offset;
        button = home;
        button.x = limit(home.x+offset.x,2+extra,1278-home.w);
        button.y = limit(home.y+offset.y,2,718-home.h);
        layout();
    }
    Rect row(int i) const {
        Rect r = rows[i];
        r.x += list.x; r.y += list.y;
        return r;
    }
    int hit(int x, int y, bool open) const {
        if (button.contains(x,y)) return elements;
        if (resetButton().contains(x,y)) return clear;
        if (open && list.contains(x,y)) {
            if (up.contains(x-list.x,y-list.y)) return earlier;
            if (down.contains(x-list.x,y-list.y)) return later;
            for (int i=0;i<count;++i) if (row(i).contains(x,y)) return i;
            return margin; // margin, draggable but never selects a row
        }
        return -1;
    }
    void begin(int x, int y, int hit) {
        held = true;
        dragging = false;
        pressed = hit;
        pressX = x; pressY = y;
        startButton = button;
        startList = list;
    }
    void move(int x, int y, bool open) {
        const int dx = x-pressX, dy = y-pressY;
        if (!dragging && dx*dx+dy*dy < 16) return;
        dragging = true;
        Rect bounds{startButton.x-extra,startButton.y,startButton.w+extra,startButton.h};
        if (open) bounds = bounds.include(startList);
        double sx = limit(dx,2-bounds.x,1278-bounds.x-bounds.w);
        double sy = limit(dy,2-bounds.y,718-bounds.y-bounds.h);
        button.x = startButton.x+sx; button.y = startButton.y+sy;
        list.x = startList.x+sx; list.y = startList.y+sy;
    }
    template<class UI>
    void commit(UI& ui, bool& error) {
        Offset next{rounded(button.x-home.x),rounded(button.y-home.y)};
        if (!(next == saved)) {
            error = !ui.save(count,next);
            if (error) reset(saved);
            else saved = next;
        }
    }
    template<class UI>
    void finish(UI& ui, bool save, bool& error) {
        held = false;
        if (!save) reset(saved);
        else if (dragging) commit(ui,error);
        dragging = false;
    }
};

struct Axis {
    double base, last;
    bool applied;
    double target(double live, double delta) {
        // A game-driven reposition on one axis starts a new baseline there.
        if (!applied || live-last > 0.055 || last-live > 0.055) base = live;
        return base + delta;
    }
    void remember(double n, double delta) { last = n; applied = delta != 0; }
    double scaled(double live, Offset offset) {
        target(live,0);
        return offset.zoom ? base*(100+offset.zoom)/100 : base;
    }
};

struct Binding { Axis x, y, sx, sy; };
struct Widget {
    Binding clips[3];
    Offset saved, shown;
    Rect grip, extent, sampleBounds;
    double scaleX, scaleY, groupX, groupY, localX, localY;
    bool measured, present;

    Byte concealed; // bit per companion clip actually hidden by the editor

    Offset move(Offset start, Rect area, double dx, double dy) const {
        if (area.w > 1280 || area.h > 720) area = grip;
        const int x = start.x + rounded(limit(dx,-area.x,1280-area.x-area.w)/scaleX);
        const int y = start.y + rounded(limit(dy,-area.y,720-area.y-area.h)/scaleY);
        return Offset::valid(x) && Offset::valid(y) ? Offset{x,y,start.zoom} : start;
    }

    int fitZoom(int requested) const {
        // Test in the current coordinate space so a resized page can
        // recover its preferred size without changing its saved settings.
        double percent = 100+requested;
        const double current = 100+shown.zoom;
        if (extent.w*percent > 1280*current) percent = 1280*current/extent.w;
        if (extent.h*percent > 720*current) percent = 720*current/extent.h;
        return int(limit(percent+.0001,100+Offset::minimum,100+Offset::maximum))-100;
    }

    Offset resize(int steps, int x, int y) const {
        Offset next = shown;
        next.zoom = int(limit(shown.zoom+double(steps)*Offset::step,Offset::minimum,Offset::maximum));
        next.zoom = fitZoom(next.zoom);
        if (next.zoom == shown.zoom) return shown;
        const double ratio = next.factor()/shown.factor();
        const double ax = groupX+scaleX*localX, ay = groupY+scaleY*localY;
        // Keep the point under the cursor fixed, including when a reply
        // holder has its registration point far outside the visible list.
        const Rect box{ax+(extent.x-ax)*ratio, ay+(extent.y-ay)*ratio,
                       extent.w*ratio, extent.h*ratio};
        return move(next,box,(x-ax)*(1-ratio),(y-ay)*(1-ratio));
    }
};

// Find the closest alignment in movie units independently on each axis.
// Recompute from the raw drag origin so the mouse can pull free of a line.
struct Snap {
    double line = -1, delta = 0, distance = 4.001;
    void consider(double point, double target, double screen) {
        if (target < 0 || target > screen) return;
        double d = target-point, gap = d < 0 ? -d : d;
        if (gap < distance) { distance = gap; line = target; delta = d; }
    }
    void align(double start, double span, double other, double length, double screen) {
        for (int i=0;i<3;++i)
            for (int j=0;j<3;++j)
                consider(start+i*span*.5,other+j*length*.5,screen);
    }
};

inline constexpr const char* resetQuestion = "Reset all HUD positions and sizes?";

struct Editor {
    Widget items[count];
    Panel panel;
    int first, end, active, prior, hot, startX, startY;
    Rect area;
    Offset origin, preview;
    int cursorX, cursorY, hoverRow;
    U32 revision, previews, hidden;
    bool visible, failed, error, dirty, list;
    bool confirmReset, backupPrompt;
    int hoverAction;
    // The dialog movie exports measured row rectangles, never GFx handles.
    Rect answers[2];
    int selectedAnswer, pressedAnswer;
    U32 waitingFrames;
    void requestReset() {
        if (!confirmReset) sound("UIMenuPopUpGeneric");
        panel.clearInput();
        list = backupPrompt = false;
        confirmReset = dirty = true;
        answers[0] = answers[1] = {};
        waitingFrames = 0;
        selectedAnswer = 1;
        pressedAnswer = hoverRow = hoverAction = -1;
    }
    void fallbackPrompt() {
        if (!confirmReset || backupPrompt) return;
        requestReset();
        backupPrompt = true;
        ++revision;
    }
    void dismissPrompt() {
        confirmReset = backupPrompt = false;
        answers[0] = answers[1] = {};
        pressedAnswer = hoverAction = -1;
        dirty = true;
    }
    bool promptReady() const { return answers[0].valid() && answers[1].valid(); }
    template<class UI>
    void answer(UI& ui, int buttons, int down, bool moved) {
        const int hit = answers[0].contains(cursorX,cursorY) ? 0 :
                        answers[1].contains(cursorX,cursorY) ? 1 : -1;
        int choice = -1;
        if (down & (2|8)) choice = 1; // right-click or Escape
        else if (promptReady()) {
            const int before = selectedAnswer;
            if (hit >= 0 && (moved || (down & 1))) selectedAnswer = hit;
            if (down & 16) selectedAnswer = 0;
            if (down & 32) selectedAnswer = 1;
            if (before != selectedAnswer) {
                dirty = true;
                if (!(down & (1|64))) sound("UIMenuFocus");
            }
            if (down & 1) pressedAnswer = hit;
            if (!(buttons & 1)) {
                if (pressedAnswer == hit) choice = hit;
                pressedAnswer = -1;
                if (down & 64) choice = selectedAnswer;
            }
        }
        if (choice < 0) return;
        sound(choice == 0 ? "UIMenuOK" : "UIMenuCancel");
        dismissPrompt();
        if (choice == 0) resetLayout(ui);
    }
    double guideX, guideY;
    void align(double& dx, double& dy) {
        Snap x,y;
        for (int i=0; i<3; ++i) {
            if (dx) x.consider(area.x+dx+area.w*i*.5,640,1280);
            if (dy) y.consider(area.y+dy+area.h*i*.5,360,720);
        }
        for (int i=first; i<end; ++i) {
            if (i == active || !shown(i)) continue;
            const auto r = items[i].extent.intersect({0,0,1280,720});
            if (!r.valid()) continue;
            if (dx) x.align(area.x+dx,area.w,r.x,r.w,1280);
            if (dy) y.align(area.y+dy,area.h,r.y,r.h,720);
        }
        if (x.line >= 0 && area.x+dx+x.delta >= 0 && area.x+dx+x.delta+area.w <= 1280)
            dx += x.delta;
        else x.line = -1;
        if (y.line >= 0 && area.y+dy+y.delta >= 0 && area.y+dy+y.delta+area.h <= 720)
            dy += y.delta;
        else y.line = -1;
        if (guideX != x.line || guideY != y.line) dirty = true;
        guideX = x.line; guideY = y.line;
    }

    bool sample(int i) const { return (previews & (1u << i)) != 0; }
    U32 missing() const {
        U32 mask = 0;
        if (visible && previews)
            for (int i=first; i<end; ++i)
                if (sample(i) && shown(i) && !items[i].present) mask |= 1u << i;
        return mask;
    }
    bool shown(int i) const { return !(hidden & (1u<<i)) && items[i].measured && (items[i].present || sample(i)); }

    void reset(Screen screen, Offset panelOffset = {}) {
        panel.reset(panelOffset);
        first = screen == Screen::hud ? 0 : replies;
        end = screen == Screen::hud ? replies : count;
        active = hot = hoverAction = -1;
        guideX = guideY = -1;
        backupPrompt = confirmReset = false;
        prior = 0;
        visible = failed = error = list = false;
        hoverRow = -1;
        previews = hidden = revision = 0;
        dirty = true;
        for (int i = first; i < end; ++i) items[i] = {};
    }

    int pick(int x, int y) const {
        int best = -1;
        double smallest = 1e9;
        for (int i = first; i < end; ++i) {
            const auto& w = items[i];
            if (!shown(i)) continue;
            if (sample(i) && w.grip.contains(x,y)) return i;
            if (w.grip.contains(x,y) && w.grip.w*w.grip.h < smallest) {
                best = i;
                smallest = w.grip.w*w.grip.h;
            }
        }
        return best;
    }

    template<class UI>
    void commit(UI& ui, int i, Offset value) {
        auto& w = items[i];
        if (!(w.saved == value)) {
            error = !ui.save(i, value);
            if (!error) w.saved = value;
            else {
                w.measured = ui.position(i,w,w.saved) && ui.measure(i,w);
            }
        }
        dirty = true;
    }

    template<class UI>
    void restore(UI& ui) {
        hidden = 0;
        for (int i=first; i<end; ++i) {
            auto& w = items[i];
            if (w.concealed) ui.hide(i,w,false);
            w.sampleBounds = {};
        }
    }

    template<class UI>
    void toggle(UI& ui, int i) {
        auto& w = items[i];
        U32 bit = 1u<<i;
        if (shown(i)) {
            previews &= ~bit;
            if (w.present) {
                hidden |= bit;
                ui.hide(i,w,true);
            }
        } else {
            if (hidden & bit) {
                hidden &= ~bit;
                ui.hide(i,w,false);
                w.measured = ui.measure(i,w);
            }
            if (!w.present) previews |= bit;
        }
        w.sampleBounds = {};
    }

    template<class UI>
    void resetLayout(UI& ui) {
        // Persist only changed controls. Preserve the previous transform
        // for any individual write which fails.
        bool failedWrite = false;
        for (int i=first; i<end; ++i) {
            auto& w = items[i];
            if (!w.saved.moved() && !w.shown.moved()) continue;
            commit(ui,i,{});
            failedWrite |= error;
            if (w.measured && ui.position(i,w,w.saved)) w.measured = ui.measure(i,w);
        }
        error = failedWrite;
        confirmReset = false;
    }

    void toggleList(bool keyboard) {
        list = !list;
        panel.clearInput();
        panel.keyboard = keyboard && list;
        hoverRow = -1;
        if (list) panel.layout();
        sound(list ? "UIMenuOK" : "UIMenuCancel");
        dirty = true;
    }
    template<class UI>
    bool menuInput(UI& ui, int x, int y, int buttons, int down, int steps, U32 now = 0) {
        if (active >= 0) return false;
        if (list && panel.change >= 0) {
            int i = panel.change;
            panel.change = -1;
            if (items[i].measured && shown(i) != panel.value) toggle(ui,i);
            dirty = true;
        }
        const int hit = panel.hit(x,y,list);
        const bool consume = list || hit != -1 || panel.held;
        if (steps || (buttons & 3)) {
            panel.keyboard = false;
            panel.repeat = panel.key = 0;
        }
        if (list && !panel.held && steps && !(buttons & 3)) {
            panel.wheel = int(limit(panel.wheel+double(steps),-count,count));
            dirty = true;
            return true;
        }
        if (panel.held) {
            panel.move(x,y,list);
            if (panel.dragging) { dirty = true; confirmReset = false; }
            if (!(buttons & 1)) {
                if (!panel.dragging && hit == panel.pressed) {
                    if (hit == Panel::clear) {
                        requestReset();
                    } else if (hit == Panel::earlier || hit == Panel::later) {
                        panel.arrow = hit;
                    } else if (hit == Panel::elements) {
                        toggleList(false);
                    } else if (hit >= 0 && items[hit].measured) {
                        toggle(ui,hit);
                        panel.activation = hit;
                        sound("UIMenuOK");
                    }
                }
                panel.finish(ui,true,error);
                dirty = true;
            }
        } else if ((down & 128) && !(buttons & 3)) {
            requestReset();
            return true;
        } else if (down & 4) {
            toggleList(true);
        } else if (list && !(buttons & 3) && panel.navigate(buttons,down,now)) {
            dirty = true;
        } else if (consume && (down & 3)) {
            if (hit == -1) toggleList(false);
            else if (down & 1) panel.begin(x,y,hit);
            else if (hit == Panel::elements) {
                panel.button = Panel::home;
                panel.layout();
                panel.commit(ui,error);
            }
            dirty = true;
        }
        int action = !panel.dragging && !panel.keyboard && (hit == Panel::clear || hit == Panel::elements) ? hit : -1;
        if (action != hoverAction && action != -1 && !buttons && !panel.held && !dirty) sound("UIMenuFocus");
        if (action != hoverAction) dirty = true;
        hoverAction = action;
        int selected = list && !panel.dragging && hit >= 0 && items[hit].measured ? hit : -1;
        if (panel.keyboard) selected = hoverRow;
        if (selected != hoverRow) dirty = true;
        hoverRow = selected;
        return consume || list;
    }

    template<class UI>
    void update(UI& ui, U32 packet, bool live, int steps = 0, U32 now = 0) {
        if (failed) return;
        if (!live || !packet || packet == cancelled) {
            if (visible) {
                if (panel.held) panel.finish(ui,packet == 0 && live,error);
                visible = list = confirmReset = backupPrompt = false;
                panel.clearInput();
                guideX = guideY = -1;
                hoverAction = -1;
                restore(ui);
                previews = 0;
                hoverRow = -1;
                ++revision;
                dirty = true;
            }
            if (active >= 0 && packet == 0 && live) commit(ui,active,preview);
            active = hot = -1;
            prior = 0;
            for (int i = first; i < end; ++i) {
                auto& w = items[i];
                if (w.concealed) ui.hide(i,w,false);
                if (!w.shown.moved() && (!live || !w.saved.moved())) continue;
                // Leave outgoing buttons in place until their fade finishes.
                if (!live && i == replies && ui.fading) continue;
                if (live && i == replies && w.saved.moved()) ui.fit(w);
                else ui.position(i,w,live ? w.saved : Offset{});
            }
            return;
        }
        const int x = packet & 2047, y = (packet >> 11) & 1023;
        const int buttons = ((packet >> 21) & 3) | ((packet >> 22) & 1020), down = buttons & ~prior;
        prior = buttons;
        const bool moved = x != cursorX || y != cursorY;
        cursorX = x;
        cursorY = y;
        if (confirmReset) {
            // Keep the confirmation reachable if the stock movie never advances.
            if (!backupPrompt && !promptReady() && ++waitingFrames >= 8) fallbackPrompt();
            answer(ui,buttons,down,moved);
            if (dirty) { ++revision; dirty = false; }
            return;
        }
        for (int i = first; i < end; ++i) {
            auto& w = items[i];
            if (hidden & (1u<<i)) {
                ui.hide(i,w,true);
                continue;
            }
            if (!visible || down || steps || (list && !panel.held) || i == hot || i == replies) {
                const Rect previous = w.extent;
                bool priorPresent = w.present, priorMeasured = w.measured;
                if (!visible && w.saved.moved()) {
                    if (i == replies) ui.fit(w);
                    else ui.position(i,w,w.saved);
                }
                w.measured = ui.measure(i,w);
                if (priorPresent != w.present || priorMeasured != w.measured || (i == hot && previous.differs(w.extent))) dirty = true;
            }
        }
        // A menu press owns the mouse until it is released, even when
        // the pointer crosses a live control during the drag.
        if (moved && panel.keyboard) {
            panel.keyboard = false;
            panel.repeat = panel.key = 0;
            dirty = true;
        }
        const bool consume = menuInput(ui,x,y,buttons,down,steps,now);
        int over = consume ? -1 : pick(x,y);
        if (active < 0 && over >= 0) {
            auto& w = items[over];
            if (down & 2) {
                if (ui.position(over,w,{})) commit(ui,over,{});
                w.measured = ui.measure(over,w);
            } else if (down & 1) {
                active = over;
                startX = x; startY = y;
                area = w.extent;
                preview = origin = w.shown;
            }
        }
        if (active >= 0) {
            auto& w = items[active];
            double dx = x-startX, dy = y-startY;
            align(dx,dy);
            Offset next = w.move(origin,area,dx,dy);
            if (!(preview == next)) {
                if (!ui.position(active,w,next) || !ui.measure(active,w)) {
                    fail(ui);
                    return;
                }
                preview = next;
                dirty = true;
            }
            over = active;
            if (!(buttons & 1)) {
                commit(ui,active,preview);
                guideX = guideY = -1;
                active = -1;
            }
        }
        if (steps && over >= 0 && !(down & 2)) {
            auto& w = items[over];
            Offset next = w.resize(steps,x,y);
            if (!(next == w.shown)) {
                if (!ui.position(over,w,next) || !ui.measure(over,w)) {
                    ui.position(over,w,w.saved);
                    fail(ui);
                    return;
                }
                if (active >= 0) {
                    preview = origin = next;
                    area = w.extent;
                    startX = x;
                    startY = y;
                } else commit(ui,over,next);
                dirty = true;
            }
        }
        if (!visible || hot != over || dirty) {
            hot = over;
            ++revision;
            dirty = false;
        }
        visible = true;
    }

    template<class UI> void fail(UI& ui) {
        if (active >= 0) ui.position(active,items[active],items[active].saved);
        restore(ui);
        previews = 0;
        list = false;
        active = -1;
        failed = true;
        visible = false;
    }
};
}
