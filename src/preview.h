#pragma once
#include "hud.h"
#include "diagnostics.h"

namespace bartender {
// Only used with the private HUDMenu movie. No GFx reference crosses movies
// or survives a frame. Each instance of the menu owns its own display list.
// Only the menu's own filterHolder is used, and only after checking
// the runtime's field offsets. The colour quad still covers the full clip.
struct Background {
    Byte prefix[0x58];
    float left, right, top, bottom;
    Byte colors[0x24];
    U32 flags;

    void clear() { left = right = top = bottom = 0; }
    void crop(Rect outer, Rect inner) {
        if (!(flags & 1) || !outer.valid()) return;
        const Rect r = inner.intersect(outer);
        if (!r.valid()) return;
        left   = float((r.x-outer.x)/outer.w);
        right  = float((r.x+r.w-outer.x)/outer.w);
        top    = float((r.y-outer.y)/outer.h);
        bottom = float((r.y+r.h-outer.y)/outer.h);
    }
};
static_assert(offsetof(Background,left)==0x58 && offsetof(Background,flags)==0x8c);

struct Preview {
    gfx::Movie movie;

    bool bind(const char* slot, const char* path) const {
        Value clip;
        return movie.get(path,clip) && clip.is(10) && movie.set(slot,clip);
    }

    bool build(Value& layer) const {
        return movie.create(layer,"flash.display.MovieClip") && movie.set("root.btLayer",layer) &&
               movie.call("root.addChild",&layer,1);
    }

    bool isolate() const {
        Value size;
        double n;
        if (!movie.set("root.mouseEnabled",Value(false)) || !movie.set("root.mouseChildren",Value(false)) ||
            !movie.get("root.numChildren",size) || !size.numeric(n) || n < 1 || n > 256) return false;
        for (int i=0; i<n; ++i) {
            Value index(i), clip;
            if (!movie.invoke("root.getChildAt",clip,&index,1) || !clip.is(10) ||
                !movie.set("root.btChild",clip) || !movie.set("root.btChild.visible",Value(false))) return false;
        }
        return movie.set("root.btLayer.visible",Value(true));
    }

    // Only selected clips belong to the HUD shader target. Invisible
    // siblings would still expand its bounds to almost the whole screen.
    // Each mount preserves the live parent transform without flattening
    // the timeline, the nested text, or the button artwork.
    bool mount(int i, bool prepared, Value& group) const {
        char key[] = "root.btSlot00";
        key[sizeof(key)-3] += i/10;
        key[sizeof(key)-2] += i%10;
        if (prepared)
            return movie.get(key,group) && group.is(10) && movie.set("root.btGroup",group) &&
                   bind("root.btWidget","root.btGroup.widget");
        Value widget;
        const bool found = i == replies ? (movie.create(widget,"flash.display.MovieClip") && movie.set("root.btDialog",widget)) :
            movie.get(controls[i].path,widget);
        return found && widget.is(10) &&
               movie.create(group,"flash.display.MovieClip") && movie.set(key,group) &&
               movie.set("root.btGroup",group) && movie.set("root.btGroup.widget",widget) &&
               movie.set("root.btWidget",widget) && movie.call("root.btGroup.addChild",&widget,1);
    }

    bool meter(double fraction) const {
        return movie.set("root.btWidget.MeterBar_mc.Percent",Value(fraction)) &&
               movie.set("root.btWidget.MeterBar_mc.BarAlpha",Value(1));
    }

    bool icons() const {
        constexpr int frames[] = {51,52,53}; // sleep, hunger, thirst
        for (int i=0; i<3; ++i) {
            Value icon, scale;
            if (!movie.create(icon,"HUDActiveEffectClip") || !movie.set("root.btIcon",icon) ||
                !movie.call("root.btWidget.ClipHolderInternal.addChild",&icon,1) ||
                !movie.set("root.btIcon.IconFrame",Value(frames[i])) ||
                !movie.set("root.btIcon.x",Value(-23-i*25.66)) ||
                !movie.set("root.btIcon.height",Value(23)) ||
                !movie.get("root.btIcon.scaleY",scale) || !movie.set("root.btIcon.scaleX",scale)) return false;
        }
        return true;
    }

