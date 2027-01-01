#pragma once
#include "editor.h"
#include "scaleform.h"

namespace bartender {
using gfx::Value;
using gfx::DisplayInfo;
inline bool (*writeLayout)(int, Offset);

// F4SE selects the sample once. Live dialogue always uses the game's
// active response buttons, regardless of which plugins are loaded.
inline bool listPreview;
inline constexpr Rect replyListBox{-160,20,320,160};
inline constexpr Rect replyWheelBox{-153,-23.25,306,88.45};

// The four clips DialogueMenu registers with the game, in response order.
// A replacement layout can put its contents under any of these buttons.
struct ReplyButton {
    const char *path, *sampleBounds;
};
#define REPLY(name) {"root.Menu_mc.FadeHolder_mc." name, "root.btWheel.content.Menu_mc.FadeHolder_mc." name ".getBounds"}
inline constexpr ReplyButton responses[] = {
    REPLY("Positive"), REPLY("Negative"), REPLY("Neutral"), REPLY("Question")
};
#undef REPLY

struct Hud {
    gfx::Movie movie;
    U32 activeChoices = 0; // local to the current movie callback

    bool fading = false;

    bool save(int i, Offset value) const { return writeLayout(i,value); }

    bool moveClip(const char* path, Binding& slot, Offset offset, const Binding* pivot = nullptr) const {
        Value clip;
        DisplayInfo info{};
        if (!movie.display(path,clip,info)) return false;
        double x = slot.x.target(info.x,offset.x);
        double y = slot.y.target(info.y,offset.y);
        // Companions such as AP and fatigue share one scale origin.
        if (pivot && offset.zoom) {
            x += (slot.x.base-pivot->x.base)*(offset.factor()-1);
            y += (slot.y.base-pivot->y.base)*(offset.factor()-1);
        }
        double sx = slot.sx.scaled(info.scaleX,offset);
        double sy = slot.sy.scaled(info.scaleY,offset);
        if (!movie.transform(clip,info,x,y,sx,sy)) return false;
        slot.x.remember(x,x-slot.x.base);
        slot.y.remember(y,y-slot.y.base);
        slot.sx.remember(sx,offset.zoom);
        slot.sy.remember(sy,offset.zoom);
        return true;
    }
    bool position(int i, Widget& w, Offset offset) const {
        const auto& c = controls[i];
        if (!moveClip(c.path,w.clips[0],offset)) return false;
        if (c.second) moveClip(c.second,w.clips[1],offset,w.clips);
        if (c.third) moveClip(c.third,w.clips[2],offset,w.clips);
        w.shown = offset;
        return true;
    }

    void hide(int i, Widget& w, bool conceal) const {
        const auto& c = controls[i];
        const char* paths[] = {c.path,c.second,c.third};
        for (int j=0; j<3 && paths[j]; ++j) {
            Byte bit = 1<<j;
            if (!conceal && !(w.concealed & bit)) continue;
            Value clip;
            DisplayInfo info{};
            if (!movie.display(paths[j],clip,info)) continue;
            if (conceal) {
                if (info.visible && movie.visibility(clip,false)) w.concealed |= bit;
            } else if (info.visible || movie.visibility(clip,true)) {
                w.concealed &= ~bit;
            }
        }
    }

    bool choices(bool concealed = false) {
        activeChoices = 0;
        fading = false;
        // The fade holder includes the speech challenge animation and hidden
        // hints. Only the interactive showButton timelines are reply targets.
        if (!movie.flag("root.Menu_mc.visible") || (!concealed && !movie.flag("root.Menu_mc.FadeHolder_mc.visible")))
            return false;
        for (unsigned i=0; i<sizeof(responses)/sizeof(*responses); ++i) {
            const auto& b = responses[i];
            Value clip, label;
            DisplayInfo info{};
            if (!movie.display(b.path,clip,info) || !movie.get(Path(b.path,".currentLabel").value,label)) continue;
            // A read-only confirmation can use a different button as its
            // visible host. Preserve the holder until the chosen timeline ends.
            if (label.equals("slowHideButton")) { fading = true; continue; }
            if (!info.visible || !(info.alpha > 0.1)) continue;
            if (label.equals("hideButton")) fading = true;
            else if (label.equals("showButton") &&
                     (movie.flag(Path(b.path,".mouseChildren").value) || movie.flag(Path(b.path,".mouseEnabled").value)))
                activeChoices |= 1u << i;
        }
        return activeChoices != 0;
    }

