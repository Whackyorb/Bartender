// Exercise the real editor and GFx adapter. Replay their writes against the
// installed movies in tests/Fixture.hx. Only reads and persistence are mocked.
#include "workspace.h"
#include "layers.h"
#include "overlay.h"
#include "preview.h"
#include "menu.h"
#include <cassert>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <map>
#include <sstream>
#include <string>

using namespace bartender;
using namespace bartender::gfx;
using std::string;

struct Clip {
    double x{}, y{};
    Rect box{};
    double scale = 100;
    string path;
    bool visible = true, mouse = false, children = false;
    double alpha = 100;
    const char* label = "showButton";
};
static std::map<string,Clip> clips;
static Rect bounds;
static bool writable=true, refuseCreate, emptyLocation;
static Root *overlayRoot, *previewRoot;
static int currentSlot, firstShown, currentRow, serial;
static int shownObjectives;
static bool refuseObjective;
static int objectivePool = 4;
static Rect pickerBox;
static bool selectedValue;
static int selectedIndex;
static std::string played;
static void recordSound(const char* name) {
    if (!played.empty()) played += " ";
    played += name;
}
static void visibleRows(Panel& p, int first) {
    for (auto& r : p.rows) r = {};
    for (int i=0;i<8 && i+first<count;++i) p.rows[first+i]={16,36.2+30.25*i,330,30};
    p.up = first ? Rect{26,18,15,19} : Rect{};
    p.down = first+8 < count ? Rect{26,269,15,19} : Rect{};
}
static int saves, changes, reads;
static Offset offsets[count+1];
static std::ostringstream script;
static std::map<const Value*,string> destinations;

static void begin(const char* name) {
    script << "public static function " << name << "(root:Dynamic) {\n";
}
static void end() { script << "}\n"; }

static void load() {
    clips.clear();
    clips["root"] = {};
    std::ifstream source("tests/hud.tsv");
    string name;
    Clip c;
    while (source >> name >> c.x >> c.y >> c.box.x >> c.box.y >> c.box.w >> c.box.h)
        clips[name] = c;
    assert(source.eof() && clips.size() > 30);
    for (int i : {10,14,15,18}) clips[controls[i].path].visible = false;
    for (int i : {3,17,18}) {
        clips[controls[i].second].visible = false;
        if (controls[i].third) clips[controls[i].third].visible = false;
    }
    clips["root.Cursor_mc"] = {};
    clips["root.btQuestPanel"].box = {};
    clips["root.btObjectives"].box = {64,308,344,102.95};
    clips["root.btObjectives"].visible = false;
    shownObjectives = 0;
    clips["root.btWidget.SpeakerName_tf"].box = {612,534,56,32.55};
    clips["root.btWidget.SubtitleText_tf"].box = {365,558,550,138.5};
    // Registration points measured in the installed DialogueMenu.
    clips["root.Menu_mc"].x = 640;
    clips["root.Menu_mc"].y = 684;
    clips[controls[replies].path].y = -216;
    clips[controls[replies].path].box = {0,0,1280,720}; // also contains non-reply art
    for (auto& response : responses) {
        auto& button = clips[response.path];
        button.visible = false;
        button.box = {480,491.4,320,156.4};
    }
    for (auto& entry : clips) entry.second.path = entry.first;
}