    bool compass() const {
        Value marker;
        return movie.create(marker,"DirectionMarkerWidget") && movie.set("root.btMarker",marker) &&
               movie.call("root.btWidget.OtherMarkerHolder_mc.addChild",&marker,1) &&
               movie.text("root.btMarker.Direction_tf.autoSize","center") &&
               movie.text("root.btMarker.Direction_tf.text","N");
    }

    bool row(const char* caption, bool selected) const {
        Value data;
        return movie.construct(data,"QuickContainerItemData") && movie.set("root.btItem",data) &&
               movie.text("root.btItem.text",caption) && movie.set("root.btItem.count",Value(1)) &&
               movie.set("root.btRow.data",data) && movie.set("root.btRow.selected",Value(selected)) &&
               movie.set("root.btRow.visible",Value(true));
    }

    static constexpr const char* lines[] = {"Where are we?", "Let's trade.", "No, thanks.", "Yes."};

    // Load a child movie, never another game DialogueMenu. Only the real
    // conversation may register its buttons with the game's dialogue manager.
    bool loadWheel() const {
        Value loader, url, parent, context[] = {Value(false),{}}, args[2];
        return isolate() && movie.create(loader,"flash.display.Loader") &&
               movie.set("root.btWheel",loader) && movie.call("root.btLayer.addChild",&loader,1) &&
               movie.string(url,"DialogueMenu.swf") &&
               movie.construct(args[0],"flash.net.URLRequest",&url,1) &&
               movie.get("root.loaderInfo.applicationDomain",parent) && parent.is(8) &&
               movie.construct(context[1],"flash.system.ApplicationDomain",&parent,1) &&
               movie.construct(args[1],"flash.system.LoaderContext",context,2) &&
               movie.call("root.btWheel.load",args,2);
    }

    bool prepareWheel() const {
        // onCodeObjCreate wires up the four button timelines. Its registration
        // callback is deliberately local and has no game or input bindings.
        static constexpr gfx::Dispatch noop{[](gfx::Listener*,U32){}, [](gfx::Listener*,gfx::Args*){}};
        static gfx::Listener registration{&noop,1,Screen::none};
        Value object, fn, platform[] = {Value(0),Value(false)};
        if (!bind("root.btMenu","root.btWheel.content.Menu_mc") ||
            !movie.construct(object,"Object") || !movie.set("root.btMenu.BGSCodeObj",object) ||
            !movie.function(fn,&registration) || !movie.set("root.btMenu.BGSCodeObj.registerObjects",fn) ||
            !movie.call("root.btMenu.onCodeObjCreate") || !movie.call("root.btMenu.SetPlatform",platform,2) ||
            !movie.call("root.btMenu.EnableMenu")) return false;
        for (int i=0; i<4; ++i) {
            Value args[] = {Value(i),{}};
            if (!movie.string(args[1],lines[3-i]) || !movie.call("root.btMenu.SetButtonText",args,2)) return false;
        }
        return movie.call("root.btMenu.ShowButtonHelp") && movie.set("root.btMenu.mouseChildren",Value(false));
    }

