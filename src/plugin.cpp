// Bartender for Fallout 4, Steam 1.11.240 / F4SE 0.7.9.
#include "runtime.h"
#include "workspace.h"
#include "layers.h"
#include "overlay.h"
#include "preview.h"
#include "menu.h"
#include "diagnostics.h"
#include "scaleform.h"

using namespace bartender;
using namespace bartender::gfx;
extern "C" {
__declspec(dllimport) Byte* GetModuleHandleA(const char*);
__declspec(dllimport) int VirtualProtect(void*, size_t, U32, U32*);
__declspec(dllimport) U32 GetTickCount();
__declspec(dllimport) void* GetForegroundWindow();
__declspec(dllimport) U32 GetWindowThreadProcessId(void*, U32*);
__declspec(dllimport) U32 GetCurrentProcessId();
__declspec(dllimport) U32 GetCurrentThreadId();
__declspec(dllimport) U32 GetFullPathNameA(const char*, U32, char*, char**);
__declspec(dllimport) U32 GetPrivateProfileStringA(const char*, const char*, const char*, char*, U32, const char*);
__declspec(dllimport) int WritePrivateProfileStringA(const char*, const char*, const char*, const char*);
}

namespace {
Byte* base;
char ini[1024];
Input input;
decltype(Interface::pluginInfo) pluginInfo;
Offset positions[count+1]{};
const char* layoutKey(int i) {
    if (i==count) return "HUDElements";
    return controls[i].key;
}
U32 session; // odd while playing, even during a load

void readLayout() {
    if (!*ini) return;
    for (int i = 0; i < count+1; ++i) {
        char text[32]{};
        if (GetPrivateProfileStringA("Offsets",layoutKey(i),"",text,sizeof(text),ini) < sizeof(text)-1)
            positions[i] = Offset::parse(text);
    }
}

bool saveLayout(int i, Offset value) {
    if (!*ini || !Offset::valid(value.x) || !Offset::valid(value.y)) return false;
    char text[16];
    value.format(text);
    if (!WritePrivateProfileStringA("Offsets",layoutKey(i),text,ini)) {
        logEvent("Layout write failed");
        return false;
    }
    positions[i] = value;
    logEvent("Layout saved");
    return true;
}

struct Channel {
    View* identity; // compare only, always use the current callback's movie
    U32 heartbeat, seen;
    bool settling;
    bool ready(U32 now) const {
        U32 last = __atomic_load_n(&heartbeat, __ATOMIC_ACQUIRE);
        return last && int32_t(now-last) <= 300 && int32_t(now-last) >= -5;
    }
    void suspend() { __atomic_store_n(&heartbeat,0u,__ATOMIC_RELEASE); }
};
struct HudChannel : Channel {
    U32 busy;
    U32 packet;
    int scroll;
    Editor editor;
    void publish(U32 state, int steps = 0) {
        const bool active = state && state != cancelled;
        if (!active) __atomic_store_n(&scroll,0,__ATOMIC_RELEASE);
        __atomic_store_n(&packet,state,__ATOMIC_RELEASE);
        if (active && steps) __atomic_fetch_add(&scroll,steps,__ATOMIC_RELEASE);
    }
    void suspend() {
        __atomic_store_n(&heartbeat,0u,__ATOMIC_RELEASE);
        publish(cancelled);
    }
};
HudChannel hud{};
Channel dialogue{};
Remote choicesPage{};

struct Guard {
    HudChannel& channel;
    bool held;
    Guard(HudChannel& c) : channel(c), held(!__atomic_exchange_n(&c.busy,1u,__ATOMIC_ACQUIRE)) {}
    ~Guard() { if (held) __atomic_store_n(&channel.busy,0u,__ATOMIC_RELEASE); }
};

// Keyboard and mouse polls only enqueue open/close requests. Display calls
// stay in the current movie's callback, including during a game pause.
MenuStack stack;
Layer layersUI[layerCount];
U32 loadingThread;
struct Window {
    U32 requested, broken, heartbeat, neededLayers, queuedLayers;
    View* identity;
    U32 revision;
    bool built;

