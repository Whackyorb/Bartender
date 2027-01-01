// Synthetic Windows game host. Exercise registration, movie identification,
// load boundaries, saved positions and the original poll calls.
#include "runtime.h"
#include "scaleform.h"
#include "layout.h"
#include "menu.h"
#include "layers.h"
using namespace bartender;
using namespace bartender::gfx;

static bool equal(const char* a, const char* b) {
    while (*a && *a == *b) { ++a; ++b; }
    return *a == *b;
}
static bool (*callback)(View*, Value*);
static bool registerPlugin(const char* name, decltype(callback) fn) {
    callback = fn;
    return equal(name,"Bartender");
}
static void (*message)(Message*);
static U32 handle() { return 7; }
static bool listen(U32 plugin, const char* sender, decltype(message) fn) {
    message = fn;
    return plugin == handle() && equal(sender,"F4SE");
}
static void* query(U32 id) {
    static Messaging events{1, listen};
    static Scaleform sf{1, registerPlugin};
    if (id == 1) return &events;
    return id == 2 ? &sf : nullptr;
}
static void send(U32 type, bool success=false) {
    Message event{"F4SE",type,1,reinterpret_cast<void*>(uintptr_t(success))};
    message(&event);
}
static Listener *tick;
static int polls, reads, writes, unexpected, subscriptions;
static bool isHud, exists;
static int pluginQueries;
static bool stockOnly;
static const void* pluginInfo(const char* name) {
    if (!equal(name,"F3dialog")) ++unexpected;
    ++pluginQueries;
    return stockOnly ? nullptr : &pluginQueries;
}
static int slots, labels;
static double x, y, scale = 100;
static MenuStack::Factory factory, privateFactory[layerCount];
static int expectedLayer;
static bool shade, cursorHidden, listFrame;
static View surface, previewSurface;
static bool previewHidden, noTarget, expectHUD;
static HudRenderer::Model flat{}, hud{};
static struct { Background shader; Byte padding[0xb0-sizeof(Background)]; } filter;
static int colorCalls;
static int tintChannels, editorTints, previewTints;
static void* targetEntry;
static GameMenu menu;
static bool layerLoaded, onStack;
static int registration;
static Byte ui[0x250];
static void* allocate(void*, size_t size, U32 align) {
    if (size != sizeof(menu) || align) ++unexpected;
    return &menu;
}
extern "C" {
__declspec(dllimport) U32 GetEnvironmentVariableA(const char*,char*,U32);
__declspec(dllimport) void* LoadLibraryA(const char*);
__declspec(dllimport) void* GetProcAddress(void*, const char*);
__declspec(dllimport) void ExitProcess(U32);
__declspec(dllimport) void RaiseException(U32, U32, U32, const uintptr_t*);
__declspec(dllimport) void* AddVectoredExceptionHandler(U32, int (*)(U32**));
extern void *gameUI, *gameQueue, *gameManager, *gameHeap;
extern HudRenderer::Model *flatScreen, *hudScreen;
__declspec(dllimport) Byte* GetModuleHandleA(const char*);
void* internFixture(const void** dst, const char* title) {
    *dst = title;
    return dst;
}
void registerFixture(void* context, const char* name, MenuStack::Factory f, uintptr_t zero) {
    if (context != ui || zero) ++unexpected;
    for (int i=0;i<layerCount;++i) if (equal(name,layers[i].name)) {
        if (privateFactory[i]) ++unexpected;
        privateFactory[i] = f;
        return;
    }
    if (!equal(name,"BartenderMenu")) ++unexpected;
    ++registration;
    factory = f;
}
GameMenu* ctorFixture(void* mem) {
    if (mem != &menu) ++unexpected;
    menu = {};
    menu.renderer = flat.name;
    return &menu;
}
void createTargetFixture(void** owner, Value* layer) {
    if (owner != &menu.filterHolder || *owner || !layer->is(10) || layer->object != &previewSurface) ++unexpected;
    if (shade != (layers[expectedLayer].shade && !(stockOnly && expectedLayer==conversation))) ++unexpected;
    if ((expectedLayer == checklist) != listFrame) ++unexpected;
    if (cursorHidden) ++unexpected;
    filter.shader.flags = shade ? 3 : 2;
    if (!noTarget) *owner = &filter;
}
void colorTargetFixture(void* target, bool hostile) {
    if (target != &filter || expectedLayer == subtitleLayer ||
        hostile != (layers[expectedLayer].color == Palette::warning)) ++unexpected;
    ++colorCalls;
}
void whiteTargetFixture(void* target, const float* rgb, float strength) {
    if (target != &filter || expectedLayer != subtitleLayer || !rgb ||
        rgb[0] != 1 || rgb[1] != 1 || rgb[2] != 1 || strength != 1) ++unexpected;
    ++colorCalls;
}
void* allocateTargetListFixture(Byte* heap, size_t size, size_t alignment, bool aligned) {
    if (heap != GetModuleHandleA(nullptr)+mainHeap || size != sizeof(void*) || alignment || aligned) ++unexpected;
    return &targetEntry;
}
bool loadFixture(void* context, GameMenu* owner, View** view, const char* asset,
                 const char* path, U32 mode, float opacity, bool enabled) {
    if (context != gameManager || owner != &menu || view != &menu.movie ||
        !equal(path,"root1") || mode != 2 || opacity != 0 || !enabled) ++unexpected;
    if (menu.depth != 11) {
        if (!equal(asset,layers[expectedLayer].asset) || menu.depth != layers[expectedLayer].depth) ++unexpected;
        shade = cursorHidden = listFrame = false;
        if (expectHUD != (menu.renderer == hud.name && menu.flags == HudRenderer::customRendering)) ++unexpected;
        const int before = subscriptions;
        if (!callback(&previewSurface,nullptr) || subscriptions != before) ++unexpected;
        *view = &previewSurface;
        return true;
    }
    // The renderer must already be flat when Scaleform loads CursorMenu.
    if (!equal(asset,"CursorMenu") || menu.renderer != flat.name || menu.flags) ++unexpected;
    *view = &surface;
    layerLoaded = true;
    return true;
}
void sendFixture(void* queue, const char** name, U32 type) {
    if (queue != gameQueue || !equal(*name,"BartenderMenu") || type != (onStack ? 3u : 1u))
        ++unexpected;
    onStack = type == 1;
    if (onStack && factory() != &menu) ++unexpected;
}
bool openFixture(void* context, const char** name) {
    return context == ui && equal(*name,"BartenderMenu") && onStack;
}
extern void (*pollKeys)(Keyboard*,float);
extern void (*pollPointer)(Mouse*,float);

void keyboardFixture(Keyboard* k, float dt) {
    if (dt == 1 && k->now[leftCtrl] == 1) ++polls;
}
void mouseFixture(Mouse* m, float dt) {
    if (dt == 2 && m->now == 1 && m->dx == 35) ++polls;
}
bool displayFixture(void* api, void* data, DisplayInfo* info) {
    ++reads;
    if (!exists || api != &x || data != &y) return false;
    info->visible = true;
    info->alpha = 100;
    info->scaleX = info->scaleY = scale;
    info->x = x;
    info->y = y;
    return true;
}
bool positionFixture(void* api, void* data, const DisplayInfo* info) {
    ++writes;
    if (!exists || api != &x || data != &y || info->flags != (scale==100 ? 27 : 3)) ++unexpected;
    if (info->flags & 24) {
        if (info->scaleX != 115 || info->scaleY != 115) ++unexpected;
        scale = info->scaleX;
    }
    x = info->x;
    y = info->y;
    return true;
}
}
static void string(Root*, Value* v, const char* s) {
    v->type = 6;
    v->object = const_cast<char*>(s);
}
static void create(Root* root, Value* v, const char* name, const Value*, U32 n) {
    if (root != previewSurface.root || (!equal(name,"flash.display.MovieClip") && !equal(name,"flash.text.TextField")) || n) ++unexpected;
    v->type = 10;
    v->object = &previewSurface;
}
static void function(Root*, Value* v, Listener* fn, void*) {
    v->type = 11;
    v->object = fn;
}
static bool get(Root* root, Value* v, const char* path) {
    if ((root == surface.root || root == previewSurface.root) &&
        equal(path,expectedLayer == subtitleLayer ? speakerTint : "root.transform.colorTransform")) {
        v->type = 8;
        v->object = root;
        return true;
    }
    if (root == previewSurface.root && (equal(path,"root.bartender") || equal(path,"root.Menu_mc") || equal(path,"root.Cursor_mc") ||
        equal(path,"root.ButtonBarHolder_mc.ButtonHintBar_mc") ||
        equal(path,"root.Menu_mc.BackgroundAndBrackets_mc.LoadPanelBrackets_mc") ||
        equal(path,"root.Menu_mc.OptionsPanel_mc.Fader_mc.List_mc"))) {
        v->type = 10;
        v->object = &previewSurface;
        return true;
    }
    bool response = false;
    if (slots) {
        response = equal(path,controls[replies].path);
        if (equal(path,"root.Menu_mc.visible") || equal(path,"root.Menu_mc.FadeHolder_mc.visible")) {
            v->type = 2;
            v->boolean = true;
            return true;
        }
        for (int i=0; i<slots; ++i) {
            const auto& b = responses[i];
            if (equal(path,b.path)) response = true;
            if (equal(path,Hud::Path(b.path,".mouseChildren").value)) {
                v->type = 2;
                v->boolean = true;
                return true;
            }
            if (equal(path,Hud::Path(b.path,".currentLabel").value)) {
                // Match GFx's managed string indirection.
                static const char* name = "showButton";
                v->type = 0x46;
                v->api = &x;
                v->object = &name;
                ++labels;
                return true;
            }
        }
    }
    if (response || (layerLoaded && equal(path,"root.Cursor_mc")) || (isHud && (equal(path,"root.LeftMeters_mc.HPMeter_mc") ||
                  equal(path,"root.RightMeters_mc.ActionPointMeter_mc")))) {
        v->type = 10;
        v->api = &x;
        v->object = &y;
        return true;
    }
    return false;
}
static bool set(Root* root, const char* key, const Value* v, U32 flags) {
    if (!flags && (root == surface.root || root == previewSurface.root)) {
        if (equal(key,"root.btTint") && v->is(8) && v->object == root) {
            tintChannels = 0;
            return true;
        }
        if (v->type == 5) {
            if (root == previewSurface.root && expectedLayer == checklist && equal(key,"root.btFrame.y")) {
                listFrame = v->number == 1.5;
                return listFrame;
            }
            if (equal(key,"root.btTint.redMultiplier") && v->number == .25) tintChannels |= 1;
            else if (equal(key,"root.btTint.greenMultiplier") && v->number == 1) tintChannels |= 2;
            else if (equal(key,"root.btTint.blueMultiplier") && v->number == .5) tintChannels |= 4;
            else ++unexpected;
            return true;
        }
        if (equal(key,expectedLayer == subtitleLayer ? speakerTint : "root.transform.colorTransform") &&
            v->is(8) && v->object == root && tintChannels == 7) {
            if (root == surface.root) ++editorTints;
            else ++previewTints;
            return true;
        }
    }
    if (root == previewSurface.root && !flags) {
        if (equal(key,"root.bartender.bUseShadedBackground") || equal(key,"root.btLayer.bUseShadedBackground")) {
            shade = v->type == 2 && v->boolean;
            return true;
        }
        if (equal(key,"root.Cursor_mc.visible")) {
            cursorHidden = v->type == 2 && !v->boolean;
            return true;
        }
        if (equal(key,"root.mouseChildren") || equal(key,"root.btWidget")) return true;
        if ((expectedLayer == commands || expectedLayer == checklist) && (v->is(10) || v->type == 2 || v->type == 3)) return true;
    }
    if (root == previewSurface.root && equal(key,"root.btLayer") && v->object == &previewSurface && !flags)
        return true;
    if (root == previewSurface.root && equal(key,"root.alpha") && v->type == 3 && v->integer == 0 && !flags) {
        previewHidden = true;
        return true;
    }
    ++unexpected;
    return false;
}
static bool invoke(Root* root, const char* path, Value*, const Value* args, U32 n) {
    if (root == previewSurface.root && expectedLayer == checklist &&
        (equal(path,"root.addChildAt") || equal(path,"root.bartender.addChild"))) return true;
    if (root == previewSurface.root && equal(path,"root.addChild") && n == 1 && args->object == &previewSurface)
        return true;
    if (!equal(path,slots ? "root.Menu_mc.addEventListener" : "root.addEventListener") || n != 4 || !args[0].is(6) ||
        !equal(static_cast<char*>(args[0].object),"enterFrame") || !args[1].is(11) ||
        args[2].type != 2 || args[2].boolean || args[3].type != 3 || args[3].integer != -100) {
        ++unexpected;
        return false;
    }
    tick = static_cast<Listener*>(args[1].object);
    ++subscriptions;
    return true;
}
static void advance(View& view) {
    Args call{nullptr,&view,nullptr,nullptr,nullptr,0};
    tick->methods->invoke(tick,&call);
}
static bool observed;
static int resumeTest(U32** exception) {
    if (**exception != 0xc0000094) return 0;
    observed = true;
    return -1;
}
static int test() {
    auto dll = LoadLibraryA(".\\Bartender.dll");
    if (!dll) return 1;
    auto load = reinterpret_cast<bool(*)(Interface*)>(GetProcAddress(dll,"F4SEPlugin_Load"));
    auto* version = static_cast<Version*>(GetProcAddress(dll,"F4SEPlugin_Version"));
    if (!load || !version || version->pluginVersion != 20 || !equal(version->name,"Bartender") || version->supported[0] != runtime ||
        version->minimumF4SE != minimumF4SE) return 2;
    char mode[8];
    stockOnly = GetEnvironmentVariableA("BARTENDER_STOCK_TEST",mode,sizeof(mode)) != 0;
    Interface api{minimumF4SE,0,0,0,query,handle,nullptr,pluginInfo};
    if (load(&api)) return 3;
    api.game = runtime;
    api.isEditor = 1;
    if (load(&api)) return 4;
    api.isEditor = 0;
    if (!load(&api) || !callback || !message) return 5;
    if (load(&api)) return 6; // refuse a conflicting set of device slots
    static void* methods[0x3a];
    methods[0x2c] = (void*)string;
    methods[0x2e] = (void*)create;
    methods[0x30] = (void*)function;
    methods[0x31] = (void*)set;
    methods[0x32] = (void*)get;
    methods[0x39] = (void*)invoke;
    Root root{methods};
    View view{{},&root};
    Root cursorRoot{methods};
    surface.root = &cursorRoot;
    Root previewRoot{methods};
    previewSurface.root = &previewRoot;
    static void* heapMethods[13];
    heapMethods[10] = (void*)allocate;
    static void** heap = heapMethods;
    gameHeap = &heap;
    gameQueue = &onStack;
    gameManager = &surface;
    flatScreen = &flat;
    flat.name = &flat;
    hud.name = &hud;
    gameUI = ui;
    if (pluginQueries) return 53;
    send(9);
    if (pluginQueries != 1) return 54;
    auto previewFactory = privateFactory[regular];
    if (!factory || !previewFactory || registration != 1 || layerLoaded) return 21;
    Value plugin;
    plugin.type = 8;
    plugin.api = plugin.object = &plugin;
    if (!callback(&view,&plugin) || subscriptions || tick) return 7;
    isHud = true;
    if (!callback(&view,&plugin) || subscriptions != 1 || !tick) return 8;
    Keyboard k{};
    Mouse m{};
    k.now[leftCtrl] = 1;
    m.now = 1;
    m.dx = 35;
    pollKeys(&k,1);
    pollPointer(&m,2);
    if (polls != 2) return 9;
    advance(view);
    send(2);
    advance(view);
    send(3,false);
    advance(view);
    advance(view);
    if (reads || writes || unexpected) return 10;

    send(2);
    send(3,true);
    advance(view);
    if (reads || writes) return 11;
    advance(view); // native display not available yet
    if (!reads || writes) return 12;
    exists = true;
    x = 30;
    y = -10;
    advance(view);
    advance(view);
    if (writes != 1 || x != 67 || y != -63 || scale != 115) return 13;
    send(2);
    x = 40;
    advance(view);
    advance(view);
    if (writes != 1 || x != 40) return 14;
    send(3,true);
    advance(view);
    advance(view);
    if (writes != 2 || x != 77 || y != -63) return 15;
    View next{{},&root};
    if (!callback(&next,&plugin) || subscriptions != 2) return 16;
    x = y = 0;
    scale = 100;
    advance(view);
    advance(view);
    if (writes != 2) return 17;
    advance(next);
    advance(next);
    if (writes != 3 || x != 37 || y != -53 || scale != 115 || unexpected) return 18;
    // A second HUD asset must never steal the live HUD frame listener.
    Listener* live = tick;
    if (previewFactory() != &menu || !previewHidden || menu.depth != 9 || menu.flags ||
        subscriptions != 3 || tick == live || tick->screen != Screen::none || unexpected) return 25;
    previewHidden = false;
    advance(previewSurface);
    if (!previewHidden || unexpected) return 26;
    // Missing models and allocation failures must leave a usable flat
    // preview. Only the preview can opt into HUD rendering.
    hudScreen = &hud;
    expectHUD = noTarget = true;
    if (previewFactory() != &menu || menu.flags || menu.renderer != flat.name ||
        menu.filterHolder || menu.targets.count || colorCalls || unexpected) return 31;
    noTarget = false;
    if (previewFactory() != &menu || menu.flags != HudRenderer::customRendering ||
        menu.renderer != hud.name || menu.filterHolder != &filter || colorCalls != 1 ||
        menu.targets.count != 1 || menu.targets.capacity != 1 || menu.targets.entries != &targetEntry ||
        targetEntry != menu.filterHolder || previewTints != 2 || editorTints || unexpected) return 32;
    tick = live;
    x = 10;
    advance(next);
    if (writes != 4 || x != 47 || unexpected) return 27;
    // Drive the registered native menu through the two queue operations.
    // The editor is closed in this test, so a stale open must never set pause.
    MenuStack stack{GetModuleHandleA(nullptr),"BartenderMenu"};
    if (registration != 1 || layerLoaded || stack.open(ui) || !stack.enqueue(true)) return 22;
    // A working HUD renderer must never claim the cursor, even after previews.
    if (!layerLoaded || menu.depth != 11 || menu.flags || menu.renderer != flat.name ||
        menu.filterHolder || menu.targets.count || menu.targets.entries || colorCalls != 1 ||
        editorTints != 1 || !stack.open(ui) || unexpected) return 23;
    if (!stack.enqueue(false) || stack.open(ui) || unexpected) return 24;
    for (int i=warningLayer;i<confirmation;++i) {
        expectedLayer = i;
        if (!privateFactory[i] || privateFactory[i]() != &menu || menu.renderer != hud.name ||
            menu.targets.count != 1 || menu.filterHolder != &filter || colorCalls != i+1 ||
            unexpected || tick->screen != Screen::none) return 40+i;
        if (bool(filter.shader.flags & 4) != (i==compassLayer)) return 55;
        if (previewTints != (i>=subtitleLayer ? 3 : 2)) return 56;
    }
    expectedLayer = confirmation;
    expectHUD = false;
    if (!privateFactory[confirmation] || privateFactory[confirmation]() != &menu ||
        menu.renderer != flat.name || menu.flags || menu.targets.count || unexpected) return 52;
    // Discover a normal DialogueMenu without a third-party DLL or list.
    isHud = false;
    View dialogue{{},&root};
    int prior = subscriptions;
    slots = 3;
    if (!callback(&dialogue,&plugin) || subscriptions != prior) return 28;
    slots = 4;
    if (!callback(&dialogue,&plugin) || subscriptions != prior+1 || tick->screen != Screen::dialogue) return 29;
    advance(dialogue);
    advance(dialogue);
    if (labels != 4 || writes != 4 || unexpected) return 30;
    // A continuable test exception should reach the host even with diagnostics.
    if (!AddVectoredExceptionHandler(0,resumeTest)) return 19;
    RaiseException(0xc0000094,0,0,nullptr);
    if (!observed) return 20;
    return 0;
}
extern "C" void start() { ExitProcess(test()); }
