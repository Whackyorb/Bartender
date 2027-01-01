#pragma once
#include "runtime.h"
#include "scaleform.h"

namespace bartender {
// The engine owns a GameMenuBase after the factory returns. Leave its
// vtables, renderer, stack accounting, movie release and destructor intact.
struct GameMenu {
    Byte prefix[0x40];
    gfx::View* movie;
    const void *renderer, *name;
    U32 flags;
    Byte reserved[8], depth, pad[0x70 - 0x65];
    struct Targets {
        void** entries;
        U32 capacity, reserved, count, pad;
    } targets;
    void* filterHolder;
    Byte tail[0xe0 - 0x90];
};
static_assert(sizeof(GameMenu) == 0xe0 && offsetof(GameMenu,flags) == 0x58 &&
              offsetof(GameMenu,depth) == 0x64 && offsetof(GameMenu,renderer) == 0x48 &&
              offsetof(GameMenu,targets) == 0x70 && offsetof(GameMenu,filterHolder) == 0x88);

// Apply the gameplay palette without opting into HUD clipping. Re-read it
// each time the editor opens so colour changes in Settings take effect.
enum class Palette : U32 { neutral=0, normal=2, warning=5 };
inline constexpr char speakerTint[] =
    "root.BottomCenterGroup_mc.SubtitleText_mc.SpeakerName_tf.transform.colorTransform";
inline bool tintFlatMovie(const Byte* base, gfx::Movie movie, Palette color = Palette::normal) {
    if (!matches(base,paletteSignatures)) return false;
    auto rgb = reinterpret_cast<const float*>(base+gameplayRGB);
    if (color == Palette::neutral)
        return movie.tint(rgb[0],rgb[1],rgb[2],speakerTint);
    if (color == Palette::warning) {
        if (!matches(base,warningSignatures))
            return movie.tint(1,.1,.1);
        rgb += 3*(U32(color)-2);
    }
    return movie.tint(rgb[0],rgb[1],rgb[2]);
}

// Each HUD layer owns one colour target. The pointer always stays flat.
struct HudRenderer {
    Byte* base;
    const void* previous = nullptr;
    static constexpr U32 customRendering = 1u<<15;
    struct Model { Byte pad[0x10]; const void* name; };

    void assign(GameMenu& menu, const void* name) const {
        using Assign = const void** (*)(const void**, const void* const*);
        reinterpret_cast<Assign>(base+assignString)(&menu.renderer,&name);
    }
    bool select(GameMenu& menu) {
        if (!matches(base,hudSignatures) || (menu.flags & customRendering)) return false;
        auto flat = *reinterpret_cast<Model**>(base+flatModel);
        auto hud = *reinterpret_cast<Model**>(base+hudModel);
        if (!flat || !hud || !flat->name || !hud->name || menu.renderer != flat->name) return false;
        previous = flat->name;
        assign(menu,hud->name);
        if (menu.renderer != hud->name) return false;
        menu.flags |= customRendering;
        return true;
    }
    void restore(GameMenu& menu) {
        if (!previous) return;
        assign(menu,previous);
        menu.flags &= ~customRendering;
    }
    bool attach(GameMenu& menu, gfx::Value& layer, Palette color = Palette::normal) const {
        auto& list = menu.targets;
        if (!layer.is(10) || !previous || menu.filterHolder || list.entries || list.count || list.capacity)
            return false;
        if (color == Palette::neutral && !supportsMultipliers(base)) return false;
        // CreateBaseShaderTarget assigns the owning filterHolder. The normal
        // GameMenuBase destructor releases it and frees its BSTArray storage.
        using Create = void (*)(void**, gfx::Value*);
        using Color = void (*)(void*,bool);
        using Allocate = void* (*)(Byte*,size_t,size_t,bool);
        reinterpret_cast<Create>(base+createTarget)(&menu.filterHolder,&layer);
        if (!menu.filterHolder) return false;
        auto allocate = reinterpret_cast<Allocate>(base+heapAllocate);
        auto entries = static_cast<void**>(allocate(base+mainHeap,sizeof(void*),0,false));
        if (!entries) return false;
        if (color == Palette::neutral) {
            // Retain HUD compositing over both fields without multiplying the
            // white dialogue line by the player's HUD colour.
            // Call the normal entry point. F4SE can modify the input RGB.
            float white[] = {1.f,1.f,1.f};
            using Multipliers = void (*)(void*, float*, float);
            reinterpret_cast<Multipliers>(base+enableMultipliers)(menu.filterHolder,white,1.f);
        } else reinterpret_cast<Color>(base+setHUDColor)(menu.filterHolder,color == Palette::warning);
        entries[0] = menu.filterHolder;
        list.entries = entries;
        list.capacity = list.count = 1;
        return true;
    }
};

struct MenuStack {
    Byte* base;
    const void* name;
    using Factory = GameMenu* (*)();

    Byte* global(U32 offset) const { return *reinterpret_cast<Byte**>(base+offset); }
    bool install(Factory factory, const char* title) {
        if (name) return true;
        Byte* ui = global(uiGlobal);
        if (!ui) return false;
        using Intern = void* (*)(const void**, const char*);
        using Register = void (*)(Byte*, const char*, Factory, uintptr_t);
        reinterpret_cast<Intern>(base+makeString)(&name,title);
        if (!name) return false;
        reinterpret_cast<Register>(base+registerMenu)(ui,title,factory,0);
        return true;
    }

    GameMenu* create(Byte depth) const {
        auto heap = global(heapGlobal);
        if (!heap) return nullptr;
        auto table = *reinterpret_cast<void***>(heap);
        if (!table || !table[10]) return nullptr;
        using Allocate = void* (*)(Byte*, size_t, U32);
        auto block = reinterpret_cast<Allocate>(table[10])(heap,sizeof(GameMenu),0);
        if (!block) return nullptr;
        using Construct = GameMenu* (*)(void*);
        auto menu = reinterpret_cast<Construct>(base+gameMenuCtor)(block);
        menu->depth = depth; // above the HUD and dialogue, below system menus
        return menu;
    }

    bool load(GameMenu* menu, const char* asset) const {
        auto manager = global(scaleformGlobal);
        if (!manager || !menu) return false;
        using Load = bool (*)(Byte*,GameMenu*,gfx::View**,const char*,const char*,U32,float,bool);
        // Match HUDMenu's exact fit in 1280 x 720 movie coordinates.
        return reinterpret_cast<Load>(base+loadMovie)(manager,menu,&menu->movie,
                   asset,"root1",2,0.0f,true) && menu->movie && menu->movie->root;
    }

    bool enqueue(bool show) const {
        auto queue = global(uiQueueGlobal);
        if (!queue || !name) return false;
        using Send = void (*)(Byte*,const void* const*,U32);
        reinterpret_cast<Send>(base+sendMessage)(queue,&name,show ? 1 : 3);
        return true;
    }

    bool open(Byte* ui) const {
        using Open = bool (*)(Byte*,const void* const*);
        return name && ui && reinterpret_cast<Open>(base+menuOpen)(ui,&name);
    }

    static constexpr U32 pauseGame = 1, disablePauseMenu = 0x80;
    static void activate(GameMenu& menu, Screen owner) {
        if (owner != Screen::none) menu.flags |= pauseGame | disablePauseMenu;
    }
    static bool permits(U32 pauses, bool ours) {
        return pauses == 0 || (ours && pauses == 1);
    }
};
}