    Screen owner() const {
        return Screen(__atomic_load_n(&requested,__ATOMIC_ACQUIRE));
    }
    bool failed() const { return __atomic_load_n(&broken,__ATOMIC_ACQUIRE); }
    void fault() {
        __atomic_store_n(&broken,1u,__ATOMIC_RELEASE);
        logEvent("Editor menu unavailable");
    }
    void pulse() { __atomic_store_n(&heartbeat,GetTickCount(),__ATOMIC_RELEASE); }
    bool current(U32 now) const {
        return owner() == Screen::none ||
            int32_t(now-__atomic_load_n(&heartbeat,__ATOMIC_ACQUIRE)) < 1500;
    }
    void close() {
        if (__atomic_exchange_n(&requested,0u,__ATOMIC_ACQ_REL)) {
            __atomic_store_n(&neededLayers,0u,__ATOMIC_RELEASE);
            U32 open = __atomic_exchange_n(&queuedLayers,0u,__ATOMIC_ACQ_REL);
            for (int i=0; i<layerCount; ++i) if (open & bit(i)) layersUI[i].stack.enqueue(false);
            stack.enqueue(false);
            logEvent("Editor menu close");
        }
    }
    void update(Screen wanted) {
        if (owner() == wanted) {
            if (wanted == Screen::none) return;
            const U32 need = __atomic_load_n(&neededLayers,__ATOMIC_ACQUIRE);
            const U32 pending = need & ~__atomic_load_n(&queuedLayers,__ATOMIC_ACQUIRE);
            // Keep private movies until exit. A deselected layer becomes
            // transparent immediately, without churn during repeated clicks.
            for (int i=0;i<layerCount;++i) {
                if (!(pending & bit(i))) continue;
                if (layersUI[i].stack.enqueue(true))
                    __atomic_fetch_or(&queuedLayers,bit(i),__ATOMIC_RELEASE);
                else logEvent("Layer queue unavailable");
            }
            return;
        }
        close();
        if (wanted == Screen::none) return;
        __atomic_store_n(&broken,0u,__ATOMIC_RELEASE);
        pulse();
        __atomic_store_n(&requested,U32(wanted),__ATOMIC_RELEASE);
        if (!stack.enqueue(true)) fault();
        else logEvent("Editor menu open");
    }
};
Window window;

void drawMenu(Listener*, Args* args) {
    if (!args || !args->movie || args->movie != window.identity || !args->movie->root || window.failed()) return;
    Screen owner = window.owner();
    if (owner == Screen::none) return;
    Guard lock(hud);
    if (!lock.held || !hud.editor.visible) return;
    auto& editor = hud.editor;
    Overlay layer{{args->movie->root}};
    if (!window.built) {
        if (!layer.build()) { window.fault(); return; }
        window.built = true;
        logEvent("Editor layer ready");
    }
    if (editor.revision != window.revision) {
        const bool backup = editor.backupPrompt && !editor.promptReady();
        if (!layer.draw(editor)) { window.fault(); return; }
        if (backup && editor.promptReady()) logEvent("Reset fallback ready");
        window.revision = editor.revision;
    }
    if (!layer.cursor(editor.cursorX,editor.cursorY)) { window.fault(); return; }
    window.pulse();
}

void keep(Listener*, U32) {}
const Dispatch drawMethods{keep,drawMenu};
Listener menuFrame{&drawMethods,1,Screen::none};

GameMenu* makeEditorMenu() {
    auto menu = stack.create(11);
    window.identity = nullptr;
    window.built = false;
    window.revision = UINT32_MAX;
    // Keep GameMenuBase's flat screen model from construction through
    // LoadMovie. The HUD renderer clips even a separate CursorMenu to
    // the active widget regions, leaving no cursor over empty space.
    if (!menu || !stack.load(menu,"CursorMenu")) {
        window.fault();
        return menu;
    }
    Movie m{menu->movie->root};
    if (!m.ready() || !m.clip("root.Cursor_mc") || !m.listen(&menuFrame)) {
        window.fault();
        return menu;
    }
    if (!tintFlatMovie(base,m)) logEvent("Editor HUD colour unavailable");
    logEvent("Editor flat renderer ready");
    window.identity = menu->movie;
    // UI maintains its own nested pause count on stack add and remove.
    // Set no modal, menu context, blur or freeze-frame flags.
    MenuStack::activate(*menu,window.owner());
    logEvent("Editor movie attached");
    return menu;
}

void drawLayer(Listener* listener, Args* args) {
    if (!args || !args->movie || !args->movie->root) return;
    int id = 0;
    while (id < layerCount && &layersUI[id].listener != listener) ++id;
    if (id == layerCount) return;
    auto& layer = layersUI[id];
    if (args->movie != layer.identity) return;
    Movie movie{args->movie->root};
    if (window.owner() == Screen::none || window.failed()) {
        movie.set("root.alpha",Value(0));
        return;
    }
    Guard lock(hud);
    if (!lock.held) return;
    const U32 before = layer.samples.unavailable;
    const bool wasActive = layer.active;
    if (!layer.draw(movie,id,hud.editor)) {
        movie.set("root.alpha",Value(0));
        if (id == confirmation) hud.editor.fallbackPrompt();
        layer.identity = nullptr;
        logEvent("Editor layer disabled");
        logEvent(layers[id].name);
    } else if (id == confirmation && layer.active && !wasActive) {
        logEvent("Reset question ready");
    } else if (layer.samples.unavailable != before) {
        logEvent("Preview widget unavailable");
        for (int i=0;i<count;++i)
            if ((before ^ layer.samples.unavailable) & bit(i)) logEvent(controls[i].key);
    }
}

const Dispatch layerMethods{keep,drawLayer};

GameMenu* createLayer(int id) {
    auto& layer = layersUI[id];
    const auto& spec = layers[id];
    layer.identity = nullptr;
    layer.samples = {};
    layer.background = nullptr;
    layer.active = layer.built = false;
    auto menu = layer.stack.create(spec.depth);
    HudRenderer renderer{base};
    // The stock message box uses the full flat viewport like the pointer.
    const bool useHUD = menu && id != confirmation && renderer.select(*menu);
    // F4SE decorates LoadMovie synchronously. A private HUD
    // must never displace the listener on the player's live movie.
    __atomic_store_n(&loadingThread,GetCurrentThreadId(),__ATOMIC_RELEASE);
    bool loaded = menu && layer.stack.load(menu,spec.asset);
    __atomic_store_n(&loadingThread,0u,__ATOMIC_RELEASE);
    Movie movie{loaded ? menu->movie->root : nullptr};
    Value target;
    const bool canCrop = useHUD && matches(base,maskSignatures);
    if (!loaded || !layer.build(movie,id,target,canCrop)) {
        if (useHUD) renderer.restore(*menu);
        if (loaded && movie.ready()) movie.set("root.visible",Value(false));
        logEvent("Layer unavailable");
        logEvent(spec.name);
        return menu;
    }
    const bool native = useHUD && renderer.attach(*menu,target,spec.color);
    if (native && layer.shaded && id < commands && canCrop) {
        auto* targetMask = static_cast<Background*>(menu->filterHolder);
        // The movie property is a request. Some replacement HUDs do
        // not give us a native background even if the write succeeded.
        if (!(targetMask->flags & 1)) layer.shaded = false;
        else if (id == container || id == compassLayer || id == questLayer) {
            if (id == compassLayer) reinterpret_cast<void (*)(void*)>(base+enableGradient)(targetMask);
            // The animation loads asynchronously. Never shade the title while waiting.
            if (id == questLayer) targetMask->clear();
            layer.background = targetMask;
        }
    }
    if (!native) {
        layer.shaded = false;
        if (useHUD) renderer.restore(*menu);
    }
    if ((!native || id == subtitleLayer) && !tintFlatMovie(base,movie,spec.color))
        logEvent("Preview tint unavailable");
    logEvent(spec.name);
    logEvent(id == confirmation ? "Reset flat renderer ready" :
             native ? "Preview HUD renderer ready" : "Preview flat renderer fallback");
    if (layer.shaded) logEvent("Shaded background requested");
    else if (id < commands && spec.shade && (id != conversation || listPreview))
        logEvent("Preview background fallback");
    layer.identity = menu->movie;
    return menu;
}

template<int id> GameMenu* makeLayer() { return createLayer(id); }
constexpr MenuStack::Factory factories[] = {
    makeLayer<regular>,makeLayer<warningLayer>,makeLayer<container>,makeLayer<conversation>,
    makeLayer<explosiveLayer>,makeLayer<lightLayer>,makeLayer<compassLayer>,makeLayer<messageLayer>,
    makeLayer<subtitleLayer>,makeLayer<questLayer>,makeLayer<commands>,makeLayer<checklist>,makeLayer<confirmation>
};
static_assert(sizeof(factories)/sizeof(*factories)==layerCount);

void lifecycle(Message* msg) {
    if (msg && (msg->type == 9 || msg->type == 8 || msg->type == 3)) {
        // Query after all plugins have loaded, independent of DLL load order.
        // Only the missing-dialogue sample depends on this answer.
        if (pluginInfo) {
            listPreview = pluginInfo("F3dialog") != nullptr;
            pluginInfo = nullptr;
            logEvent(listPreview ? "Dialogue preview: reply list" : "Dialogue preview: stock wheel");
        }
        if (!stack.name && stack.install(makeEditorMenu,"BartenderMenu")) logEvent("Editor menu registered");
        for (int i=0;i<layerCount;++i) {
            auto& layer = layersUI[i];
            if (!layer.stack.name && !layer.stack.install(factories[i],layers[i].name))
                logEvent("Unable to register editor layer");
        }
    }
    if (!msg || (msg->type != 2 && msg->type != 3 && msg->type != 8)) return;
    // F4SE's Hooks_SaveLoad passes the result as the data value itself.
    bool playing = msg->type == 8 || (msg->type == 3 && msg->data != nullptr);
    U32 next = (__atomic_load_n(&session,__ATOMIC_RELAXED) + 2) & ~1u;
    __atomic_store_n(&session,next | U32(playing),__ATOMIC_RELEASE);
    window.close();
    hud.suspend();
    dialogue.suspend();
    logEvent(playing ? "Game ready" : "Game load suspended editing");
}

void frame(Listener* listener, Args* args) {
    const U32 epoch = __atomic_load_n(&session,__ATOMIC_ACQUIRE);
    if (!(epoch & 1) || !args || !args->movie || !args->movie->root) return;
    Channel& c = listener->screen == Screen::hud ? hud : dialogue;
    Guard guard(hud);
    if (!guard.held || args->movie != c.identity || (&c == &hud && hud.editor.failed)) return;
    Hud ui{{args->movie->root}};
    if (c.seen != epoch) {
        c.seen = epoch;
        c.settling = true;
        // Do not access any clips on the first movie advance after load.
        return;
    }
    const U32 now = GetTickCount();
    auto& e = hud.editor;
    const bool editing = window.owner() != Screen::none && !window.failed();
    bool live = true;
    if (&c == &dialogue) {
        Offset wanted = editing && e.visible ? e.items[replies].shown : positions[replies];
        choicesPage.repliesFrame(ui,editing,editing && (e.hidden & bit(replies)),wanted);
        live = choicesPage.interactive;
    } else {
        if (!dialogue.ready(now)) choicesPage.ready = false;
        U32 packet = c.settling ? cancelled : __atomic_load_n(&hud.packet,__ATOMIC_ACQUIRE);
        if (packet && !editing) packet = cancelled;
        const int steps = __atomic_exchange_n(&hud.scroll,0,__ATOMIC_ACQ_REL);
        if (epoch != __atomic_load_n(&session,__ATOMIC_ACQUIRE)) return;
        const bool visible = e.visible;
        Workspace workspace{ui,choicesPage};
        e.update(workspace,packet,true,steps,now);
        __atomic_store_n(&window.neededLayers,layersFor(e),__ATOMIC_RELEASE);
        if (e.failed) logEvent("Editor disabled for this movie");
        else if (visible != e.visible) logEvent(visible ? "Editor closed" : "Editor opened");
    }
    c.settling = false;
    if (live && !__atomic_load_n(&c.heartbeat,__ATOMIC_ACQUIRE))
        logEvent(&c==&hud ? "HUD editor ready" : "Dialogue choices ready");
    __atomic_store_n(&c.heartbeat,live && !e.failed ? now : 0u,__ATOMIC_RELEASE);
    if (epoch != __atomic_load_n(&session,__ATOMIC_ACQUIRE)) c.suspend();
}

// GFx owns its references to the function. Keep one reference
// for the DLL's lifetime so retiring a movie cannot free a static listener.
const Dispatch methods{keep,frame};
Listener hudFrame{&methods,1,Screen::hud}, dialogueFrame{&methods,1,Screen::dialogue};

bool decorate(View* view, Value*) {
    if (!view || !view->root || __atomic_load_n(&loadingThread,__ATOMIC_ACQUIRE) == GetCurrentThreadId())
        return true;
    Movie m{view->root};
    if (!m.ready()) return true;
    Listener* listener;
    if (m.clip(controls[0].path) && m.clip(controls[3].path)) listener = &hudFrame;
    else {
        if (!m.clip(controls[replies].path)) return true;
        for (const auto& response : responses) if (!m.clip(response.path)) return true;
        listener = &dialogueFrame;
    }
    Channel& c = listener == &hudFrame ? hud : dialogue;
    Guard guard(hud);
    if (!guard.held) return true;
    c.suspend();
    if (&c == &hud) hud.publish(cancelled);
    c.identity = nullptr;
    if (!m.listen(listener)) { logEvent("Unable to register frame listener"); return true; }
    c.identity = view;
    c.seen = 0;
    if (&c == &hud) {
        hud.editor.reset(Screen::hud,positions[count]);
        hud.editor.end = count;
        for (int i=0; i<count; ++i) hud.editor.items[i].saved = positions[i];
    } else choicesPage = {};
    logEvent(&c == &hud ? "HUD listening" : "Dialogue listening");
    return true;
}

struct MenuName {
    const char* text;
    const void* entry;
    bool open(Byte* ui) {
        // Keep a reference to each fixed string for the lifetime of the plugin.
        using Intern = void* (*)(const void**, const char*);
        using Open = bool (*)(Byte*, const void**);
        if (!entry) reinterpret_cast<Intern>(base+makeString)(&entry, text);
        return entry && reinterpret_cast<Open>(base+menuOpen)(ui, &entry);
    }
};
MenuName hudMenu{"HUDMenu", nullptr}, dialogueMenu{"DialogueMenu", nullptr};
MenuName blocked[] = {
    {"PipboyMenu", nullptr}, {"Console", nullptr}, {"VATSMenu", nullptr},
    {"WorkshopMenu", nullptr}, {"FavoritesMenu", nullptr}, {"LoadingMenu", nullptr},
    {"MainMenu", nullptr}, {"LockpickingMenu", nullptr}, {"TerminalMenu", nullptr},
};

Screen allowed(U32 now) {
    if (!(__atomic_load_n(&session,__ATOMIC_ACQUIRE) & 1) || !hud.ready(now)) return Screen::none;
    U32 pid = 0;
    GetWindowThreadProcessId(GetForegroundWindow(), &pid);
    if (pid != GetCurrentProcessId()) return Screen::none;
    auto* ui = *reinterpret_cast<Byte**>(base+uiGlobal);
    auto* controls = *reinterpret_cast<Byte**>(base+inputGlobal);
    if (!ui || !controls || !stack.name || controls[0x140] || !window.current(now)) return Screen::none;
    bool editing = window.owner() != Screen::none;
    if (editing && window.failed()) return Screen::none;
    U32 pauses = *reinterpret_cast<U32*>(ui+0x1e0);
    if (pauses && !MenuStack::permits(pauses,editing && stack.open(ui))) return Screen::none;
    for (auto& menu : blocked) if (menu.open(ui)) return Screen::none;
    // The HUD continues to advance in conversation. Use one input owner
    // even when a reply page opens, closes or is hidden by the checklist.
    if (dialogueMenu.open(ui)) return Screen::hud;
    return hud.ready(now) && hudMenu.open(ui) ? Screen::hud : Screen::none;
}

void pollKeyboard(Keyboard* k, float dt) {
    const U32 keys = Input::keys(*k);
    const auto original = reinterpret_cast<decltype(&pollKeyboard)>(base+keyboardPoll);
    const auto before = input.owner;
    if (!keys && !input.physical && before == Screen::none) {
        original(k,dt);
        return;
    }
    const Screen screen = allowed(GetTickCount());
    const U32 delivered = input.keyboard(keys,screen,
        (__atomic_load_n(&window.neededLayers,__ATOMIC_ACQUIRE) & bit(confirmation)) != 0);
    if (input.owner != before) {
        if (input.owner == Screen::none) {
            hud.publish(input.sample(Screen::hud));
            window.close();
        } else logEvent("HUD input");
    }
    Input::setKeys(*k,delivered);
    original(k,dt);
    Input::setKeys(*k,keys);
}

void pollMouse(Mouse* m, float dt) {
    const Byte physical = m->now;
    const int steps = input.mouse(*m);
    const bool ready = __atomic_load_n(&session,__ATOMIC_ACQUIRE) & 1;
    window.update(ready ? input.owner : Screen::none);
    hud.publish(input.sample(Screen::hud),steps);
    reinterpret_cast<decltype(&pollMouse)>(base+mousePoll)(m, dt);
    m->now = physical;
}
}