    // Borrow a native bracket pair and four native HUD list rows from this
    // private movie. Loading a second DialogueMenu would replace the active
    // dialogue handlers registered by other plugins.
    bool dialogue() const {
        constexpr const char* source = "root.CenterGroup_mc.QuickContainerWidget_mc";
        Value frame;
        if (!movie.get(Hud::Path(source,".ListHeaderAndBracket_mc.BracketPairHolder_mc").value,frame) ||
            !frame.is(10) || !movie.set("root.btFrame",frame) ||
            !movie.call("root.btWidget.addChild",&frame,1) ||
            !movie.set("root.btFrame.x",Value(replyListBox.x)) || !movie.set("root.btFrame.y",Value(replyListBox.y)) ||
            !movie.set("root.btFrame.width",Value(replyListBox.w)) || !movie.set("root.btFrame.height",Value(replyListBox.h)) ||
            !movie.set("root.btFrame.alpha",Value(1)) || !movie.set("root.btFrame.visible",Value(true))) return false;
        char path[] = ".ListItems_mc.ItemText0";
        for (int i=0;i<4;++i) {
            path[sizeof(path)-2] = char('0'+i);
            Value entry;
            if (!movie.get(Hud::Path(source,path).value,entry) || !entry.is(10) ||
                !movie.set("root.btRow",entry) || !movie.call("root.btWidget.addChild",&entry,1) ||
                !movie.set("root.btRow.x",Value(-135)) || !movie.set("root.btRow.y",Value(31+i*36.2)) ||
                !movie.set("root.btRow.SelectionIndicator_mc.x",Value(-13)) ||
                !movie.set("root.btRow.SelectionIndicator_mc.width",Value(296)) ||
                !movie.set("root.btRow.ItemName_tf.width",Value(280)) ||
                !row(lines[i],i==0)) return false;
        }
        return true;
    }

    bool loot() const {
        if (!movie.text("root.btWidget.AButton.ButtonText","TAKE") ||
            !movie.set("root.btWidget.AButton.ButtonVisible",Value(true)) ||
            !movie.text("root.btWidget.XButton.ButtonText","TRANSFER") ||
            !movie.set("root.btWidget.XButton.ButtonVisible",Value(true)) ||
            !movie.text("root.btWidget.containerName","TOOLBOX") ||
            !movie.set("root.btWidget.bracketsVisible",Value(true))) return false;
        // ItemDataA is a Vector.<QuickContainerItemData>, not a GFx Array.
        // Fill the five authored slots so the full-size timeline layout and
        // the stock row redraw code handle selection, icons and captions.
        struct Entry { const char *slot, *caption; };
        static constexpr Entry rows[] = {
            {"root.btWidget.ListItems_mc.ItemText0","Stimpak"},
            {"root.btWidget.ListItems_mc.ItemText1","10mm Round (8)"},
            {"root.btWidget.ListItems_mc.ItemText2","Bobby Pin"},
            {"root.btWidget.ListItems_mc.ItemText3","Duct Tape"},
            {"root.btWidget.ListItems_mc.ItemText4","Adhesive"}
        };
        for (const auto& entry : rows) {
            if (!bind("root.btRow",entry.slot) || !row(entry.caption,&entry == rows)) {
                logEvent("Loot preview row unavailable");
                logEvent(entry.slot);
                return false;
            }
        }
        return true;
    }

    bool message() const {
        // Bind the same typed data directly to one HUDMessageItem. No queue,
        // gameplay event, sound or timeout is needed for a stationary preview.
        Value args[] = {{},Value(false),Value(false)};
        Value item, clip, frame(5), update(true);
        if (!movie.string(args[0],"Stimpak added.") || !movie.construct(item,"HUDMessageItemData",args,3) ||
            !movie.set("root.btMessageData",item) || !movie.create(clip,"HUDMessageItem") || !movie.set("root.btMessage",clip) ||
            !movie.call("root.btWidget.addChild",&clip,1) || !movie.set("root.btMessage.data",item)) {
            logEvent("Message preview row unavailable");
            return false;
        }
        if (!movie.call("root.btMessage.gotoAndStop",&frame,1) ||
            !movie.set("root.btMessage.HUDMessageItemInternal_mc.alpha",Value(1))) return false;
        movie.call("root.btMessage.redrawUIComponent");
        movie.call("root.btWidget.UpdateBrackets",&update,1);
        return true;
    }

