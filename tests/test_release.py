import unittest
from pathlib import Path
from zipfile import ZipFile


class Release(unittest.TestCase):
    def test_packages(self):
        for suffix, build in [("", Path("build")), ("-diag", Path("build/diagnostics"))]:
            folder = Path("build/diagnostics" if suffix else "dist")
            with self.subTest(suffix=suffix), ZipFile(folder / f"Bartender-0.1.0{suffix}.zip") as archive:
                self.assertIsNone(archive.testzip())
                self.assertEqual(archive.namelist(), ["F4SE/Plugins/Bartender.dll"])
                dll = archive.read("F4SE/Plugins/Bartender.dll")
                self.assertEqual(dll, (build / "Bartender.dll").read_bytes())
                self.assertEqual(dll[:2], b"MZ")
                for symbol in [b"F4SEPlugin_Load", b"F4SEPlugin_Version", b"Bartender.ini",
                               b"enterFrame", b"root.addEventListener", b"root.bartender.graphics", b"CursorMenu", b"BartenderMenu",
                               b"BartenderGrenades", b"BartenderLight", b"BartenderMessages", b"BartenderCompassBar",
                               b"BartenderSubtitles", b"SpeakerName_tf.transform.colorTransform", b"SubtitleText_tf.textColor",
                               b"BartenderQuests", b"root.btQuestPanel.SWFLoad", b"MQ102_Out of Time.swf",
                               b"root.btObjectives.getChildAt", b"HUDObjectiveItemInternal_mc", b"root.btObjectives.addChild",
                               b"root.btObjective.ObjectiveMessage_tf.text", b"root.btObjective.ObjectiveIcons_mc.visible",
                               b"CompassBGHolder_mc.getBounds", b"BartenderPreviewMenu", b"BartenderWarning", b"BartenderCommands", b"BartenderChecklist",
                               b"BartenderReset", b"MessageBoxMenu", b"root.Menu_mc.buttonArray",
                               b"root.Menu_mc.List_mc.GetClipByIndex", b"root.bartender.x", b"root.bartender.y",
                               b"ButtonBarMenu", b"Shared.AS3.BSButtonHintData", b"MainMenu",
                               b"root.Menu_mc.OptionsPanel_mc.Fader_mc.List_mc", b"root.btList.onMouseWheel",
                               b"root.Menu_mc.BackgroundAndBrackets_mc.LoadPanelBrackets_mc",
                               b"root.btList.onKeyDown", b"root.btList.onKeyUp", b"flash.events.KeyboardEvent",
                               b"UIMenuFocus", b"UIMenuOK", b"UIMenuCancel", b"UIMenuPopUpGeneric",
                               b"root.btList.onListItemPressed", b"root.btList.allowValueOverwrite",
                               b"root.btList.ScrollDown.dispatchEvent", b"root.btList.ScrollUp.dispatchEvent", b"root.btLayer.bUseShadedBackground",
                               b"root.bartender.bUseShadedBackground", b"HUDActiveEffectClip", b"HUDMessageItemData",
                               b"QuickContainerItemData", b"root.btRow.data", b"root.btMessage.data", b"DirectionMarkerWidget", b"root.Menu_mc.addEventListener", b"root.Cursor_mc.x",
                               b"F3dialog", b"DialogueMenu.swf", b"root.btMenu.ShowButtonHelp", b"showButton", b"root.btWheel.content.Menu_mc.FadeHolder_mc.Positive.getBounds",
                               b"root.btWheel.content.Menu_mc.FadeHolder_mc.Negative.getBounds", b"root.btWheel.content.Menu_mc.FadeHolder_mc.Neutral.getBounds",
                               b"root.btWheel.content.Menu_mc.FadeHolder_mc.Question.getBounds"]:
                    self.assertTrue(symbol in dll, symbol)
                for other in [b"PowerArmor", b"POWER ARMOUR", b"BartenderPowerArmor", b"BartenderBattery", b"bartenderLoader", b"root.bartender.pointer",
                              b"ObjectiveDataV", b"root.btObjectives.ShownObjectivesV", b"root.btObjectives.Update",
                              b"ItemDataA", b"MessageArray", b"SURE?", b"Release Ctrl", b"Drag to move", b"TOGGLE PREVIEWS", b"f3Hud", b"F3Dialog", b"CaravanList_mc"]:
                    self.assertFalse(other in dll, other)
                for symbol in [b"Bartender.log", b"WriteFile", b"HUD editor ready",
                               b"AddVectoredExceptionHandler"]:
                    self.assertEqual(symbol in dll, bool(suffix))
