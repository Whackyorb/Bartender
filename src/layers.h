#pragma once
#include "menu.h"
#include "confirmation.h"
#include "stock.h"
#include "preview.h"

namespace bartender {
// GameMenuBase owns one filterHolder. Give different colours and shaded
// rectangles independent targets, never one mask over their bounding union.
enum LayerId { regular, warningLayer, container, conversation, explosiveLayer, lightLayer, compassLayer, messageLayer, subtitleLayer, questLayer, commands, checklist, confirmation, layerCount };
struct LayerSpec {
    const char *name, *asset;
    Byte depth;
    Palette color;
    bool shade;
};
inline constexpr LayerSpec layers[] = {
    {"BartenderPreviewMenu","HUDMenu",9,Palette::normal,false},
    {"BartenderWarning","HUDMenu",9,Palette::warning,false},
    {"BartenderLoot","HUDMenu",9,Palette::normal,true},
    {"BartenderChoices","HUDMenu",9,Palette::normal,true},
    {"BartenderGrenades","HUDMenu",9,Palette::normal,true},
    {"BartenderLight","HUDMenu",9,Palette::normal,true},
    {"BartenderCompassBar","HUDMenu",9,Palette::normal,true},
    {"BartenderMessages","HUDMenu",9,Palette::normal,true},
    {"BartenderSubtitles","HUDMenu",9,Palette::neutral,false},
    {"BartenderQuests","HUDMenu",9,Palette::normal,true},
    {"BartenderCommands","ButtonBarMenu",10,Palette::normal,true},
    {"BartenderChecklist","MainMenu",10,Palette::normal,true},
    {"BartenderReset","MessageBoxMenu",10,Palette::normal,false}
};
static_assert(sizeof(layers)/sizeof(*layers)==layerCount);

constexpr U32 maskFor(int id) {
    // Both previews use the game's red warning colour. Neither needs a
    // shaded background, so one target can draw them independently.
    constexpr U32 warnings = bit(radiation) | bit(enemy);
    switch(id) {
    case regular: return (bit(replies)-1) & ~(warnings|bit(loot)|bit(grenades)|bit(flashlight)|bit(compassBar)|bit(messages)|bit(captions)|bit(quests));
    case explosiveLayer: return bit(grenades);
    case lightLayer: return bit(flashlight);
    case compassLayer: return bit(compassBar);
    case messageLayer: return bit(messages);
    case subtitleLayer: return bit(captions);
    case questLayer: return bit(quests);
    case warningLayer: return warnings;
    case container: return bit(loot);
    case conversation: return bit(replies);
    default: return 0;
    }
}

inline U32 layersFor(const Editor& e) {
    if (!e.visible) return 0;
    const U32 missing = e.missing();
    U32 result = (e.confirmReset ? bit(confirmation) : bit(commands)) | (e.list ? bit(checklist) : 0);
    for (int i=0; i<commands; ++i)
        if (missing & maskFor(i)) result |= bit(i);
    return result;
}

struct Layer {
    MenuStack stack;
    gfx::Listener listener;
    gfx::View* identity;
    PreviewState samples;
    Background* background;
    U32 revision, displayed;
    int hover;
    bool shaded, active, built;

    bool build(gfx::Movie movie, int id, Value& target, bool canCrop=true) {
        const auto& spec = layers[id];
        if (!movie.ready() || !movie.set("root.alpha",Value(0))) return false;
        if (id == confirmation) {
            if (!movie.get("root.Menu_mc",target) || !target.is(10)) return false;
        } else if (id == commands) {
            if (!HintBar{movie}.build(target)) return false;
        } else if (id == checklist) {
            if (!SettingsList{movie}.build(target)) return false;
        } else if (!Preview{movie}.build(target)) return false;

        // The native constructor samples this property once, before the
        // first frame. Never enable it on the shared group of HUD samples.
        const char* property = id == commands || id == checklist ?
            "root.bartender.bUseShadedBackground" : "root.btLayer.bUseShadedBackground";
        const bool backdrop = spec.shade && (id != conversation || listPreview) &&
                              (id != questLayer || canCrop);
        shaded = backdrop && (movie.flag(property) || movie.set(property,Value(true)));
        hover = -1;
        displayed = UINT32_MAX;
        return movie.listen(&listener);
    }

    bool draw(gfx::Movie movie, int id, Editor& e) {
        const auto& spec = layers[id];
        if (id == confirmation) {
            const bool show = e.visible && e.confirmReset && !e.backupPrompt;
            if (show && (!active || revision != e.revision)) {
                Confirmation box{movie};
                if (!e.promptReady()) {
                    if (!built && !box.populate()) { logEvent("Reset entries unavailable"); return false; }
                    built = true;
                    // Some lists populate their entries on the next advance.
                    if (!box.measure(e)) return true;
                }
                if (!movie.set("root.Menu_mc.List_mc.selectedIndex",Value(e.selectedAnswer))) return false;
                revision = e.revision;
            }
            if (!show) built = false;
            if (active == show) return true;
            active = show;
            return movie.set("root.alpha",Value(show ? 1 : 0));
        }
        if (id == conversation && !listPreview) return samples.drawWheel({movie},e);
        if (id < commands)
            return samples.draw({movie},e,maskFor(id),spec.shade && !shaded,background);
        const bool show = e.visible && !e.confirmReset && e.active < 0 && (id == commands || e.list);
        if (show && (!active || revision != e.revision)) {
            if (id == commands) {
                HintBar bar{movie};
                if (!built && !bar.populate()) { logEvent("Button hints unavailable"); return false; }
                built = true;
                if (!bar.draw(e,hover)) return false;
            } else if (!SettingsList{movie}.draw(e,!active,displayed,hover)) return false;
            revision = e.revision;
        }
        if (active == show) {
            // The hint bar can hide itself after its initial empty layout.
            return !show || id != commands || movie.flag("root.bartender.visible") ||
                   movie.set("root.bartender.visible",Value(true));
        }
        active = show;
        return movie.set("root.bartender.visible",Value(show)) &&
               movie.set("root.alpha",Value(show ? 1 : 0));
    }
};
}