    static const char* backgroundPath(int i) {
        if (i == compassBar) return "root.btWidget.CompassBGHolder_mc.getBounds";
        if (i == bartender::loot) return "root.btWidget.ListHeaderAndBracket_mc.BracketPairHolder_mc.getBounds";
        if (i == quests) return "root.btQuestPanel.getBounds";
        return "root.btWidget.getBounds";
    }

    void crop(int i, Background& target, Rect inner) const {
        if (i != compassBar && i != bartender::loot && i != quests) return;
        Rect outer{};
        Hud ui{movie};
        if (i == quests) {
            if (!inner.valid()) { target.clear(); return; }
        } else if (!ui.bounds(backgroundPath(i),inner)) return;
        if (ui.bounds("root.btLayer.getBounds",outer))
            target.crop(outer,inner);
    }

    // Used only if the renderer could not create the requested native mask.
    bool backing(int i) const {
        Value fill[] = {Value(0x101010),Value(.82)};
        Value widget, box;
        Rect area{};
        if (!movie.get("root.btWidget",widget) || !widget.is(10) ||
            !movie.invoke(backgroundPath(i),box,&widget,1) || !box.field("x",area.x) ||
            !box.field("y",area.y) || !box.field("width",area.w) || !box.field("height",area.h) ||
            !area.valid()) return false;
        Value frame[] = {Value(area.x),Value(area.y),Value(area.w),Value(area.h)};
        return movie.call("root.btWidget.graphics.beginFill",fill,2) &&
               movie.call("root.btWidget.graphics.drawRect",frame,4) && movie.call("root.btWidget.graphics.endFill");
    }

    bool subtitles() const {
        // HUDSubtitleText freezes vertical sizing during the two writes,
        // restores the authored format and lets the field grow from the top.
        Value format;
        if (!movie.text("root.btWidget.VerticalAutoSize","none")) return false;
        const bool styled = movie.invoke("root.btWidget.SubtitleText_tf.getTextFormat",format,nullptr,0) &&
                            format.is(8);
        const bool filled = movie.text("root.btWidget.SpeakerName_tf.text","Piper") &&
            movie.text("root.btWidget.SubtitleText_tf.text",
                "It's getting late. We should head back to Diamond City before the gates close.");
        if (styled && filled) movie.call("root.btWidget.SubtitleText_tf.setTextFormat",&format,1);
        return movie.text("root.btWidget.VerticalAutoSize","top") && filled &&
               movie.set("root.btWidget.SubtitleText_tf.textColor",Value(0xffffff));
    }

    // Both the animation and the objective list are siblings of the title
    // in HUDMenu. Keep the movie's original spacing under a single anchor.
    bool questPart(const char* source, const char* slot) const {
        Value title, part;
        gfx::DisplayInfo t{}, p{};
        return movie.display(controls[quests].path,title,t) &&
               movie.display(source,part,p) && movie.set(slot,part) &&
               movie.call("root.btWidget.addChild",&part,1) &&
               movie.set(Hud::Path(slot,".x").value,Value(p.x-t.x)) &&
               movie.set(Hud::Path(slot,".y").value,Value(p.y-t.y)) &&
               movie.set(Hud::Path(slot,".alpha").value,Value(1)) &&
               movie.set(Hud::Path(slot,".visible").value,Value(true));
    }

    bool questPanel() const {
        Value file;
        return questPart(controls[quests].third,"root.btQuestPanel") &&
               movie.string(file,"Components/Quest Vault Boys/Act 1 Quest/MQ102_Out of Time.swf") &&
               movie.call("root.btQuestPanel.SWFLoad",&file,1);
    }