    bool replyBounds(Rect& area, bool sample = false) const {
        area = {};
        for (unsigned i=0; i<sizeof(responses)/sizeof(*responses); ++i) {
            if (!(activeChoices & (1u<<i))) continue;
            Rect part{};
            if (!bounds(sample ? responses[i].sampleBounds : Path(responses[i].path,".getBounds").value,part)) return false;
            area = area.include(part);
        }
        return area.valid();
    }

    bool bounds(const char* path, Rect& r) const {
        Value root, result;
        return movie.get("root",root) && root.is(10) && movie.invoke(path,result,&root,1) &&
               result.field("x",r.x) && result.field("y",r.y) && result.field("width",r.w) &&
               result.field("height",r.h) && r.valid();
    }

    static bool onScreen(const Rect& r) {
        return r.valid() && r.x < 1280 && r.y < 720 && r.x+r.w > 0 && r.y+r.h > 0;
    }

    // Resolve paths without retaining a display object between movies.
    // A missing child in a replacement HUD falls back to its parent.
    struct Path {
        char value[144];
        Path(const char* a, const char* b) {
            size_t n = 0;
            for (const char* p=a; *p && n<sizeof(value)-1;) value[n++] = *p++;
            for (const char* p=b; *p && n<sizeof(value)-1;) value[n++] = *p++;
            value[n] = 0;
        }
    };
    Rect part(const char* parent, const char* suffix, bool text = false) const {
        Path path(parent,suffix);
        Value clip;
        DisplayInfo info{};
        Rect r{};
        if (!movie.display(path.value,clip,info) || !info.visible || info.alpha <= .1 ||
            !bounds(Path(path.value,".getBounds").value,r)) return {};
        if (!text) return r;
        // getBounds includes the unfilled width and unused lines of a
        // TextField. Translate line metrics to the movie's coordinates.
        auto number = [&](const char* field, double& n) {
            Value v;
            return movie.get(Path(path.value,field).value,v) && v.numeric(n);
        };
        double width, height, tw, th;
        if (!number(".textWidth",tw) || !number(".textHeight",th) ||
            !number(".width",width) || !number(".height",height) || width <= 0 || height <= 0) return r;
        if (tw <= 0 || th <= 0) return {};
        double inset = 0, lines;
        if (tw+4 < width && number(".numLines",lines) && lines >= 1 && lines <= 16) {
            inset = width;
            for (int i=0; i<int(lines); ++i) {
                Value index(i), metrics;
                double x, length;
                if (!movie.invoke(Path(path.value,".getLineMetrics").value,metrics,&index,1) ||
                    !metrics.field("x",x) || !metrics.field("width",length)) return r;
                if (length > 0 && x < inset) inset = x;
            }
            if (inset == width) return r;
        } else if (tw+4 < width) return r;
        const double sx = r.w/width, sy = r.h/height;
        return {r.x+sx*limit(inset,0,limit(width-tw-4,0,width)),r.y,
                sx*limit(tw+4,0,width),sy*limit(th+4,0,height)};
    }

    Rect content(int i, const char* path, Rect outer) const {
        auto art = [&](const char* child) { return part(path,child); };
        auto text = [&](const char* child) { return part(path,child,true); };
        Rect result{};
        switch (i) {
        case 1:
            result = art(".RadsIcon_mc").include(text(".RADS_tf")).include(text(".RadsNumber_tf"));
            break;
        case 2: result = text(".RegionText"); break;
        case 4:
            result = art(".AmmoLineInstance").include(text(".ClipCount_tf")).include(text(".ReserveCount_tf"));
            break;
        case effects: result = art(".ClipHolderInternal"); break;
        case 8: {
            // The two masks include empty space reserved for future markers.
            // Only include marker artwork that intersects the relevant mask.
            result = art(".CompassBar_mc");
            auto markers = [&](const char* holder, const char* mask) {
                Rect area = art(holder);
                if (area.valid()) {
                    Rect clip = art(mask);
                    result = result.include(clip.valid() ? area.intersect(clip) : area);
                }
            };
            markers(".OtherMarkerHolder_mc",".OtherMask_mc");
            markers(".QuestMarkerHolder_mc",".QuestMask_mc");
            break;
        }
        case 10: result = text(".SpeakerName_tf").include(text(".SubtitleText_tf")); break;
        case 13:
            result = art(".CrosshairBase_mc.CrosshairClips_mc").include(art(".CrosshairBase_mc.CrosshairTicks_mc"));
            break;
        case 14:
            result = art(".ListHeaderAndBracket_mc").include(art(".ButtonHintBar_mc"));
            break;
        case 15:
            result = text(".RolloverName_tf").include(art(".ButtonHintBar_mc"))
                     .include(art(".LegendaryIcon_mc")).include(art(".TaggedForSearchIcon_mc"));
            break;
        case 16:
            result = art(".LevelUpBracket").include(text(".xptext")).include(text(".NumberText"))
                     .include(text(".PlusSign")).include(text(".LeveUpTextClip.textField"));
            break;
        case 17: result = text(".UpdateType_tf").include(text(".QuestName_tf")); break;
        default: break;
        }
        return result.valid() ? result : outer;
    }