extern "C" {
extern __declspec(dllexport) const Version F4SEPlugin_Version = {
    1, 20, "Bartender", "Bartender", 0, 0, {runtime}, minimumF4SE, {}, {}
};

__declspec(dllexport) bool F4SEPlugin_Load(const Interface* api) {
    if (!api || api->isEditor || api->game != runtime || api->f4se < minimumF4SE || !api->query || !api->handle) return false;
    auto* events = static_cast<Messaging*>(api->query(1));
    if (!events || !events->version || !events->listen) return false;
    auto* gfx = static_cast<Scaleform*>(api->query(2));
    if (!gfx || !gfx->version || !gfx->registerPlugin) return false;
    base = GetModuleHandleA(nullptr);
    if (!base || !compatible(base)) {
        logEvent("Runtime mismatch or device slot in use");
        return false;
    }
    if (matches(base,listSignatures)) {
        pushBack = reinterpret_cast<decltype(pushBack)>(base+gfxPushBack);
        setMember = reinterpret_cast<decltype(setMember)>(base+gfxSetMember);
    }
    if (matches(base,soundSignatures))
        menuSound = reinterpret_cast<decltype(menuSound)>(base+playUISound);
    else logEvent("Menu sounds unavailable");
    release = reinterpret_cast<decltype(release)>(base+gfxRelease);
    getDisplay = reinterpret_cast<decltype(getDisplay)>(base+gfxGetDisplay);
    setDisplay = reinterpret_cast<decltype(setDisplay)>(base+gfxSetDisplay);
    getMember = reinterpret_cast<decltype(getMember)>(base+gfxGetMember);
    stack.base = base;
    for (auto& layer : layersUI) {
        layer.stack.base = base;
        layer.listener = {&layerMethods,1,Screen::none};
    }
    pluginInfo = api->pluginInfo;
    writeLayout = saveLayout;
    U32 length = GetFullPathNameA(".\\Data\\F4SE\\Plugins\\Bartender.ini", sizeof(ini), ini, nullptr);
    if (!length || length >= sizeof(ini)) *ini = 0;

    readLayout();
    // Never unload the DLL after F4SE has accepted a callback. If the second
    // registration fails, the lifecycle listener alone is harmless.
    constexpr size_t span = mouseSlot-keyboardSlot+sizeof(void*);
    static_assert(keyboardSlot/4096 == mouseSlot/4096);
    U32 old;
    if (!VirtualProtect(base+keyboardSlot, span, 4, &old)) return false;
    bool registered = events->listen(api->handle(),"F4SE",lifecycle);
    bool installed = registered && gfx->registerPlugin("Bartender", decorate);
    if (installed) {
        *reinterpret_cast<decltype(&pollKeyboard)*>(base+keyboardSlot) = pollKeyboard;
        *reinterpret_cast<decltype(&pollMouse)*>(base+mouseSlot) = pollMouse;
    }
    VirtualProtect(base+keyboardSlot, span, old, &old);
    logEvent(installed ? "Bartender 0.1.0 loaded" : "F4SE registration failed");
#ifdef BARTENDER_DIAGNOSTICS
    if (installed) faults::start(base);
#endif
    return registered;
}

int DllMain(void*, U32, void*) { return 1; }
}