    // Only the inner artwork stays on screen. The notification timeline
    // hides its outer HUDObjectiveItem a few frames after initialization,
    // even when the fade animation is stopped.
    bool objective(int index, double poolSize, const char* text, bool completed, double& y) const {
        Value at(index), pooled, created, art;
        auto select = [&](Value& item) {
            return item.is(10) && movie.set("root.btObjectiveItem",item) &&
                   bind("root.btObjective","root.btObjectiveItem.HUDObjectiveItemInternal_mc");
        };
        // Use the private movie's own row pool. A HUD that initializes the
        // pool later can still supply the same symbol through its library.
        if (!(index < poolSize && movie.invoke("root.btObjectives.getChildAt",pooled,&at,1) && select(pooled)) &&
            !(movie.create(created,"HUDObjectiveItem") && select(created))) {
            logEvent("Quest row artwork unavailable");
            return false;
        }
        if (!movie.get("root.btObjective",art) || !art.is(10) ||
            !movie.text("root.btObjective.ObjectiveMessage_tf.text",text) ||
            !movie.set("root.btObjective.y",Value(y)) ||
            !movie.set("root.btObjective.alpha",Value(1)) ||
            !movie.set("root.btObjective.visible",Value(true)) ||
            !movie.call("root.btObjectives.addChild",&art,1)) {
            logEvent("Quest row placement failed");
            return false;
        }
        Value label;
        if (completed && movie.string(label,"Completed"))
            movie.call("root.btObjective.ObjectiveIcons_mc.gotoAndStop",&label,1);
        movie.set("root.btObjective.ObjectiveIcons_mc.visible",Value(completed));
        // The native background mask belongs to the animation. Shade only
        // the authored row backing so the gaps between rows stay clear.
        Value color, shade[] = {Value(0),Value(0),Value(0),Value(1),
                                Value(16),Value(16),Value(16),Value(209)};
        if (movie.construct(color,"flash.geom.ColorTransform",shade,8))
            movie.set("root.btObjective.ObjectiveListItemBG_mc.transform.colorTransform",color);
        Value height;
        double h;
        y += (movie.get("root.btObjective.height",height) && height.numeric(h) && h > 0 ? h : 31.65) + 4;
        return true;
    }

    bool questObjectives() const {
        if (!questPart(controls[quests].second,"root.btObjectives")) {
            logEvent("Quest list clip unavailable");
            return false;
        }
        // Snapshot the original child count before adding any artwork.
        Value children;
        double poolSize;
        if (!movie.get("root.btObjectives.numChildren",children) || !children.numeric(poolSize)) poolSize=0;
        static constexpr const char* lines[] = {"Talk to Codsworth","Go home","Leave Vault 111"};
        double y=0;
        int added=0;
        for (int i=0; i<3; ++i)
            if (objective(i,poolSize,lines[i],i!=0,y)) ++added;
        if (added) logEvent(added==3 ? "Quest objectives ready" : "Quest objectives incomplete");
        return added != 0;
    }

    bool configure(int i) const {
        if (i == replies) return dialogue();
        switch (i) {
        case 0: return meter(.75) && movie.set("root.btWidget.Optional_mc.visible",Value(false)) &&
                       movie.set("root.btWidget.RadsBar_mc.visible",Value(false));
        case 2: return movie.text("root.btWidget.RegionText.text","DIAMOND CITY");
        case 3: return meter(.60) && movie.set("root.btWidget.Optional_mc.visible",Value(false));
        case 4: return movie.text("root.btWidget.ReserveCount_tf.text","84");
        case 5: return movie.text("root.btWidget.AvailableCount_tf.text","3");
        case effects: return icons();
        case 8: return compass();
        case 9: return meter(.45);
        case captions: return subtitles();
        case 12: return meter(.55) && movie.text("root.btWidget.DisplayText_tf.text","FERAL");
        case 13: return movie.text("root.btWidget.CrosshairBase_mc.requestedState","Standard") &&
                        movie.set("root.btWidget.CrosshairBase_mc.requestedRadius",Value(6));
        case 14: return loot();
        case 15: return movie.set("root.btWidget.LegendaryIcon_mc.visible",Value(false)) &&
                        movie.set("root.btWidget.TaggedForSearchIcon_mc.visible",Value(false)) &&
                        movie.text("root.btWidget.ActivateButton.ButtonText","TALK") &&
                        movie.set("root.btWidget.ActivateButton.ButtonVisible",Value(true)) &&
                        movie.text("root.btWidget.RolloverName_tf.text","PIPER") &&
                        movie.call("root.btWidget.AdjustRolloverPositions");
        case 16: return movie.set("root.btWidget.LevelUPBar.Percent",Value(.42)) &&
                        movie.text("root.btWidget.NumberText.text","25");
        case quests:
            if (!movie.text("root.btWidget.UpdateType_tf.text","STARTED:") ||
                !movie.text("root.btWidget.QuestName_tf.text","OUT OF TIME")) return false;
            if (!questPanel()) logEvent("Quest animation unavailable");
            if (!questObjectives()) {
                Value list;
                if (movie.get("root.btObjectives",list) && list.is(10)) {
                    movie.set("root.btObjectives.visible",Value(false));
                    movie.call("root.btWidget.removeChild",&list,1);
                }
                logEvent("Quest objectives unavailable");
            }
            return true;
        case 18: return message();
        // Radiation, flashlight and stealth have authored defaults.
        default: return true;
        }
    }