    Rect companion(const char* path) const {
        if (!path) return {};
        Rect area = part(path,"");
        return onScreen(area) ? area : Rect{};
    }

    bool measure(int i, Widget& w) const {
        const auto& c = controls[i];
        Value group, control;
        DisplayInfo p{}, clip{};
        if (!movie.display(c.parent,group,p) || !movie.display(c.path,control,clip) ||
            !(p.scaleX >= 5 && p.scaleX <= 1000 && p.scaleY >= 5 && p.scaleY <= 1000)) return false;
        w.scaleX = p.scaleX/100;
        w.scaleY = p.scaleY/100;
        w.groupX = p.x;
        w.groupY = p.y;
        w.localX = clip.x;
        w.localY = clip.y;
        Rect actual{};
        bool found = i == replies ? replyBounds(actual) : bounds(Path(c.path,".getBounds").value,actual);
        const bool groupVisible = p.visible && p.alpha > .1;
        w.present = i == replies || (groupVisible && clip.visible && clip.alpha > .1 && found && onScreen(actual));
        if (w.present && i != replies) actual = content(i,c.path,actual);
        // A tutorial or a fatigue warning can be the only visible member
        // of its row. Ignore the pool of idle objective clips.
        Rect companions{};
        if (groupVisible && c.second) {
            Value length;
            double n;
            if (i != 17 || (movie.get("root.HUDNotificationsGroup_mc.ObjectiveUpdates_mc.ShownObjectivesV.length",length)
                            && length.numeric(n) && n > 0)) companions = companion(c.second);
            companions = companions.include(companion(c.third));
        }
        // HUDLocationText controls the text field inside a persistent clip.
        if (i == 2 && w.present) {
            Value region, length;
            DisplayInfo text{};
            double n;
            if (movie.display("root.LeftMeters_mc.LocationText_mc.RegionText",region,text))
                w.present = text.visible && text.alpha > 0.1;
            if (movie.get("root.LeftMeters_mc.LocationText_mc.RegionText.length",length) && length.numeric(n) && !n)
                w.present = false;
        }
        if (i == replies && !found) return false;
        const double x = p.x + w.scaleX*clip.x, y = p.y + w.scaleY*clip.y;
        if (!w.present && companions.valid()) {
            w.grip = companions;
        } else if (!w.present && w.sampleBounds.valid()) {
            const auto& b = w.sampleBounds;
            const double factor = w.shown.factor();
            w.grip = {x+b.x*factor,y+b.y*factor,b.w*factor,b.h*factor};
        } else if (i == effects) {
            // getBounds may include unused clips. Anchor a short empty strip
            // to the actual origin when there are no rendered status icons.
            const double factor = w.shown.factor();
            w.grip = found ? actual : Rect{x-75*w.scaleX*factor,y,75*w.scaleX*factor,23*w.scaleY*factor};
        } else if (c.grip.w > 0 && c.grip.h > 0) {
            const double sx = w.scaleX*clip.scaleX/100, sy = w.scaleY*clip.scaleY/100;
            w.grip = {x+sx*c.grip.x,y+sy*c.grip.y,sx*c.grip.w,sy*c.grip.h};
            if (w.present) w.grip = w.grip.include(actual);
        } else w.grip = found ? actual : Rect{};
        if (!w.grip.valid()) w.grip = {x-36,y-12,72,24};
        w.grip = w.grip.include(companions);
        // A forgiving grab zone must never inflate the visible frame.
        w.extent = found && w.present ? actual.include(companions) : w.grip;
        w.present = w.present || companions.valid();
        return true;
    }

    void fit(Widget& w) const {
        // Measure the current page before applying the preferred displacement.
        // A long reply can temporarily reduce the space available to move.
        if (!position(replies,w,w.shown) || !measure(replies,w)) return;
        Offset start = w.shown;
        start.zoom = w.fitZoom(w.saved.zoom);
        if (start.zoom != w.shown.zoom && (!position(replies,w,start) || !measure(replies,w))) return;
        auto fitted = w.move(w.shown,w.extent,(w.saved.x-w.shown.x)*w.scaleX,
                                              (w.saved.y-w.shown.y)*w.scaleY);
        if (!(w.shown == fitted)) position(replies,w,fitted);
    }

};
}
