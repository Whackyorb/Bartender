# Bartender

Move and resize Fallout 4’s HUD while you play. Press **Ctrl+B** to pause the action, drag a HUD element into place and scroll to resize it. Press **Esc** to resume. Your layout carries over to other saves.

**Version 0.1.0** is the first public release. It supports **Steam Fallout 4 1.11.240** with [F4SE 0.7.9](https://f4se.silverlock.org/).

## Installation

Install `Bartender-0.1.0.zip` with your mod manager, enable it and launch Fallout 4 through F4SE. Load a save or start a new game before opening the editor. The archive contains only `F4SE/Plugins/Bartender.dll`. No ESP, MCM or Address Library is required.

## Try it with subtitles

1. Press **Ctrl+B**, then **H** to open **HUD Elements**.
2. Switch **Subtitles** to **YES**. If nobody is speaking, you’ll see an example with a HUD-coloured speaker name and white text.
3. Press **H** to close the list. Drag the subtitles by the name or the line. Use the guides to line them up with the compass.
4. Scroll over the subtitles to change their size. Press **Esc** when you’re happy with the layout. The example disappears and the next conversation uses your settings.

The list marks visible elements **YES**. Switch one to **NO** to clear space temporarily. Leaving the editor restores anything you hid and removes all previews. You can preview a quest update with its animation and objectives, try a loot window away from a container, or position the radiation warning without taking damage.

## Controls

| Input | Action |
| --- | --- |
| **Ctrl+B** | Open or close the editor. Either Ctrl key works. |
| **Left drag** | Move a HUD element. Its edges and centre snap to the screen centre lines and other elements. Drag past a guide to release it. |
| **Mouse wheel** | Change size in 5% steps from 50% to 200%, limited by available space. |
| **Right-click** | Reset one element to its original position and size. |
| **H** or **HUD Elements** | Open or close the list. Click a row to toggle it. |
| **↑ / ↓** and **← / →** | Select a row, then choose **NO** with left or **YES** with right. |
| **Mouse wheel or chevrons in the list** | Scroll through the list. |
| **Drag the bar or list** | Move both together. Right-click **HUD Elements** to return the bar to the upper right. |
| **R** or **Reset** | Reset all HUD positions and sizes after confirmation. The bar keeps its position. |
| **Esc** | Cancel the reset question or finish editing and resume play. |

## What can I move?

- **Meters and indicators** include health, radiation, location, action points and fatigue, ammo, grenades, flashlight, status effects, compass, critical meter, stealth and enemy health.
- **Prompts and notifications** include the reticle, loot window, interaction prompt, experience, quest updates and messages.
- **Conversations** include subtitles and dialogue choices. You can position them separately.

The editor follows your HUD colour. Radiation and enemy health previews use the red warning colour. Moving the reticle moves the graphic only. Your shots still aim at the original point.

### Dialogue

Open the editor while choosing a reply to move the live choices as a group. Close it before choosing your line. Outside a conversation, enable **Dialogue** in the list to preview the stock wheel or the reply list if [Fallout 3 Dialogue](https://github.com/Whackyorb/Fallout-3-Dialogue) is loaded. Both use the same saved position and scale.

Fallout 3 Dialogue 0.5.0 keeps the selected reply in its row as it fades. It shifts temporarily if needed to clear subtitles or other visible HUD elements.

## Saved layout

Positions are relative to the original HUD. Bartender saves changes to `Data/F4SE/Plugins/Bartender.ini` under `[Offsets]`. In Mod Organizer 2, look in Overwrite or your configured output mod. Back up this file to keep a copy of your layout. Reinstalling the ZIP leaves it alone.

For example, `Health=20,-15,115` moves health 20 HUD units right and 15 up, at 115% size. An entry with just two coordinates uses 100%. `HUDElements` stores the bar position.

## Compatibility and troubleshooting

- If Ctrl+B does nothing, check the game version, F4SE launch and active mod profile. A plugin that replaces the same input handlers can prevent editing.
- Ctrl alone sends its gameplay binding on release while editing is available. Bindings that require holding Ctrl may conflict.
- HUD replacements can change which elements Bartender finds. A dialogue replacement that removes the four stock response controls may leave the choices unavailable.
- To report a problem, include the affected element, whether it was live or a preview, and what you did just before it happened. The [development notes](docs/development.md) cover diagnostic builds, testing and log entries.