    bool place(const Widget& w) const {
        // Scale the mount about the widget's local registration point,
        // leaving the artwork's own timeline transforms intact.
        const double factor = w.shown.factor();
        if (!movie.set("root.btGroup.x",Value(w.groupX+w.scaleX*w.localX*(1-factor))) || !movie.set("root.btGroup.y",Value(w.groupY+w.scaleY*w.localY*(1-factor))) ||
            !movie.set("root.btGroup.scaleX",Value(w.scaleX*factor)) || !movie.set("root.btGroup.scaleY",Value(w.scaleY*factor)) ||
            !movie.set("root.btWidget.x",Value(w.localX)) || !movie.set("root.btWidget.y",Value(w.localY))) return false;
        return true;
    }

    bool measure(int i, Widget& w, Rect companion = {}) const {
        // Measure the populated preview in its own movie. Store its box
        // relative to the registration point so a drag can track it
        // immediately, before the preview receives its next frame.
        Hud ui{movie};
        Rect area{};
        if (!ui.bounds("root.btWidget.getBounds",area)) return false;
        area = ui.content(i,"root.btWidget",area).include(companion);
        if (i == quests) area = area.include(ui.part("root.btObjectives",""));
        const bool changed = w.extent.differs(area);
        const double factor = w.shown.factor();
        w.grip = w.extent = area;
        w.sampleBounds = {(area.x-w.groupX-w.scaleX*w.localX)/factor,
                          (area.y-w.groupY-w.scaleY*w.localY)/factor,
                          area.w/factor,area.h/factor};
        return changed;
    }
};

struct PreviewState {
    U32 prepared, shown, unavailable, revision;
    bool initialized, questBacked;
    Byte settling[count];

    bool drawWheel(Preview layer, Editor& e) {
        const auto& movie = layer.movie;
        const U32 wanted = e.missing() & bit(replies);
        if (!wanted) {
            if (!shown) return true;
            shown = 0;
            return movie.set("root.alpha",Value(0));
        }
        if (!initialized) {
            if (!layer.loadWheel()) return false;
            initialized = true;
            return true;
        }
        if (!prepared) {
            if (!movie.clip("root.btWheel.content.Menu_mc.FadeHolder_mc"))
                return ++settling[replies] < 120;
            if (!layer.prepareWheel()) return false;
            prepared = wanted;
        }
        Widget& w = e.items[replies];
        const double k = w.shown.factor();
        if (!shown || revision != e.revision) {
            // Scale at the same FadeHolder origin as a live wheel.
            if (!movie.set("root.btMenu.FadeHolder_mc.x",Value(w.shown.x)) ||
                !movie.set("root.btMenu.FadeHolder_mc.y",Value(-216+w.shown.y)) ||
                !movie.set("root.btMenu.FadeHolder_mc.scaleX",Value(k)) ||
                !movie.set("root.btMenu.FadeHolder_mc.scaleY",Value(k))) return false;
            if (!shown) {
                if (!movie.set("root.alpha",Value(1))) return false;
                settling[replies] = 16;
            }
            shown = wanted;
            revision = e.revision;
        }
        if (settling[replies] && !--settling[replies]) {
            Rect area{};
            if (Hud{movie,0xf}.replyBounds(area,true)) {
                w.sampleBounds = {(area.x-w.groupX-w.shown.x)/k,(area.y-w.groupY-w.shown.y)/k,
                                  area.w/k,area.h/k};
                ++e.revision;
            }
        }
        return true;
    }