static bool get(Root* root, Value* v, const char* path) {
    ++reads;
    string key(path);
    if (root == previewRoot) {
        assert(key!="root.btObjectives.ObjectiveDataV" && key!="root.btObjectives.ShownObjectivesV.length");
        if (key=="root.btObjectives.numChildren") {
            v->type=3; v->integer=objectivePool;
            return true;
        }
        if (key=="root.btObjectiveItem.HUDObjectiveItemInternal_mc" || key=="root.btObjective") {
            if (refuseObjective) return false;
            v->type=10; v->object=root; destinations[v]=key;
            return true;
        }
        if (key=="root.btObjective.height") {
            v->type=5; v->number=31.65;
            return true;
        }
        if (key=="root.btList.selectedIndex") {
            v->type=3; v->integer=selectedIndex;
            return true;
        }
        if (key=="root.btList.selectedEntry.value") {
            v->type=3; v->integer=selectedValue;
            return true;
        }
        if (key == "root.btWheel.content.Menu_mc" || key == "root.btWheel.content.Menu_mc.FadeHolder_mc" ||
            key == "root.ButtonBarHolder_mc.ButtonHintBar_mc" ||
            key == "root.Menu_mc.BackgroundAndBrackets_mc.LoadPanelBrackets_mc" ||
            key == "root.Menu_mc.OptionsPanel_mc.Fader_mc.List_mc") {
            v->type=10; v->object=root; destinations[v]=key;
            return true;
        }
        if (key=="root.btList.itemsShown" || key=="root.btRow.itemIndex") {
            v->type=3; v->integer=key=="root.btList.itemsShown" ? 8 : currentRow+firstShown;
            return true;
        }
        if (key=="root.btList.ScrollUp.visible" || key=="root.btList.ScrollDown.visible") {
            v->type=2; v->boolean=key=="root.btList.ScrollUp.visible" ? firstShown>0 : firstShown+8<count;
            return true;
        }
        if (key.find("root.btWidget.SpeakerName_tf.") == 0) {
            v->type=5;
            if (key.find(".textWidth") != string::npos) v->number=52;
            else if (key.find(".textHeight") != string::npos) v->number=28.55;
            else if (key.find(".width") != string::npos) v->number=56;
            else if (key.find(".height") != string::npos) v->number=32.55;
            else return false;
            return true;
        }
        if (key.find("root.btWidget.SubtitleText_tf.") == 0) {
            const string property = key.substr(key.rfind('.')+1);
            v->type = 5;
            if (property=="width") v->number=550;
            else if (property=="height") v->number=138.5;
            else if (property=="textWidth") v->number=534;
            else if (property=="textHeight") v->number=56.1;
            else if (property=="numLines") v->number=2;
            else return false;
            return true;
        }
        assert(key != "root.btWidget.ItemDataA" && key != "root.btWidget.MessageArray");
        if (key.find("root.btWidget.ListItems_mc.ItemText") == 0 || key.find("root.CenterGroup_mc.QuickContainerWidget_mc.") == 0) {
            v->type = 10;
            v->object = root;
            destinations[v] = key;
            return true;
        }
        if (key == "root.numChildren") {
            v->type = 3;
            v->integer = 10; // nine stock groups plus the shader layer
            return true;
        }
        if (key.find("root.btSlot") == 0 || key == "root.btGroup.widget") {
            if (key != "root.btGroup.widget") currentSlot = std::stoi(key.substr(11));
            v->type = 10;
            v->object = root;
            destinations[v] = key;
            return true;
        }
        if (key == "root.loaderInfo.applicationDomain" || key == "root.btIcon.scaleY" ||
            key == "root.transform.colorTransform" || key == speakerTint) {
            v->type = 8;
            v->object = root;
            destinations[v] = key;
            return true;
        }
        destinations[v] = key;
    }
    if (emptyLocation && key == "root.LeftMeters_mc.LocationText_mc.RegionText.length") {
        v->type = 3;
        v->integer = 0;
        return true;
    }
    if (key == "root.Menu_mc.visible" || key == "root.Menu_mc.FadeHolder_mc.visible") {
        v->type = 2;
        v->boolean = clips.at(key.substr(0,key.size()-8)).visible;
        return true;
    }
    for (auto& response : responses) {
        auto& button = clips.at(response.path);
        if (key == string(response.path)+".currentLabel") {
            v->type = 6;
            v->object = const_cast<char*>(button.label);
            return true;
        }
        if (key == string(response.path)+".mouseChildren" || key == string(response.path)+".mouseEnabled") {
            v->type = 2;
            v->boolean = key == string(response.path)+".mouseChildren" ? button.children : button.mouse;
            return true;
        }
    }
    if (key == "root.transform.colorTransform") {
        assert(root == overlayRoot);
        v->type = 8;
        v->object = root;
        return true;
    }
    auto it = clips.find(key);
    if (it == clips.end()) return false;
    v->type = 10;
    v->api = root;
    v->object = &it->second;
    return true;
}
static bool display(void*, void* object, DisplayInfo* info) {
    auto& c = *static_cast<Clip*>(object);
    info->alpha = c.alpha;
    info->visible = c.visible;
    info->x = c.x;
    info->y = c.y;
    info->scaleX = info->scaleY = c.scale;
    return true;
}
static bool position(void*, void* object, const DisplayInfo* info) {
    auto& c = *static_cast<Clip*>(object);
    ++changes;
    if (info->flags == 64) {
        c.visible = info->visible;
        script << c.path << ".visible = " << (c.visible ? "true" : "false") << ";\n";
        return true;
    }
    assert(info->flags == 3 || info->flags == 24 || info->flags == 27);
    double dx = 0, dy = 0, ratio = 1;
    if (info->flags & 3) {
        dx = info->x-c.x;
        dy = info->y-c.y;
        script << c.path << ".x += " << dx << ";\n" << c.path << ".y += " << dy << ";\n";
    }
    if (info->flags & 24) {
        assert(info->scaleX == info->scaleY && info->scaleX > 0);
        ratio = info->scaleX/c.scale;
        c.scale = info->scaleX;
        script << c.path << ".scaleX = " << info->scaleX/100 << ";\n" << c.path << ".scaleY = " << info->scaleY/100 << ";\n";
    }
    auto& parent = clips.at(c.path.substr(0,c.path.rfind('.')));
    double px = parent.x+c.x, py = parent.y+c.y;
    auto transform = [&](Rect& r) {
        r = {px+dx+(r.x-px)*ratio,py+dy+(r.y-py)*ratio,r.w*ratio,r.h*ratio};
    };
    if (c.path == controls[replies].path)
        for (auto& response : responses) transform(clips.at(response.path).box);
    transform(c.box);
    c.x += dx;
    c.y += dy;
    return true;
}
static bool member(void*, void* object, const char* name, Value* v, bool isDisplay) {
    assert(!isDisplay && object == &bounds);
    string field(name);
    v->type = 5;
    if (field == "x") v->number = bounds.x;
    else if (field == "y") v->number = bounds.y;
    else if (field == "width") v->number = bounds.w;
    else if (field == "height") v->number = bounds.h;
    else return false;
    return true;
}
static void text(Root*, Value* v, const char* value) {
    v->type = 6;
    v->object = const_cast<char*>(value);
}
static void function(Root* root, Value* v, Listener* fn, void*) {
    assert(root == previewRoot && fn && fn->screen==Screen::none);
    fn->methods->invoke(fn,nullptr);
    v->type=11;
    v->object=fn;
}
static void emit(const Value& v) {
    switch (v.type) {
    case 1: script << "null"; break;
    case 2: script << (v.boolean ? "true" : "false"); break;
    case 3: script << v.integer; break;
    case 5: script << v.number; break;
    case 6: script << std::quoted(static_cast<const char*>(v.object)); break;
    case 11: script << "function(a,b,c,d,e) {}"; break;
    case 8: case 9: case 10: script << destinations.at(&v); break;
    default: assert(false);
    }
}
static void arguments(const Value* args, U32 n) {
    for (U32 i=0; i<n; ++i) {
        if (i) script << ",";
        emit(args[i]);
    }
}
static void create(Root* root, Value* v, const char* name, const Value* args, U32 n) {
    if (!name) name = "Object";
    if (refuseCreate && (root != previewRoot || string(name) != "flash.display.MovieClip")) return;
    if (root == previewRoot) {
        auto temp = "root.testObject"+std::to_string(++serial);
        script << temp << " = Type.createInstance(cast root.loaderInfo.applicationDomain.getDefinition("
               << std::quoted(name) << "),[";
        arguments(args,n);
        script << "]);\n";
        destinations[v] = temp;
        v->type = string(name).find("flash.events.") == 0 ? 8 : string(name) == "Object" ? 8 :
                  string(name).find("Data") == string::npos ? 10 : 8;
    } else {
        assert(root == overlayRoot && !n);
        assert(string(name) == "flash.display.MovieClip" || string(name) == "flash.text.TextField");
        v->type = 10;
    }
    v->api=root;
    v->object = root == previewRoot ? static_cast<void*>(v) : const_cast<char*>(name);
}
static void array(Root* root, Value* v) {
    v->type=9; v->object=v; v->api=root;
    destinations[v]="root.testArray"+std::to_string(++serial);
    script << destinations[v] << " = [];\n";
}
static bool append(void*, void* target, Value* v) {
    script << destinations.at(static_cast<Value*>(target)) << ".push(";
    emit(*v);
    script << ");\n";
    return true;
}
static bool put(void*, void* target, const char* key, const Value* v, bool) {
    script << destinations.at(static_cast<Value*>(target)) << "." << key << " = ";
    emit(*v);
    script << ";\n";
    return true;
}
static bool set(Root* root, const char* path, const Value* v, U32 flags) {
    if (root == previewRoot) {
        assert(!flags && string(path).find("root.") == 0);
        if (string(path).find("root.btSlot") == 0) currentSlot = std::stoi(string(path).substr(11));
        if (string(path)=="root.btObjectives.visible") clips.at("root.btObjectives").visible=v->boolean;
        script << path << " = ";
        emit(*v);
        script << ";\n";
        if (v->type == 10 || v->type == 8 || v->type == 9) destinations[v] = path;
        return true;
    }
    assert(root == overlayRoot && flags == 0 && (string(path).find("root.bartender") == 0 ||
               string(path).find("root.Cursor_mc.") == 0 ||
               string(path).find("root.btTint") == 0 || string(path)=="root.transform.colorTransform"));
    script << path << " = ";
    if (v->type == 8) {
        script << (string(path) == "root.btTint" ? "root.transform.colorTransform" : "root.btTint");
    } else if (v->type == 10) {
        destinations[v] = path;
        script << "new " << static_cast<const char*>(v->object) << "()";
    } else emit(*v);
    script << ";\n";
    return true;
}
static bool invoke(Root* root, const char* name, Value* out, const Value* args, U32 n) {
    string path(name);
    if (path=="root.btObjectives.getChildAt") {
        assert(root==previewRoot && n==1 && args[0].integer>=0 && args[0].integer<objectivePool);
    }
    if (path=="root.btObjectives.addChild") {
        assert(root==previewRoot && n==1 && args[0].is(10));
        ++shownObjectives;
    }
    if (path == "root.btWidget.SubtitleText_tf.getTextFormat") {
        assert(root==previewRoot && !n);
        out->type=8; out->object=root;
        destinations[out]="root.testFormat";
        script << "root.testFormat = " << path << "();\n";
        return true;
    }
    if (path == "root.btWidget.SubtitleText_tf.getLineMetrics") {
        assert(root==previewRoot && n==1 && args[0].integer<2);
        bounds = args[0].integer==0 ? Rect{6,0,534,27.55} : Rect{160.5,0,225,27.55};
        out->type = 8;
        out->api = root;
        out->object = &bounds;
        return true;
    }
    auto at = path.find(".getBounds");
    if (at != string::npos) {
        assert(n == 1 && args->object == &clips.at("root"));
        auto key = path.substr(0,at);
        if (key.find("root.btWheel.content.") == 0) key = "root"+key.substr(sizeof("root.btWheel.content")-1);
        if (key == "root.btWidget") key = controls[currentSlot].path;
        if (key == "root.RightMeters_mc.HUDActiveEffectsWidget_mc.ClipHolderInternal") key = controls[effects].path;
        if (key == "root.btList.ScrollDown" || key == "root.btList.ScrollUp") {
            bounds={pickerBox.x+26,pickerBox.y+(key=="root.btList.ScrollUp" ? 18 : 269),15,19};
        } else bounds = clips.at(key).box;
        out->type = 8;
        out->api = root;
        out->object = &bounds;
        return true;
    }
    assert(root == overlayRoot || root == previewRoot);
    if (path == "root.Menu_mc.List_mc.GetClipByIndex") {
        assert(n == 1 && (args[0].integer == 0 || args[0].integer == 1));
        clips["root.btRow"].box = {413,364+43.*args[0].integer,450,36};
    }
    if (path == "root.btList.GetClipByIndex") {
        currentRow=args[0].integer;
        clips["root.btRow"].box={pickerBox.x+16,pickerBox.y+36.2+30.25*currentRow,330,30};
    }
    if (path.find(".getChildAt") != string::npos || path.find(".GetClipByIndex") != string::npos) {
        out->type = 10;
        out->object = root;
        destinations[out] = "root.testChild";
        script << "root.testChild = ";
    }
    script << path << "(";
    arguments(args,n);
    script << ");\n";
    return true;
}
static bool save(int i, Offset value) {
    if (!writable) return false;
    offsets[i] = value;
    ++saves;
    return true;
}

int main(int argc, char**) {
    void* methods[0x3a]{};
    methods[0x2c] = (void*)text;
    methods[0x2e] = (void*)create;
    methods[0x2f] = (void*)array;
    pushBack = append;
    setMember = put;
    methods[0x30] = (void*)function;
    methods[0x31] = (void*)set;
    methods[0x32] = (void*)get;
    methods[0x39] = (void*)invoke;
    Root root{methods};
    Hud ui{{&root}};
    Root surface{methods};
    overlayRoot = &surface;
    Overlay layer{{&surface}};
    GameMenu menu{};
    MenuStack::activate(menu,Screen::none);
    assert(!menu.flags);
    MenuStack::activate(menu,Screen::hud);
    assert(menu.flags == 0x81);
    menu.flags = 0;
    MenuStack::activate(menu,Screen::dialogue);
    assert(menu.flags == 0x81);
    assert(MenuStack::permits(0,false) && MenuStack::permits(1,true));
    assert(!MenuStack::permits(1,false) && !MenuStack::permits(2,true));
    getDisplay = display;
    setDisplay = position;
    getMember = member;
    writeLayout = save;
    Editor e{};
    auto start = [&](Screen screen) {
        load();
        e.reset(screen,offsets[count]);
        visibleRows(e.panel,0);
        for (int i=e.first; i<e.end; ++i) e.items[i].saved = offsets[i];
    };
    auto tick = [&](U32 sample) { e.update(ui,sample,e.first != replies || ui.choices()); };
    auto mouse = [&](int x, int y, int buttons=0, int steps=0) {
        e.update(ui,(1<<23) | (buttons<<21) | (y<<11) | x,e.first != replies || ui.choices(),steps);
        assert(!e.failed);
    };

    script << std::setprecision(15) << "class Native {\n";
    start(Screen::hud);
    tick(0);
    tick(cancelled);
    assert(!reads && !changes && !e.visible && !saves);
    begin("edit");
    assert(layer.movie.tint(18./255,1,21./255));
    assert(layer.build());
    mouse(150,661);
    for (int i=0; i<replies; ++i) assert(e.items[i].measured);
    assert(e.hot == 0 && e.visible && !e.shown(10) && !e.shown(effects));
    assert(layer.draw(e) && layer.cursor(150,661));
    end();

    // Leave Health, then continue across empty space without another
    // redraw. The cursor must keep moving without a hover or preview.
    begin("emptyScene");
    mouse(820,105);
    assert(e.hot == -1 && !e.list && !e.missing());
    assert(layer.draw(e) && layer.cursor(e.cursorX,e.cursorY));
    const auto idleRevision = e.revision;
    mouse(880,125);
    assert(e.hot == -1 && e.revision == idleRevision && layer.cursor(e.cursorX,e.cursorY));
    end();

    begin("hideHP");
    mouse(1100,45,1);
    mouse(1100,45);
    mouse(1100,109);
    assert(e.shown(0) && !e.shown(10) && !e.shown(effects));
    mouse(1100,109,1);
    mouse(1100,109);
    assert(!e.shown(0) && !e.missing() && !clips[controls[0].path].visible);
    end();
    begin("showHP");
    tick(0);
    assert(clips[controls[0].path].visible && !e.hidden && !saves);
    changes = 0;
    end();
    begin("picker");
    e.items[replies].measured = true;
    mouse(1100,45,1);
    mouse(1100,45);
    visibleRows(e.panel,6);
    mouse(1020,234);
    assert(e.list && e.hoverRow == 10 && e.active < 0 && !saves);
    assert(layer.draw(e) && layer.cursor(1020,234));
    end();
    begin("sample");
    mouse(1020,234,1);
    mouse(1020,234);
    assert(e.list && e.sample(10));
    mouse(1100,45,1);
    mouse(1100,45);
    mouse(650,550);
    assert(!e.list && e.sample(10) && e.hot == 10 && !saves);
    assert(layer.cursor(650,550));
    end();
    // Open a separate copy of the stock HUD on demand. Only the selected
    // hidden control should appear, even if a live one is also selected.
    Root stock{methods};
    previewRoot = &stock;
    Preview layer2{{&stock}};
    PreviewState state{};
    e.previews |= 1;
    begin("subtitle");
    Value previewLayer;
    assert(layer2.build(previewLayer));
    assert(layer2.movie.tint(18./255,1,21./255,speakerTint));
    assert(state.draw(layer2,e) && state.shown == 1u<<10);
    auto length = script.str().size();
    assert(state.draw(layer2,e) && script.str().size() == length);
    end();
    e.previews &= ~1u;
    begin("measured");
    assert(e.items[10].extent.w==538 && e.items[10].extent.h>84 && e.items[10].extent.h<85 && e.items[10].extent.x==371);
    assert(layer.draw(e));
    end();
    begin("scaleLive");
    mouse(650,550,0,2);
    assert(offsets[10].zoom == 10 && e.items[10].grip.w > 591 && e.items[10].grip.w < 592);
    end();
    begin("largePreview");
    assert(state.draw(layer2,e));
    end();
    begin("resetLive");
    mouse(650,550,2);
    mouse(650,550);
    assert(!offsets[10].moved() && !e.items[10].shown.moved());
    end();
    begin("normalPreview");
    assert(state.draw(layer2,e));
    changes = saves = 0;
    end();
    begin("amberMenu");
    auto beforePanel = e;
    mouse(1100,45,1);
    mouse(370,65,1);
    mouse(370,65);
    assert(!e.list && !e.panel.held && e.panel.button.x==302);
    tick((1<<23)|(1<<24));
    tick((1<<23)|(1<<24));
    mouse(310,110);
    assert(e.list);
    visibleRows(e.panel,0);
    const int selectedY = int(e.panel.row(0).y)+10;
    mouse(290,selectedY,1);
    mouse(210,selectedY+60,1);
    mouse(210,selectedY+60);
    assert(e.list && !e.hidden && e.sample(10) && e.panel.button.x==222 && e.panel.list.x==68);
    assert(layer.movie.tint(1,.65,.15) && layer.draw(e) && layer.cursor(210,selectedY+60));
    end();
    begin("amberSample");
    assert(layer2.movie.tint(1,.65,.15,speakerTint));
    end();
    begin("greenSample");
    assert(layer2.movie.tint(18./255,1,21./255,speakerTint));
    end();
    e=beforePanel;
    offsets[count]={};
    saves=0;
    begin("previews");
    Editor demo = e;
    for (int i=0; i<replies; ++i) demo.items[i].present = false;
    // Spread overlapping controls apart for the screenshot.
    demo.items[effects].localY -= 187;
    demo.items[9].localY -= 125;
    demo.items[16].localY += 198;
    demo.items[bartender::messages].localY += 380;
    demo.items[15].localX = -310;
    demo.items[15].localY += 132;
    demo.previews = (1u<<replies)-1;
    ++demo.revision;
    assert(state.draw(layer2,demo) && state.shown == demo.previews && !state.unavailable);
    assert(demo.items[14].sampleBounds.valid() && demo.items[15].sampleBounds.valid());
    end();
    begin("settleQuest");
    assert(state.draw(layer2,demo) && shownObjectives==3);
    end();
    begin("moveQuest");
    demo.items[quests].localX += 120;
    demo.items[quests].localY += 70;
    demo.items[quests].shown.zoom = 25;
    ++demo.revision;
    assert(state.draw(layer2,demo) && state.shown == demo.previews);
    end();
    begin("off");
    demo.visible = false;
    assert(state.draw(layer2,demo) && !state.shown);
    end();
    begin("again");
    demo.visible = true;
    demo.items[10].localY -= 70;
    assert(state.draw(layer2,demo) && state.shown == demo.previews);
    end();
    listPreview = true;
    begin("dialogueBox");
    Editor boxDemo{};
    boxDemo.reset(Screen::hud);
    boxDemo.visible = true;
    boxDemo.end = count;
    auto& box = boxDemo.items[replies];
    box.measured = true;
    Remote remote{};
    remote.project(box);
    boxDemo.previews = bit(replies);
    assert(state.draw(layer2,boxDemo,maskFor(conversation)));
    end();
    listPreview = false;
    Layer wheelLayer{};
    remote.project(box);
    assert(!box.extent.differs({487,444.75,306,88.45}));
    begin("loadWheel");
    Value wheelLayerClip;
    assert(layer2.build(wheelLayerClip) && layer2.movie.tint(18./255,1,21./255));
    assert(wheelLayer.draw({&stock},conversation,boxDemo) && !wheelLayer.samples.shown);
    end();
    begin("showWheel");
    assert(wheelLayer.draw({&stock},conversation,boxDemo) && wheelLayer.samples.shown==bit(replies));
    end();
    for (const auto& response : responses) clips.at(response.path).box = {488,445,304,88};
    for (int i=0; i<15; ++i) assert(wheelLayer.draw({&stock},conversation,boxDemo));
    assert(!box.sampleBounds.differs({-152,-23,304,88}));
    box.shown = {-90,-50,25};
    ++boxDemo.revision;
    assert(remote.project(box) && !box.extent.differs({360,389.25,380,110}));
    begin("moveWheel");
    assert(wheelLayer.draw({&stock},conversation,boxDemo));
    end();
    begin("hideWheel");
    boxDemo.visible = false;
    assert(wheelLayer.draw({&stock},conversation,boxDemo) && !wheelLayer.samples.shown);
    end();
    begin("resetBox");
    Editor question{};
    question.visible = question.confirmReset = true;
    question.selectedAnswer = 1;
    Layer ask{};
    assert(ask.draw({&stock},confirmation,question) && question.promptReady());
    end();
    begin("backup");
    question.fallbackPrompt();
    assert(!question.promptReady() && layer.draw(question) && question.promptReady());
    end();
    begin("stripHover");
    question.reset(Screen::hud,{-191,218,0});
    question.visible = true;
    question.hoverAction = Panel::clear;
    Layer strip{};
    Value target;
    assert(HintBar{layer2.movie}.build(target));
    assert(strip.draw(layer2.movie,commands,question));
    end();
    begin("stripRefresh");
    assert(strip.draw(layer2.movie,commands,question));
    end();
    begin("stockList");
    question.list = true;
    question.items[0].measured = question.items[0].present = true;
    question.items[1].measured = true;
    question.cursorX=750; question.cursorY=342;
    pickerBox = question.panel.list;
    Layer listLayer{};
    listLayer.displayed=UINT32_MAX;
    Value controlsLayer;
    assert(SettingsList{layer2.movie}.build(controlsLayer));
    assert(listLayer.draw(layer2.movie,checklist,question));
    assert(question.panel.rows[0].valid() && !question.panel.up.valid() && question.panel.down.valid());
    end();
    auto pressList = [&](Rect r) {
        int x=int(pickerBox.x+r.x+r.w/2), y=int(pickerBox.y+r.y+r.h/2);
        question.cursorX=x; question.cursorY=y;
        assert(question.menuInput(ui,x,y,1,1,0) && question.panel.held);
        assert(question.menuInput(ui,x,y,0,0,0) && !question.panel.held && question.list);
    };
    auto scroll = [&](const char* method, int wheel, int arrow, int start) {
        begin(method);
        if (arrow) pressList(arrow == Panel::earlier ? question.panel.up : question.panel.down);
        if (wheel) assert(question.menuInput(ui,750,320,0,0,wheel));
        assert(question.panel.arrow==arrow && question.panel.wheel==wheel);
        firstShown=start;
        ++question.revision;
        assert(listLayer.draw(layer2.movie,checklist,question));
        assert(question.panel.rows[start].valid() && !question.panel.wheel && !question.panel.arrow);
        end();
    };
    menuSound=recordSound;
    scroll("stockWheel",-1,0,1);
    scroll("stockDown",0,Panel::later,2);
    scroll("stockUp",0,Panel::earlier,1);
    scroll("stockEnd",-12,0,12);
    assert(!question.panel.down.valid() && question.panel.rows[replies].valid());
    assert(played=="UIMenuFocus UIMenuFocus UIMenuFocus UIMenuFocus");
    played.clear();
    question.end=count;
    question.items[replies].measured=true;
    for (bool yes : {true,false}) {
        begin(yes ? "lastOn" : "lastOff");
        pressList(question.panel.rows[replies]);
        assert(question.panel.activation==replies && question.shown(replies)==yes);
        selectedValue=yes;
        ++question.revision;
        assert(listLayer.draw(layer2.movie,checklist,question));
        assert(question.panel.activation<0 && question.hoverRow==replies && question.shown(0));
        end();
    }
    assert(played=="UIMenuOK UIMenuOK");
    played.clear();
    begin("stockSync");
    question.items[replies].present=true;
    ++question.revision;
    assert(listLayer.draw(layer2.movie,checklist,question));
    end();
    assert(played.empty());
    // Feed actual key events through the menu adapter. The replay checks
    // the same indexes and stepper values in the installed Settings movie.
    auto key = [&](int device, int focus, int top, bool value=false) {
        int button = device>>1;
        selectedIndex=focus;
        firstShown=top;
        selectedValue=value;
        int x=question.cursorX, y=question.cursorY;
        assert(question.menuInput(ui,x,y,button,button,0) && question.panel.keyboard);
        ++question.revision;
        assert(listLayer.draw(layer2.movie,checklist,question));
        assert(question.hoverRow==focus && question.panel.firstRow()==top);
        assert(question.menuInput(ui,x,y,0,0,0) && question.hoverRow==focus);
    };
    question.items[18].measured=true;
    begin("keyUp");
    key(Input::up,18,12);
    assert(played=="UIMenuFocus");
    end();
    begin("keyYes");
    key(Input::rightKey,18,12,true);
    key(Input::rightKey,18,12,true);
    assert(question.sample(18) && played=="UIMenuFocus UIMenuOK");
    end();
    begin("keyNo");
    key(Input::leftKey,18,12);
    key(Input::leftKey,18,12);
    assert(!question.sample(18) && played=="UIMenuFocus UIMenuOK UIMenuOK");
    end();
    played.clear();
    begin("keyDown");
    key(Input::downKey,19,12);
    key(Input::downKey,19,12);
    assert(played=="UIMenuFocus");
    end();
    begin("keyScroll");
    for (int i=18; i>=11; --i) key(Input::up,i,i<12 ? 11 : 12);
    assert(question.panel.rows[11].valid() && !question.panel.rows[19].valid());
    end();
    menuSound=nullptr;
    begin("drag");
    mouse(150,661,1);
    mouse(230,451,1);
    assert(!saves && changes == 1);
    mouse(230,451);
    assert((offsets[0] == Offset{80,-212} && saves == 1));
    mouse(650,550,1);
    assert(e.active == 10);
    mouse(670,480,1);
    tick(0);
    assert((offsets[10] == Offset{20,-67} && saves == 2 && !e.visible && !e.previews));
    end();

    begin("restore");
    start(Screen::hud);
    tick(0);
    const int n = changes;
    tick(0);
    assert(changes == n && clips.at(controls[0].path).x == 112);
    end();
    begin("clamp");
    mouse(230,451,1);
    mouse(0,0,1);
    auto& hp = clips.at(controls[0].path);
    assert(hp.box.x == 0 && hp.box.y == 0);
    end();
    begin("cancel");
    tick(cancelled);
    assert(hp.x == 112 && saves == 2 && !e.visible && !e.previews);
    writable = false;
    mouse(230,451,2);
    assert(hp.x == 112 && saves == 2 && e.error);
    end();
    begin("reset");
    writable = true;
    mouse(230,451);
    mouse(230,451,2);
    tick(0);
    assert(hp.x == 32 && saves == 3 && !offsets[0].moved() && offsets[10].moved());
    end();

    start(Screen::dialogue);
    begin("replies");
    auto& holder = clips.at(controls[replies].path);
    tick(0);
    assert(!ui.choices() && holder.x == 0 && !e.visible);
    auto& list = clips.at(responses[3].path);
    list.visible = list.children = true;
    auto& transparent = clips.at(responses[0].path);
    transparent.visible = transparent.mouse = true;
    transparent.alpha = 0;
    transparent.box = {0,0,1280,720};
    assert(ui.choices() && ui.activeChoices == 8);
    mouse(640,550,1);
    mouse(275,410,1);
    tick(0);
    assert((saves == 4 && offsets[replies] == Offset{-365,-140} && holder.x == -365));
    end();
    begin("wide");
    list.box.x -= 240;
    list.box.w = 800;
    tick(0);
    assert(holder.x == -240 && saves == 4);
    const int wideChanges = changes;
    tick(0);
    assert(wideChanges == changes);
    end();
    begin("narrow");
    list.box.x += 240;
    list.box.w = 320;
    tick(0);
    assert(holder.x == -365 && saves == 4);
    end();
    begin("zoomReplies");
    mouse(275,410,0,2);
    tick(0);
    assert(saves==5 && holder.scale==110 && offsets[replies].zoom==10);
    assert(list.box.contains(275,410) && holder.x==-365 && holder.y==-364);
    end();
    begin("confirm");
    list.alpha = 0;
    auto& chosen = clips.at(responses[2].path);
    chosen.visible = true;
    // A read-only selection keeps its actual row position and scale.
    assert(!ui.choices());
    chosen.label = "slowHideButton";
    tick(0);
    assert(!ui.choices() && ui.fading && holder.x == -365 && holder.y == -364 && holder.scale == 110 && saves == 5);
    end();
    offsets[replies] = {-365,-140};
    begin("initialPage");
    start(Screen::dialogue);
    clips.at(responses[3].path).visible = clips.at(responses[3].path).children = true;
    tick(0);
    assert(clips[controls[replies].path].x == -365 && saves == 5);
    end();
    begin("status");
    offsets[10] = {}; // This fixture runs on a fresh HUD before the subtitle gesture.
    start(Screen::hud);
    auto& effectsClip = clips.at(controls[effects].path);
    effectsClip.box = {1163,662,23,23};
    mouse(1174,670,1);
    assert(e.active == effects);
    mouse(1024,510,1);
    mouse(1024,510);
    tick(0);
    assert((offsets[effects] == Offset{-150,-161} && saves == 6));
    assert(!offsets[3].moved());
    end();
    // The same code must handle the stock four-button wheel. Use bounds
    // from DialogueMenu with the four test captions in Fixture.hx.
    offsets[replies] = {};
    start(Screen::dialogue);
    Rect boxes[] = {{627,499.75,55,33.45},{657,472.25,56,33.45},
                    {497,472.25,145,33.45},{487,444.75,183,33.45}};
    for (int i=0; i<4; ++i) {
        auto& button = clips.at(responses[i].path);
        button.box = boxes[i];
        button.mouse = button.visible = true;
    }
    auto& wheel = clips.at(controls[replies].path);
    wheel.visible = false;
    assert(!ui.choices());
    wheel.visible = true;
    begin("wheel");
    mouse(650,521,1);
    assert(ui.activeChoices == 15 && e.active == replies);
    assert(e.area.x == 487 && e.area.y == 444.75 && e.area.w == 226 && e.area.h > 88);
    mouse(530,431,1);
    mouse(530,431);
    tick(0);
    assert((wheel.x == -120 && wheel.y == -306 && offsets[replies] == Offset{-120,-90}));
    end();
    begin("wheelHide");
    for (auto& response : responses) clips.at(response.path).label = "hideButton";
    clips.at(responses[2].path).label = "slowHideButton";
    assert(!ui.choices() && ui.fading);
    tick(0);
    assert(wheel.x == -120 && wheel.y == -306);
    end();
    begin("wheelOff");
    for (auto& response : responses) clips.at(response.path).label = "";
    for (auto& response : responses) clips.at(response.path).visible = false;
    tick(0);
    assert(wheel.x == 0 && wheel.y == -216);
    end();
    start(Screen::hud);
    begin("grow");
    mouse(150,661,0,4);
    assert(offsets[0].zoom==20 && e.items[0].grip.contains(150,661));
    const int priorChanges = changes;
    tick(0);
    tick(0);
    assert(changes==priorChanges && clips.at(controls[0].path).scale==120);
    end();
    begin("shrink");
    mouse(150,661,0,-8);
    tick(0);
    assert(offsets[0].zoom==-20);
    end();
    begin("original");
    mouse(150,661,2);
    tick(0);
    assert(!offsets[0].moved() && clips.at(controls[0].path).scale==100);
    end();
    const int layoutSaves = saves;
    script << "}\n";
    if (argc > 1) std::cout << script.str();

    // Preview selection is transient even if no layout is written.
    start(Screen::hud);
    mouse(1110,42,1);
    mouse(1110,42);
    mouse(300,650,1);
    assert(!e.list && e.active < 0);
    mouse(300,650);
    for (int i=0; i<replies; ++i) {
        auto toggle = [&] {
            if (!e.list) {
                mouse(1110,42,1);
                mouse(1110,42);
            }
            visibleRows(e.panel,i < 12 ? i : 12);
            mouse(1110,int(e.panel.row(i).y)+10,1);
            mouse(1110,int(e.panel.row(i).y)+10);
        };
        bool live = e.shown(i);
        toggle();
        assert(e.shown(i) != live && e.list && e.sample(i) != live);
        if (live) assert(!clips[controls[i].path].visible);
        else assert(e.missing() == (1u<<i));
        assert(layer.draw(e));
        toggle();
        assert(e.shown(i) == live && !e.sample(i) && e.list && saves == layoutSaves);
    }
    tick(cancelled);
    // Only a companion is visible. Restore that clip on cancellation
    // without exposing the hidden regular messages or tutorial.
    auto& prompt = clips.at(controls[18].third);
    prompt.visible = true;
    mouse(100,50);
    assert(e.shown(18) && e.hot == 18);
    e.toggle(ui,18);
    assert(!prompt.visible && e.items[18].concealed == 4 && !e.shown(18));
    prompt.visible = true;
    mouse(100,50);
    assert(!prompt.visible);
    tick(cancelled);
    assert(prompt.visible && !clips.at(controls[18].path).visible && !clips.at(controls[18].second).visible);
    assert(!e.items[18].concealed && !e.hidden);
    // The live location holder can be visible while its text is empty.
    emptyLocation = true;
    mouse(150,661);
    assert(!e.items[2].present);
    // A HUD replacement missing the icon class must leave the other samples usable.
    refuseCreate = true;
    PreviewState incomplete{};
    e.previews = (1u<<effects) | (1u<<10);
    assert(incomplete.draw(layer2,e) && incomplete.unavailable == (1u<<effects));
    assert(incomplete.shown == (1u<<10) && !e.failed);
    // A measured loot preview stays tied to its anchor even when dragged
    // from an area outside the empty widget's default grip.
    refuseCreate = false;
    auto& loot = e.items[14];
    clips.at(controls[14].path).box = {758,250,270,186};
    e.previews = 1u<<14;
    assert(incomplete.draw(layer2,e) && loot.grip.h == 186 && loot.grip.y == 250);
    mouse(825,411,1);
    assert(e.active == 14);
    mouse(800,335,1);
    assert(loot.grip.x == 733 && loot.grip.y == 174 && loot.grip.h == 186);
    tick(cancelled);
    assert(!loot.sampleBounds.valid() && !e.missing() && !loot.shown.moved());
    refuseCreate = true;
    assert(!layer.build() && !e.visible && saves == layoutSaves);
    // Wheel input never touches the layout over the picker. During a
    // drag it travels with the clip until commit, including after reload.
    start(Screen::hud);
    mouse(1100,45,1);
    mouse(1100,45);
    mouse(1100,410,0,4);
    assert(e.list && saves==layoutSaves);
    tick(0);
    mouse(150,661,1);
    mouse(230,451,1,2);
    assert(e.active==0 && e.items[0].shown.zoom==10 && !offsets[0].zoom);
    mouse(240,460,1);
    tick(0);
    assert(offsets[0].zoom==10 && saves==layoutSaves+1);
    start(Screen::hud);
    tick(0);
    assert(clips[controls[0].path].scale==110);
    mouse(240,460,0,100);
    assert(offsets[0].zoom==100);
    mouse(240,460,0,-100);
    assert(offsets[0].zoom==-50);
    writable = false;
    mouse(240,460,0,1);
    assert(e.error && clips[controls[0].path].scale==50 && offsets[0].zoom==-50);
    writable = true;
    mouse(240,460,2);
    assert(!offsets[0].moved());
    tick(0);
    mouse(150,661,1,3);
    tick(cancelled);
    assert(clips[controls[0].path].scale==100 && !offsets[0].moved());
    // A long page may have to shrink temporarily to fit the screen.
    offsets[replies] = {0,0,100};
    start(Screen::dialogue);
    auto& wide = clips.at(responses[3].path);
    wide.visible = wide.children = true;
    wide.box = {240,491.4,800,156.4};
    tick(0);
    assert(e.items[replies].shown.zoom==60 && wide.box.w<=1280.01);
    const int wideWrites = changes;
    tick(0);
    assert(changes==wideWrites && e.items[replies].saved.zoom==100);
    wide.box.w=512;
    wide.box.x=384;
    tick(0);
    assert(e.items[replies].shown.zoom==100 && wide.box.w==640);
    // A click opens on release. A drag changes just the menu position,
    // including when started on a Settings row and released over a HUD item.
    start(Screen::hud);
    mouse(1110,45,1);
    mouse(1112,46,1);
    assert(!e.list && e.panel.held && !e.panel.dragging);
    mouse(1112,46);
    assert(e.list && !e.hidden);
    mouse(1178,109,1);
    mouse(0,0,1);
    assert(e.panel.dragging && e.panel.list.x==2 && e.panel.button.y==2);
    mouse(0,0);
    assert(!e.hidden && e.list && e.active==-1 && offsets[count].moved());
    Offset savedPanel = offsets[count];
    // Move the bar by itself, then reopen the list with H. Each opening
    // chooses the nearest position to the centre of both buttons.
    const int handle = int(e.panel.button.x)+10;
    mouse(handle,12,1);
    mouse(handle,12);
    assert(!e.list);
    mouse(handle,12,1);
    mouse(handle+410,12,1);
    mouse(handle+410,12);
    tick((1u<<23)|(1u<<24));
    assert(e.list && e.panel.list.x==412 && e.panel.list.y==40);
    mouse(0,0);
    tick((1u<<23)|(1u<<24));
    mouse(handle+410,12,1);
    mouse(handle,12,1);
    mouse(handle,12);
    assert(!e.list && e.panel.saved==savedPanel);
    tick(0);
    start(Screen::hud);
    assert(e.panel.button.y==2 && e.panel.saved==savedPanel);
    int bx = int(e.panel.button.x)+10;
    mouse(bx,12,1);
    mouse(1279,719,1);
    tick(cancelled);
    assert(e.panel.button.y==2 && e.panel.saved==savedPanel);
    mouse(bx,12,1);
    mouse(1279,719,1);
    tick(0);
    start(Screen::hud);
    assert(e.panel.button.y==686 && e.panel.button.x+e.panel.button.w==1278);
    mouse(1200,703,1);
    mouse(1200,703);
    assert(e.list && e.panel.list.y+e.panel.list.h<e.panel.button.y);
    mouse(1200,703,2);
    assert(e.panel.button.x==Panel::home.x && !offsets[count].moved());
    tick(0);
    writable = false;
    mouse(1100,45,1);
    mouse(350,335,1);
    mouse(350,335);
    assert(e.error && e.panel.button.x==Panel::home.x && !e.panel.held);
    writable = true;
    for (int x=0; x<=1280; x+=40) for (int y=0; y<=720; y+=40) {
        e.panel.reset({x-int(Panel::home.x),y-int(Panel::home.y)});
        Rect box = e.panel.strip().include(e.panel.list);
        assert(box.x>=2 && box.y>=2 && box.x+box.w<=1278 && box.y+box.h<=718);
        assert(!e.panel.strip().intersect(e.panel.list).valid());
        auto bar = e.panel.strip(), list = e.panel.list;
        const double centre = bar.x+bar.w/2;
        if (centre-list.w/2 < 2) assert(list.x==2);
        else if (centre+list.w/2 > 1278) assert(list.x+list.w==1278);
        else assert(list.x+list.w/2==centre);
        if (bar.y+bar.h+Panel::gap+list.h<=718) assert(list.y==bar.y+bar.h+Panel::gap);
        else assert(list.y+list.h+Panel::gap==bar.y);
    }
    // Ignore dormant reticle ticks and empty compass masks. A timeline
    // change must move the frame even if the pointer hasn't moved.
    start(Screen::hud);
    auto& reticle = clips["root.CenterGroup_mc.HUDCrosshair_mc.CrosshairBase_mc.CrosshairClips_mc"];
    reticle.box = {621,341,38,38};
    auto& ticks = clips["root.CenterGroup_mc.HUDCrosshair_mc.CrosshairBase_mc.CrosshairTicks_mc"];
    ticks.visible=false;
    ticks.box={600,320,80,80};
    auto& bar = clips["root.BottomCenterGroup_mc.CompassWidget_mc.CompassBar_mc"];
    bar.box={488,652,304,8};
    clips["root.BottomCenterGroup_mc.CompassWidget_mc.OtherMarkerHolder_mc"].box={222,660,600,33};
    clips["root.BottomCenterGroup_mc.CompassWidget_mc.OtherMask_mc"].box={470,572,340,112};
    mouse(640,360);
    assert(e.hot==13 && e.items[13].extent.w==38 && e.items[8].extent.w==340 && e.items[8].extent.h==32);
    U32 rev = e.revision;
    ticks.visible=true;
    mouse(640,360);
    assert(e.items[13].extent.w==80 && e.revision>rev);
    // The HUD coordinates live dialogue by numbers.
    for (auto& saved : offsets) saved = {};
    start(Screen::hud);
    e.end = count;
    Remote page{};
    Workspace ws{ui,page};
    visibleRows(e.panel,12);
    auto point = [&](int x,int y,int buttons=0, int wheel=0) {
        e.update(ws,(1<<23)|(buttons<<21)|(y<<11)|x,true,wheel);
        assert(!e.failed);
    };
    auto click = [&](int x,int y) { point(x,y,1); point(x,y); };
    auto repliesTick = [&]() {
        page.repliesFrame(ui,e.visible,e.hidden & bit(replies),e.items[replies].shown);
    };
    point(500,500);
    assert(!e.shown(replies) && e.items[replies].measured);
    click(1100,45);
    click(1100,int(e.panel.row(replies).y)+10);
    assert(e.sample(replies) && (layersFor(e)&bit(conversation)));
    click(1100,45);
    point(650,555,1);
    point(520,405,1);
    point(520,405);
    assert(offsets[replies].moved() && e.items[replies].extent.y < 400);
    auto savedReplies = offsets[replies];
    e.update(ws,0,true);
    assert(!e.visible && !e.previews);
    auto& choice = clips.at(responses[0].path);
    choice.visible = choice.children = true;
    point(1100,45);
    repliesTick();
    click(1100,45);
    assert(e.list && e.shown(replies) && e.shown(0) && !e.sample(replies));
    assert(page.live.shown == savedReplies);
    click(1100,int(e.panel.row(replies).y)+10);
    repliesTick();
    assert(!clips[controls[replies].path].visible && !e.shown(replies));
    click(1100,45);
    point(150,661,1);
    point(275,520,1);
    point(275,520);
    assert(offsets[0].moved() && offsets[replies] == savedReplies);
    e.update(ws,0,true);
    repliesTick();
    assert(clips[controls[replies].path].visible);
    choice.visible = false;
    repliesTick();
    auto savedHealth = offsets[0];
    point(790,240);
    click(975,45);
    assert(e.confirmReset && offsets[0] == savedHealth);
    assert((layersFor(e) & bit(confirmation)) && !e.promptReady());
    auto answers = [&]() {
        e.answers[0] = {413,364,450,36};
        e.answers[1] = {413,407,450,36};
    };
    click(640,380); // input before the movie is ready must never confirm
    answers();
    point(500,500,0,2);
    click(975,45);
    assert(e.confirmReset && e.selectedAnswer==1 && e.active<0);
    point(640,380,1);
    point(640,425);
    assert(e.confirmReset && e.selectedAnswer==1);
    click(640,425);
    assert(!e.confirmReset && offsets[0] == savedHealth);
    click(975,45);
    for (int i=0;i<9;++i) point(640,380);
    assert(e.confirmReset && e.backupPrompt && !e.promptReady() && offsets[0] == savedHealth);
    assert(layer.draw(e) && e.promptReady());
    click(640,406);
    assert(!e.confirmReset && offsets[0] == savedHealth);
    played.clear();
    menuSound=recordSound;
    point(200,200,256); // R
    point(200,200,256);
    assert(e.confirmReset && !e.backupPrompt);
    point(640,380,16); // Escape cancels even if the movie failed to load
    assert(!e.confirmReset && e.visible && offsets[0] == savedHealth);
    assert(played=="UIMenuPopUpGeneric UIMenuCancel");
    played.clear();
    click(975,45);
    answers();
    point(20,30,32); // up
    assert(e.selectedAnswer==0);
    point(20,30,64); // down
    point(20,30,128); // enter
    assert(!e.confirmReset && offsets[0] == savedHealth);
    assert(played=="UIMenuPopUpGeneric UIMenuFocus UIMenuFocus UIMenuCancel");
    played.clear();
    click(975,45);
    answers();
    click(640,380);
    assert(!e.confirmReset && !offsets[0].moved() && !offsets[replies].moved());
    assert(played=="UIMenuPopUpGeneric UIMenuOK");
    played.clear();
    e.update(ws,0,true);

    // The right arrow occupies bit 31. Drive the complete unsigned
    // sample, repeat clock, focus transfer and cursor hit testing together.
    start(Screen::hud);
    Input keyboard{};
    auto keyFrame = [&](U32 keys, U32 ms) {
        assert(!keyboard.keyboard(keys,Screen::hud));
        e.update(ui,keyboard.sample(Screen::hud),true,0,ms);
        assert(e.visible && !e.failed);
    };
    keyFrame(Input::b|1,0);
    keyFrame(0,10);
    keyFrame(Input::h,20);
    assert(e.list && e.panel.keyboard && played=="UIMenuOK");
    e.hoverRow=0;
    keyFrame(0,30);
    keyFrame(Input::downKey,40);
    assert(e.panel.key==vkDown);
    e.panel.key=0;
    e.hoverRow=1;
    keyFrame(Input::downKey,389);
    assert(e.panel.key==0 && e.hoverRow==1);
    keyFrame(Input::downKey,390);
    assert(e.panel.key==vkDown);
    e.panel.key=0;
    keyFrame(Input::downKey,479);
    assert(!e.panel.key);
    keyFrame(Input::downKey,480);
    assert(e.panel.key==vkDown);
    keyFrame(Input::rightKey,490);
    assert(e.panel.key==vkRight);
    e.panel.key=0;
    keyFrame(Input::rightKey,1090);
    assert(!e.panel.key);
    keyFrame(Input::leftKey,1100);
    assert(e.panel.key==vkLeft);
    e.panel.key=0;
    keyboard.x=2200;
    keyboard.y=2*int(e.panel.row(3).y+10);
    keyFrame(0,1110);
    assert(!e.panel.keyboard && e.hoverRow==3);
    keyFrame(Input::up,1120);
    e.hoverRow=2;
    e.panel.key=0;
    keyFrame(0,1130);
    assert(e.panel.keyboard && e.hoverRow==2);
    keyFrame(Input::h,1150);
    assert(!e.list && !e.panel.keyboard && !e.panel.repeat && played=="UIMenuOK UIMenuCancel");
    keyFrame(Input::rightKey,1160);
    assert(!e.panel.key && !e.list);
    menuSound=nullptr;
    e.update(ui,cancelled,true);
    // No two native shaded samples can share a rectangular mask.
    U32 assigned=0;
    for (int i=0; i<commands; ++i) {
        U32 mask=maskFor(i);
        assert(mask && !(assigned & mask));
        if (layers[i].shade) assert(!(mask & (mask-1)));
        assigned |= mask;
    }
    assert(assigned==bit(count)-1 && maskFor(regular)==(bit(replies)-1)-
        (bit(bartender::loot)|bit(radiation)|bit(enemy)|bit(grenades)|bit(flashlight)|bit(compassBar)|bit(bartender::messages)|
         bit(captions)|bit(quests)));
    assert(maskFor(warningLayer)==(bit(radiation)|bit(enemy)) &&
           layers[warningLayer].color==Palette::warning && !layers[warningLayer].shade);
    Editor warnings{};
    warnings.reset(Screen::hud);
    warnings.visible = true;
    warnings.items[radiation].measured = warnings.items[enemy].measured = true;
    for (U32 selected : {bit(radiation),bit(enemy),bit(radiation)|bit(enemy)}) {
        warnings.previews = selected;
        assert(layersFor(warnings)==(bit(commands)|bit(warningLayer)));
    }
    warnings.items[radiation].present = true;
    warnings.previews = bit(radiation);
    assert(layersFor(warnings)==bit(commands));
    assert(maskFor(subtitleLayer)==bit(captions) && layers[subtitleLayer].color==Palette::neutral);
    assert(maskFor(questLayer)==bit(quests) && layers[questLayer].shade);
    // The heading remains usable before SWFLoad finishes. A late animation
    // extends the grab bounds upwards and shades just the bracketed panel.
    load();
    refuseCreate=false;
    Editor questDemo{};
    questDemo.reset(Screen::hud);
    questDemo.visible=true;
    auto& q=questDemo.items[quests];
    q.measured=true;
    q.scaleX=q.scaleY=1;
    q.groupX=64; q.groupY=36;
    q.localX=-3; q.localY=208;
    questDemo.previews=bit(quests);
    objectivePool=0; // movie library fallback before the row pool initializes
    clips["root.btWidget.UpdateType_tf"].box = {61,244,91,30.35};
    clips["root.btWidget.QuestName_tf"].box = {61,263,219,42};
    clips["root.btLayer"].box = {61,244,500,166.95};
    PreviewState questState{};
    Background questMask{};
    questMask.flags=3;
    questMask.clear();
    auto advanceQuest=[&](){
        assert(questState.draw(layer2,questDemo,maskFor(questLayer),false,&questMask));
    };
    for (int i=0; i<22; ++i) advanceQuest();
    assert(questState.shown==bit(quests) && q.extent.y==244 && !questMask.bottom && shownObjectives==3);
    assert(q.extent.w==347 && q.extent.contains(395,406) && !q.extent.contains(395,412));
    clips["root.btQuestPanel"].box = {64,77,221.6,157};
    clips["root.btLayer"].box = {61,77,500,333.95};
    for (int i=0; i<5; ++i) advanceQuest();
    assert(q.extent.y==77 && q.grip.contains(95,100) && q.grip.contains(95,260) && q.grip.contains(395,406));
    assert(q.sampleBounds.h>333.9 && q.sampleBounds.h<334 && q.move({},q.extent,0,600).y==309);
    assert(questMask.left>0 && questMask.right<.46 && questMask.top==0 &&
           questMask.bottom>.47 && questMask.bottom<.48);
    questDemo.visible=false;
    advanceQuest();
    questDemo.visible=true;
    advanceQuest();
    assert(shownObjectives==3);
    // A replacement HUD without row artwork can still show the title and panel.
    questState={};
    objectivePool=4;
    refuseObjective=true;
    advanceQuest();
    assert(questState.shown==bit(quests) && !q.extent.contains(395,406) && q.extent.contains(95,100));
    refuseObjective=false;
    Background mask{};
    mask.flags=7;
    mask.crop({200,110,400,200},{250,160,300,50});
    assert(mask.flags==7 && mask.left==.125f && mask.right==.875f && mask.top==.25f && mask.bottom==.5f);
    Background containerMask{};
    containerMask.flags=3;
    containerMask.crop({60,28,270,230},{60,60,270,156});
    assert(containerMask.left==0 && containerMask.right==1 && containerMask.top==float(32./230) &&
           containerMask.bottom==float(188./230) && containerMask.flags==3);
    // Centre, breakaway, matching another item's edge, hidden item exclusion.
    Editor snap{};
    snap.reset(Screen::hud);
    snap.area={10,10,100,50}; snap.active=0;
    double dx=583, dy=322;
    snap.align(dx,dy);
    assert(snap.guideX==640 && snap.guideY==360 && dx==580 && dy==325);
    dx=627; dy=353;
    snap.align(dx,dy);
    assert(snap.guideX==640 && snap.guideY==360 && dx==630 && dy==350);
    dx=534; dy=297;
    snap.align(dx,dy);
    assert(snap.guideX==640 && snap.guideY==360 && dx==530 && dy==300);
    dx=586; dy=330;
    snap.align(dx,dy);
    assert(snap.guideX<0 && snap.guideY<0 && dx==586 && dy==330);
    snap.items[3].extent={200,225,120,30};
    snap.items[3].measured=snap.items[3].present=true;
    dx=93; dy=202;
    snap.align(dx,dy);
    assert(dx==90 && dy==205 && snap.guideX==200 && snap.guideY==240);
    snap.hidden=bit(3);
    snap.align(dx,dy);
    assert(snap.guideX<0 && snap.guideY<0);
    if (argc == 1) std::cout << "Native HUD movement, persistence, recovery, wheel and reply list transitions passed.\n";
}