    bool draw(Preview layer, Editor& e, U32 mask = bit(count)-1, bool fallbackShade = false, Background* background = nullptr) {
        const auto& movie = layer.movie;
        U32 wanted = e.missing() & mask & ~unavailable;
        // Button labels, brackets and reticle timelines can finish layout
        // several frames after their data was set. Remeasure just those
        // samples without reinitializing them or polling a settled movie.
        U32 refresh = 0;
        for (int i=0; i<count; ++i) {
            if (!settling[i]) continue;
            Byte left = --settling[i];
            if (left == 14 || left == 10 || !left || (i == quests && (left%4 == 0 || left >= 118)))
                refresh |= (1u<<i);
        }
        const bool place = wanted != shown || revision != e.revision;
        if (wanted == shown && (!wanted || (!place && !(refresh & wanted)))) return true;
        bool changed = false;
        if (!initialized) {
            if (!layer.isolate()) return false;
            initialized = true;
        }
        for (int i=0; i<count; ++i) {
            const U32 bit = 1u << i;
            if (!((shown | wanted) & bit) || (!place && !(refresh & bit))) continue;
            Value group;
            if (!layer.mount(i,prepared & bit,group)) {
                if (shown & bit) return false;
                unavailable |= bit;
            } else if (!(wanted & bit)) {
                if (!movie.call("root.btLayer.removeChild",&group,1)) return false;
            } else {
                if (!(shown & bit) && (!movie.call("root.btLayer.addChild",&group,1) ||
                    !movie.set("root.btWidget.alpha",Value(1)) ||
                    !movie.set("root.btWidget.visible",Value(true)))) return false;
                if (!(prepared & bit) && !layer.configure(i)) {
                    if (!movie.call("root.btLayer.removeChild",&group,1)) return false;
                    unavailable |= bit;
                } else {
                    if (!(prepared & bit) && fallbackShade && i != quests) layer.backing(i);
                    prepared |= bit;
                    if (place && !layer.place(e.items[i])) return false;
                    if (!(shown & bit)) settling[i] = i == quests ? 120 : 16;
                    Rect panel{};
                    if (i == quests) {
                        // SWFLoad returns before the panel has bounds. Wait for its
                        // brackets, leaving the text usable if the movie is missing.
                        if (Hud{movie}.bounds(layer.backgroundPath(i),panel)) {
                            if (settling[i] > 16) settling[i] = 16;
                            if (fallbackShade && !questBacked) questBacked = layer.backing(i);
                        } else if (!settling[i] && (refresh & bit)) logEvent("Quest panel not loaded");
                    }
                    if (background) layer.crop(i,*background,panel);
                    if (i != replies && ((refresh & bit) || !(shown & bit) || !e.items[i].sampleBounds.valid()))
                        changed |= layer.measure(i,e.items[i],panel);
                }
            }
        }
        if (wanted != shown || changed) ++e.revision;
        shown = wanted & ~unavailable;
        revision = e.revision;
        return movie.set("root.btLayer.visible",Value(shown != 0)) &&
               movie.set("root.alpha",Value(shown ? 1 : 0));
    }
};
}
