// Replay the C++ adapter's writes in a local test player.
import flash.Lib;
import flash.display.Loader;
import flash.events.Event;
import flash.net.URLRequest;
import flash.system.ApplicationDomain;
import flash.system.LoaderContext;

class Fixture {
    static var current:Loader;

    static function check(ok:Bool, why:String) {
        if (!ok) throw new flash.errors.Error("Failed: " + why);
    }
    // Ruffle reports identity for concatenatedColorTransform even when the
    // field is tinted. Walk every parent so a root tint cannot slip through.
    static function tintOf(field:flash.display.DisplayObject) {
        var color = field.transform.colorTransform;
        var p = field.parent;
        while (p != null) {
            color.concat(p.transform.colorTransform);
            p = p.parent;
        }
        return color;
    }
    static function wait(n:Int, callback:Void->Void) {
        Lib.current.addEventListener(Event.ENTER_FRAME, function step(_) {
            if (--n > 0) return;
            Lib.current.removeEventListener(Event.ENTER_FRAME,step);
            callback();
        });
    }
    static function load(file:String, callback:Dynamic->Void) {
        if (current != null) {
            Lib.current.removeChild(current);
            current.unloadAndStop();
        }
        current = new Loader();
        Lib.current.addChild(current);
        current.contentLoaderInfo.addEventListener(Event.COMPLETE, function(_) {
            callback(current.content);
        });
        current.load(new URLRequest(file),new LoaderContext(false,new ApplicationDomain(null)));
    }
    static function main() {
        load("HUDMenu.swf",function(root) {
            root.BGSCodeObj = {};
            root.onCodeObjCreate();
            root.SetPlatform(0,false);
            var hp:Dynamic = root.LeftMeters_mc.HPMeter_mc;
            var ap:Dynamic = root.RightMeters_mc.ActionPointMeter_mc;
            var sx:Float = hp.x, sy:Float = hp.y;
            var ax:Float = ap.x;
            var hidden:Dynamic = root.BottomCenterGroup_mc.SubtitleText_mc;
            var subtitleY:Float = hidden.y;
            var status:Dynamic = root.RightMeters_mc.HUDActiveEffectsWidget_mc;
            var icon:Dynamic = Type.createInstance(cast root.loaderInfo.applicationDomain.getDefinition(status.CLIP_FLASH_CLASS),[]);
            status.ClipHolderInternal.addChild(icon);
            icon.IconFrame = 2;
            icon.x = -status.CLIP_HEIGHT;
            icon.scaleY = icon.scaleX = status.CLIP_HEIGHT/icon.height;
            var before = icon.getBounds(root);
            Native.status(root);
            var after = icon.getBounds(root);
            check(Math.abs(after.x - before.x + 150) < .1 && Math.abs(after.y - before.y + 161) < .1 &&
                ap.x == ax, "status icon independently of AP");
            var samples = new Loader();
            Lib.current.addChild(samples);
            var stock:Dynamic = null;
            samples.contentLoaderInfo.addEventListener(Event.COMPLETE, function(_) {
                stock = samples.content;
                stock.alpha = 0;
                stock.BGSCodeObj = {};
                stock.onCodeObjCreate();
                stock.SetPlatform(0,false);
            });
            // Both Loaders share a stage in this harness. Use the same event
            // classes so the stock platform broadcast reaches both safely.
            samples.load(new URLRequest("HUDMenu.swf"),new LoaderContext(false,new ApplicationDomain(root.loaderInfo.applicationDomain)));
            var layer = new Loader();
            Lib.current.addChild(layer);
            layer.contentLoaderInfo.addEventListener(Event.COMPLETE, function(_) {
                var surface:Dynamic = layer.content;
                var cursor:Dynamic = surface.Cursor_mc;
                var childCount:Int = root.numChildren;
                Native.edit(surface);
                var overlay:Dynamic = surface.bartender;
                check(cursor == surface.Cursor_mc && surface.transform.colorTransform.redMultiplier < 0.1 && cursor.x == 150 && cursor.y == 661 &&
                      surface.getChildIndex(cursor) > surface.getChildIndex(overlay), "original cursor above controls");
                check(root.numChildren == childCount && !overlay.mouseChildren && !overlay.mouseEnabled &&
                      !overlay.t00.visible && !overlay.t01.visible && !overlay.t02.visible && !hidden.visible, "separate editor layer");
                check(hp.x == sx && hp.y == sy, "initial health");
                wait(3,function() { Lib.trace("HUD editor ready"); });
                wait(13,function() {
                    Native.emptyScene(surface);
                    check(cursor.visible && cursor.alpha > 0 && cursor.parent == surface &&
                          cursor.x == 880 && cursor.y == 125 && !overlay.hitTestPoint(880,125,true) &&
                          !root.hitTestPoint(880,125,true), "cursor over empty space outside HUD and editor artwork");
                    Lib.trace("Empty scene ready");
                });
                wait(22,function() {
                    Native.hideHP(root);
                    check(!hp.visible && ap.visible, "untick hides only health");
                    Native.showHP(root);
                    check(hp.visible, "exit restores health");
                    Native.picker(surface);
                    check(!overlay.t02.visible && cursor.x==1020 && cursor.y==234,"pointer separate from settings");
                });
                wait(43,function() {
                    Native.sample(surface);
                    check(stock != null && stock.alpha == 0, "preview movie initially hidden");
                    Native.subtitle(stock);
                    Native.measured(surface);
                    var sub:Dynamic = stock.BottomCenterGroup_mc.SubtitleText_mc;
                    var line = tintOf(sub.SubtitleText_tf);
                    check(tintOf(sub.SpeakerName_tf).redMultiplier<.1 &&
                          sub.SubtitleText_tf.textColor==0xffffff && line.redMultiplier==1 &&
                          line.greenMultiplier==1 && line.blueMultiplier==1, "HUD-coloured speaker and white subtitle");
                    check(!overlay.t02.visible && !overlay.t03.visible && !hidden.visible && sub.visible &&
                          sub.SpeakerName_tf.text == "Piper" && sub.SubtitleText_tf.text == "It's getting late. We should head back to Diamond City before the gates close." &&
                          sub.SubtitleText_tf.numLines==2 && sub.SubtitleText_tf.maxScrollV==1 &&
                          sub.SubtitleText_tf.getTextFormat(0,1).font==stock.testFormat.font &&
                          sub.SubtitleText_tf.getTextFormat(0,1).size==stock.testFormat.size,
                          "native subtitle preview without exposing the live clip");
                    check(!stock.mouseChildren && !stock.mouseEnabled && !stock.LeftMeters_mc.visible &&
                          !stock.RightMeters_mc.visible && !stock.TopRightGroup_mc.visible &&
                          stock.btLayer.numChildren == 1 && stock.btLayer.contains(sub) &&
                          stock.btLayer.getBounds(stock).equals(sub.getBounds(stock)),
                          "only the selected widget contributes to the shader bounds");
                    var width:Float = sub.getBounds(stock).width;
                    Native.scaleLive(root);
                    Native.largePreview(stock);
                    check(!hidden.visible && Math.abs(hidden.scaleX-1.1)<.001 &&
                          Math.abs(sub.getBounds(stock).width/width-1.1)<.001,
                          "matching hidden and preview sizes");
                    Native.resetLive(root);
                    Native.normalPreview(stock);
                    check(hidden.y == subtitleY && hidden.scaleX == 1 && sub.getBounds(stock).width == width,
                          "reset preview scale and position");
                    Lib.trace("Sample ready");
                });
                wait(64,function() {
                    Native.amberMenu(surface);
                    Native.amberSample(stock);
                    var tint = surface.transform.colorTransform;
                    var caption:Dynamic=stock.BottomCenterGroup_mc.SubtitleText_mc;
                    check(!overlay.t00.visible &&
                          tint.redMultiplier==1 && tint.greenMultiplier>.64 && tint.greenMultiplier<.66 &&
                          tint.blueMultiplier<.16 && tintOf(caption.SpeakerName_tf).blueMultiplier==tint.blueMultiplier &&
                          tintOf(caption.SubtitleText_tf).blueMultiplier==1,
                          "amber tint reaches only the speaker and cursor");
                    Native.backup(surface);
                    check(overlay.t01.visible && overlay.t01.text.indexOf("HUD positions")>=0 &&
                          overlay.t02.visible && overlay.t03.visible && overlay.t03.text.indexOf("No")>=0,
                          "fallback question fits in the flat cursor movie");
                    Lib.trace("Panel ready");
                });
                wait(85,function() {
                    Native.greenSample(stock);
                    root.visible = layer.visible = false;
                    Native.previews(stock);
                });
                wait(87,function() { Native.settleQuest(stock); });
                wait(105,function() {
                    var loot:Dynamic = stock.CenterGroup_mc.QuickContainerWidget_mc;
                    var effects:Dynamic = stock.RightMeters_mc.HUDActiveEffectsWidget_mc.ClipHolderInternal;
                    var compass:Dynamic = stock.BottomCenterGroup_mc.CompassWidget_mc;
                    var msg:Dynamic = stock.HUDNotificationsGroup_mc.Messages_mc;
                    var heading:Dynamic = stock.HUDNotificationsGroup_mc.QuestUpdates_mc;
                    var panel:Dynamic = stock.HUDNotificationsGroup_mc.QuestVaultBoy_mc;
                    var bounds:flash.geom.Rectangle = panel.getBounds(stock);
                    check(panel.parent == heading && panel.visible && panel.bUseShadedBackground &&
                          panel.VaultBoyImageInternal_mc.numChildren == 1 &&
                          heading.QuestName_tf.text == "OUT OF TIME" && heading.UpdateType_tf.text == "STARTED:" &&
                          Math.abs(bounds.width-221.6)<.2 && Math.abs(bounds.height-157)<.2 &&
                          Math.abs(bounds.x-64)<.2 && Math.abs(bounds.y-77)<.2 &&
                          bounds.bottom < heading.UpdateType_tf.getBounds(stock).top,
                          "stock quest animation and brackets above the title");
                    var objectives:Dynamic = stock.HUDNotificationsGroup_mc.ObjectiveUpdates_mc;
                    var expected = ["Talk to Codsworth","Go home","Leave Vault 111"];
                    check(objectives.parent == heading && objectives.visible &&
                          objectives.ShownObjectivesV.length == 0 && objectives.ObjectiveDataV.length == 0 &&
                          objectives.ObjectiveItemPoolV.length == 4 && objectives.numChildren == 7 &&
                          root.HUDNotificationsGroup_mc.ObjectiveUpdates_mc.ShownObjectivesV.length == 0,
                          "private row artwork leaves both notification queues empty");
                    var bottom:Float = heading.UpdateType_tf.getBounds(stock).bottom;
                    for (i in 0...3) {
                        var body:Dynamic = objectives.getChildAt(4+i);
                        var rect:flash.geom.Rectangle = body.getBounds(stock);
                        check(body.visible && body.alpha==1 && body.parent==objectives &&
                              body.ObjectiveMessage_tf.text==expected[i] &&
                              body.ObjectiveIcons_mc.visible==(i>0) &&
                              body.ObjectiveListItemBG_mc.transform.colorTransform.alphaOffset>0 &&
                              (i==0 || body.ObjectiveIcons_mc.currentLabel=="Completed") &&
                              Math.abs(body.y-35.65*i)<.1 && rect.top>bottom &&
                              (i==0 || Math.abs(rect.top-bottom-4)<.1),
                              "native objective text, check mark and spacing "+i);
                        bottom=rect.bottom;
                    }
                    check(Math.abs(bottom-410.95)<.2, "last objective sets the lower edge of the sample");
                    check(stock.alpha == 1 && effects.numChildren == 3 &&
                          effects.getChildAt(0).Icon_mc.currentFrame == 51 &&
                          Math.abs(effects.getChildAt(0).height-23)<.2,
                          "stock effect clips");
                    var rows:Dynamic = loot.ListItems_mc;
                    check(loot.ItemDataA.length == 0 && msg.MessageArray.length == 0,
                          "preview leaves both typed vectors empty");
                    check(rows.ItemText0.visible && rows.ItemText0.selected && !rows.ItemText1.selected &&
                          rows.ItemText0.ItemName_tf.text == "Stimpak" && rows.ItemText4.visible &&
                          rows.ItemText4.ItemName_tf.text == "Adhesive" && loot.AButton.ButtonVisible &&
                          rows.ItemText4.getBounds(root).bottom < loot.ButtonHintBar_mc.getBounds(root).top,
                          "five real loot rows above the button bar");
                    check(msg.numChildren > 0 && stock.btMessage.parent == msg &&
                          stock.btMessage.HUDMessageItemInternal_mc.MessageText_tf.text == "Stimpak added.",
                          "stock message data redraw");
                    check(compass.OtherMarkerHolder_mc.numChildren == 1 && msg.numChildren > 0 &&
                          msg.getChildAt(0).HUDMessageItemInternal_mc.alpha == 1, "compass and messages");
                    check(Math.abs(stock.LeftMeters_mc.HPMeter_mc.MeterBar_mc.width-150)<.2,
                          "meter fraction");
                    check(stock.CenterGroup_mc.RolloverWidget_mc.RolloverName_tf.text == "PIPER" &&
                          stock.HUDNotificationsGroup_mc.XPMeter_mc.NumberText.text == "25", "prompt and XP");
                    Lib.trace("Stock ready");
                });
                wait(121,function() {
                    Native.moveQuest(stock);
                    var moved:flash.geom.Rectangle = stock.btQuestPanel.getBounds(stock);
                    var title:flash.geom.Rectangle = stock.HUDNotificationsGroup_mc.QuestUpdates_mc.UpdateType_tf.getBounds(stock);
                    var list:flash.geom.Rectangle = stock.btObjectives.getBounds(stock);
                    check(Math.abs(moved.width-221.6*1.25)<.2 && Math.abs(moved.height-157*1.25)<.2 &&
                          Math.abs(title.x-181)<.2 && Math.abs(title.y-314)<.2 &&
                          Math.abs(list.x-title.x-3*1.25)<.2 && Math.abs(list.y-title.y-64*1.25)<.2 &&
                          Math.abs(list.width-344*1.25)<.2 && Math.abs(list.height-102.95*1.25)<.2 &&
                          Math.abs(moved.x-title.x-3*1.25)<.2 && Math.abs(title.y-moved.bottom-10*1.25)<.2,
                          "dragging and zooming keeps the title, panel and objectives together");
                    Native.off(stock);
                    check(stock.alpha == 0 && stock.btLayer.numChildren == 0, "release clears preview");
                    Native.again(stock);
                    check(stock.btQuestPanel.VaultBoyImageInternal_mc.numChildren==1 &&
                          stock.btLayer.contains(stock.btQuestPanel) && stock.btLayer.contains(stock.btObjectives) &&
                          stock.btObjectives.numChildren==7 && stock.btObjectives.getChildAt(4).visible &&
                          stock.btObjectives.getChildAt(5).visible && stock.btObjectives.getChildAt(6).visible,
                          "quest animation and objectives reused");
                    check(stock.visible && stock.alpha == 1 && stock.btLayer.numChildren == 19 && stock.BottomCenterGroup_mc.SubtitleText_mc.y == subtitleY-70 &&
                          stock.CenterGroup_mc.QuickContainerWidget_mc.ListItems_mc.ItemText4.visible &&
                          stock.HUDNotificationsGroup_mc.Messages_mc.getChildAt(0) == stock.btMessage &&
                          stock.RightMeters_mc.HUDActiveEffectsWidget_mc.ClipHolderInternal.numChildren == 3,
                          "reselect and reposition without duplicate widgets");
                    Native.dialogueBox(stock);
                });
                wait(129,function() {
                    var b = stock.btWidget.getBounds(stock);
                    check(b.x==480 && b.y==488 && b.width==320 && Math.abs(b.height-160)<.1, "sample reply bounds");
                    check(stock.btLayer.numChildren==1 && stock.btWidget.numChildren==5 &&
                          stock.btRow.ItemName_tf.text=="Yes.", "four sample dialogue rows and frame");
                    Lib.trace("Box ready");
                });
                wait(163,function() {
                    Lib.current.removeChild(samples);
                    samples.unloadAndStop();
                    root.visible = true;
                    Native.drag(root);
                    Lib.current.removeChild(layer);
                    layer.unloadAndStop();
                    check(hp.x == sx+80 && hp.y == sy-212 && ax == ap.x, "move health only");
                    check(!hidden.visible && hidden.y == subtitleY-67, "exit while dragging hidden subtitles");
                    load("HUDMenu.swf",again);
                });
            });
            layer.load(new URLRequest("CursorMenu.swf"),new LoaderContext(false,new ApplicationDomain(null)));
        });
    }

    static function again(root:Dynamic) {
        var hp:Dynamic = root.LeftMeters_mc.HPMeter_mc;
        var x:Float = hp.x, y:Float = hp.y;
        Native.restore(root);
        check(hp.x == x+80 && hp.y == y-212, "restore without drift");
        Native.clamp(root);
        var box = hp.getBounds(root);
        check(box.x >= -0.5 && box.y >= -0.5 && box.x < 1 && box.y < 1, "clamp to screen");
        Native.cancel(root);
        check(hp.x == x+80 && hp.y == y-212, "focus loss and failed save");
        Native.reset(root);
        check(hp.x == x && hp.y == y, "right button resets only health");
        var width:Float = hp.width;
        Native.grow(root);
        check(Math.abs(hp.width/width-1.2)<.001, "wheel up enlarges live HP");
        Native.shrink(root);
        check(Math.abs(hp.width/width-.8)<.001, "wheel down shrinks live HP");
        Native.original(root);
        check(hp.width==width && hp.x==x && hp.y==y, "restore authored size");
        Lib.trace("HUD passed");
        load("ButtonBarMenu.swf",function(bar:Dynamic) {
            Native.stripHover(bar);
            wait(4,function() {
                Native.stripRefresh(bar);
                var b:Dynamic = bar.bartender.getBounds(bar);
                check(bar.bartender.visible && bar.btReset.PCKey=="R)" && bar.btElements.PCKey=="H)" &&
                      bar.btReset.textField_tf.text=="RESET" && bar.btElements.textField_tf.text=="HUD ELEMENTS" &&
                      bar.btReset.bMouseOver && b.x>724 && b.right<1023 && b.y==250,
                      "stock key hints, brackets and hover "+b);
                var options = new Loader();
                Lib.current.addChild(options);
                options.contentLoaderInfo.addEventListener(Event.COMPLETE,function(_) {
                    var menu:Dynamic = options.content;
                    Native.stockList(menu);
                    var list:Dynamic=menu.btList;
                    var row:Dynamic=list.GetClipByIndex(0);
                    var next:Dynamic=list.GetClipByIndex(1);
                    var frame:Dynamic=menu.btFrame;
                    var outer:flash.geom.Rectangle=frame.getBounds(menu);
                    check(Math.abs(outer.x+outer.width/2-b.x-b.width/2)<1 && outer.top>b.bottom,
                          "Settings frame centred on the full hint bar");
                    check(frame.parent==menu.bartender && frame.visible && frame.alpha==1 &&
                          outer.width>370 && outer.width<372 && outer.height>309 && outer.height<311 &&
                          outer.top<list.ScrollUp.getBounds(menu).top &&
                          outer.bottom>list.ScrollDown.getBounds(menu).bottom &&
                          outer.containsRect(row.getBounds(menu)), "stock top and bottom brackets");
                    check(!menu.Menu_mc.visible && list.itemsShown==8 && list.maxScrollPosition==12 &&
                          !list.ScrollUp.visible && list.ScrollDown.visible && row.textField.text=="Health" &&
                          row.getChildAt(2).textField.text=="YES" && next.getChildAt(2).textField.text=="NO" &&
                          row.textField.getTextFormat().font=="$MAIN_Font", "native Settings rows");
                    Lib.trace("Picker ready");
                    wait(17,function(){
                        Native.stockWheel(menu);
                        check(list.scrollPosition==1 && list.ScrollUp.visible, "stock mouse wheel");
                        Native.stockDown(menu);
                        check(list.scrollPosition==2, "down chevron");
                        Native.stockUp(menu);
                        check(list.scrollPosition==1, "up chevron");
                        Native.stockEnd(menu);
                        check(list.scrollPosition==12 && !list.ScrollDown.visible && list.ScrollUp.visible &&
                              list.GetClipByIndex(7).textField.text=="Dialogue", "last row and chevrons");
                        var last:Dynamic=list.GetClipByIndex(7);
                        Native.lastOn(menu);
                        check(list.selectedIndex==19 && list.selectedEntry.value==1 &&
                              last.getChildAt(2).textField.text=="YES", "native last-row toggle on");
                        Native.lastOff(menu);
                        check(list.selectedEntry.value==0 && last.getChildAt(2).textField.text=="NO",
                              "native last-row toggle off");
                        Native.stockSync(menu);
                        check(list.scrollPosition==12 && list.selectedIndex==19 &&
                              list.GetClipByIndex(7).getChildAt(2).textField.text=="YES",
                              "change in live visibility preserves the last page and updates its label");
                        Lib.trace("Scrolled ready");
                    });
                    wait(28,function(){
                        Native.keyUp(menu);
                        check(list.selectedIndex==18 && list.scrollPosition==12, "Up selects Messages");
                        Native.keyYes(menu);
                        check(list.selectedIndex==18 && list.selectedEntry.value==1 &&
                              list.GetClipByIndex(6).getChildAt(2).textField.text=="YES",
                              "Right selects YES and stops at the limit");
                        Native.keyNo(menu);
                        check(list.selectedIndex==18 && list.selectedEntry.value==0 &&
                              list.GetClipByIndex(6).getChildAt(2).textField.text=="NO",
                              "Left selects NO and stops at the limit");
                        Native.keyDown(menu);
                        check(list.selectedIndex==19 && list.scrollPosition==12, "Down stops on Dialogue");
                        Native.keyScroll(menu);
                        check(list.selectedIndex==11 && list.scrollPosition==11 &&
                              list.GetClipByIndex(0).textField.text=="Stealth" &&
                              list.ScrollUp.visible && list.ScrollDown.visible, "keyboard page transition");
                        Lib.trace("Settings keyboard passed");
                    });
                    wait(35,function(){
                        Lib.current.removeChild(options);
                        options.unloadAndStop();
                        load("MessageBoxMenu.swf",resetPrompt);
                    });
                });
                options.load(new URLRequest("MainMenu.swf"),new LoaderContext(false,new ApplicationDomain(null)));
            });
        });
    }

    static function resetPrompt(root:Dynamic) {
        Native.resetBox(root);
        var m:Dynamic = root.Menu_mc;
        var yes:Dynamic = m.List_mc.GetClipByIndex(0);
        var no:Dynamic = m.List_mc.GetClipByIndex(1);
        check(m.visible && root.alpha==1 && m.BGRectBlack_mc.visible && !m.mouseChildren &&
              m.Body_tf.text.indexOf("HUD positions") >= 0 &&
              yes.textField.text=="Yes" && no.textField.text=="No" && m.List_mc.selectedIndex==1 &&
              yes.getBounds(root).bottom < no.getBounds(root).top, "stock reset question and No default");
        Lib.trace("Reset ready");
        wait(20,function() { load("HUDMenu.swf",wheelSample); });
    }

    static function wheelSample(root:Dynamic) {
        root.alpha=0;
        Native.loadWheel(root);
        var attempts=0;
        function ready() {
            if (root.btWheel.content==null || root.btWheel.content.Menu_mc==null) {
                check(++attempts<120, "stock dialogue preview loaded");
                wait(1,ready);
                return;
            }
            Native.showWheel(root);
            wait(18,function() {
                var h:Dynamic=root.btMenu.FadeHolder_mc;
                var buttons:Array<Dynamic>=[h.Question,h.Neutral,h.Negative,h.Positive];
                var labels=["WHERE ARE WE?", "LET'S TRADE.", "NO, THANKS.", "YES."];
                check(!root.mouseChildren && !root.mouseEnabled && !root.btMenu.mouseChildren &&
                    root.alpha==1 && root.btLayer.numChildren==1, "read-only stock sample");
                for (i in 0...4) check(buttons[i].visible && buttons[i].currentLabel=="showButton" &&
                    buttons[i].Holder.Button_mc.textField_tf.text==labels[i],"stock caption "+i);
                var before:flash.geom.Rectangle=h.Question.getBounds(root);
                Lib.trace("Wheel sample ready");
                wait(18,function() {
                    Native.moveWheel(root);
                    var after:flash.geom.Rectangle=h.Question.getBounds(root);
                    check(h.x==-90 && h.y==-266 && Math.abs(after.width-before.width*1.25)<.1 &&
                        Math.abs(after.x-(550+(before.x-640)*1.25))<.1,"wheel sample pivot and zoom");
                    Native.hideWheel(root);
                    check(root.alpha==0,"wheel sample released");
                    load("DialogueMenu.swf",wheel);
                });
            });
        }
        wait(1,ready);
    }

    static function wheel(root:Dynamic) {
        var menu:Dynamic = root.Menu_mc, holder:Dynamic = menu.FadeHolder_mc;
        var x:Float = holder.x, y:Float = holder.y;
        var buttons:Array<Dynamic> = [];
        var calls:Array<Int> = [];
        menu.BGSCodeObj = {
            registerObjects:function(a,b,c,d,e) { buttons = [a,b,c,d]; },
            onButtonRelease:function(i:Int) { calls.push(i); },
            OnSpeechChallengeAnimComplete:function() {}
        };
        menu.onCodeObjCreate();
        menu.SetPlatform(0,false);
        menu.EnableMenu();
        var lines = ["Yes.", "No.", "Let's trade.", "Where are we?"];
        for (i in 0...4) menu.SetButtonText(i,lines[i]);
        menu.ShowButtonHelp();
        wait(15,function() {
            check(buttons.length == 4 && buttons[0] == holder.Positive && buttons[3] == holder.Question &&
                  menu.visible && holder.visible, "game response registration");
            var before = [for (button in buttons) button.getBounds(root)];
            Native.wheel(root);
            for (i in 0...4) {
                var b:Dynamic = buttons[i];
                var box = b.getBounds(root);
                check(b.visible && b.alpha > 0 && b.currentLabel == "showButton" && b.mouseEnabled &&
                      Math.abs(box.x-before[i].x+120) < .1 && Math.abs(box.y-before[i].y+90) < .1,
                      "shared wheel drag, slot "+i);
            }
            check(calls.length == 0, "drag without selection");
            Lib.trace("Wheel ready");
        });
        wait(36,function() {
            check(menu.ProcessUserEvent("MultiActivateX",true), "original wheel press");
            menu.ProcessUserEvent("MultiActivateX",false);
            menu.HideButtonHelp();
            Native.wheelHide(root);
            check(calls.join(",") == "2" && holder.Neutral.currentLabel == "slowHideButton" &&
                  holder.Question.currentLabel == "hideButton" && holder.x == x-120 && holder.y == y-90,
                  "wheel action and fade stay at moved position");
        });
        wait(82,function() {
            for (b in buttons) check(!b.visible, "wheel hidden after confirmation");
            Native.wheelOff(root);
            check(holder.x == x && holder.y == y, "release hidden wheel");
            load("DialogueMenu.swf",conversation);
        });
    }

    static function conversation(root:Dynamic) {
        var menu:Dynamic = root.Menu_mc;
        var holder:Dynamic = menu.FadeHolder_mc;
        var x:Float = holder.x, y:Float = holder.y;
        var calls:Array<Int> = [];
        wait(5,function() {
            check(holder.x == x && holder.y == y, "vanilla wheel unchanged");
            Layout.init(root);
            menu.BGSCodeObj = {
                registerObjects:function(a,b,c,d,e) {},
                onButtonRelease:function(i:Int) { calls.push(i); },
                OnSpeechChallengeAnimComplete:function() {}
            };
            menu.onCodeObjCreate();
            menu.SetPlatform(0,false);
            menu.EnableMenu();
            var lines = ["Yes.", "No.", "Let's trade.", "Where are we?"];
            for (i in 0...4) menu.SetButtonText(i,lines[i]);
            menu.ShowButtonHelp();
            wait(15,function() {
                Layout.load(root);
                var attempts = 0;
                function bind() {
                    var src:Dynamic = holder.f3Source.content;
                    if (src == null || holder.f3Loot.content == null || !src.CaravanList_mc.initialized) {
                        check(attempts++ < 80, "F3dialog list did not initialize");
                        wait(1,bind);
                        return;
                    }
                    Layout.bind(root,function(e:Event) {
                        e.stopImmediatePropagation();
                        var event = ["MultiActivateY","MultiActivateX","MultiActivateB","MultiActivateA"][holder.f3Hud.choices.selectedIndex];
                        if (menu.ProcessUserEvent(event,true)) menu.ProcessUserEvent(event,false);
                    });
                    var hud:Dynamic = holder.f3Hud;
                    var list:Dynamic = hud.choices;
                    Layout.resize(root,hud,320);
                    list.border.height = 440;
                    list.selectedIndex = -1;
                    list.entryList = [for (i in 0...4) {text:Layout.caption(lines[3-i])}];
                    list.InvalidateData();
                    Layout.show(root,hud,list.shownItemsHeight,320);
                    wait(4,function() {
                        var host = holder.Question.getBounds(root);
                        var panel = hud.getBounds(root);
                        check(host.equals(panel), "registered button matches the whole reply list");
                        check(hud.parent == holder.Question && holder.Question.currentLabel == "showButton" &&
                              holder.Question.visible && holder.Question.alpha == 1 && holder.Question.mouseChildren &&
                              holder.Neutral.alpha == 0 && holder.Positive.alpha == 0 && holder.Negative.alpha == 0,
                              "one interactive button hosts the list");
                        Native.replies(root);
                    });
                    wait(11,function() {
                        check(holder.x == x-365 && holder.y == y-140 && calls.length == 0,
                            "move list without choosing a response");
                    });
                    wait(14,function() {
                        check(holder.Question.mouseChildren && !Reflect.hasField(root,"bartender"), "F3dialog click routing");
                        Layout.resize(root,hud,800);
                        Layout.show(root,hud,list.shownItemsHeight,800);
                        Native.wide(root);
                    });
                    wait(18,function() {
                        var b = hud.getBounds(root);
                        check(b.x >= -0.5 && b.x < 1 && b.width > 795, "wider page kept onscreen");
                        Layout.resize(root,hud,320);
                        Layout.show(root,hud,list.shownItemsHeight,320);
                        Native.narrow(root);
                    });
                    wait(22,function() {
                        check(holder.x == x-365, "restore the saved offset on a narrow page");
                        // Exercise a page recreated at its default anchor. Apply the
                        // saved position in the same enterFrame dispatch as F3dialog.
                        function populate(_:Event) {
                            menu.removeEventListener(Event.ENTER_FRAME,populate);
                            holder.x = x; holder.y = y;
                            Layout.show(root,hud,list.shownItemsHeight,320);
                        }
                        function apply(_:Event) {
                            menu.removeEventListener(Event.ENTER_FRAME,apply);
                            Native.initialPage(root);
                        }
                        function verify(_:Event) {
                            menu.removeEventListener(Event.ENTER_FRAME,verify);
                            check(holder.x == x-365 && holder.y == y-140, "first visible reply frame");
                            var anchor:flash.geom.Rectangle = list.GetClipByIndex(1).getBounds(root);
                            var width = hud.getBounds(root).width;
                            Native.zoomReplies(root);
                            var target:flash.geom.Rectangle = list.GetClipByIndex(1).getBounds(root);
                            Lib.trace("Reply zoom "+anchor+" -> "+target+" holder "+holder.x+","+holder.y);
                            check(Math.abs(target.x+target.width/2-anchor.x-anchor.width/2)<1 &&
                                  Math.abs(target.y+target.height/2-anchor.y-anchor.height/2)<1,
                                  "keep the second reply under the pointer");
                            check(Math.abs(hud.getBounds(root).width/width-1.1)<.001 && holder.Question.mouseChildren,
                                  "resize reply list and preserve routing");
                            Lib.trace("click reply "+Std.int(target.x+target.width/2)+" "+Std.int(target.y+target.height/2));
                        }
                        menu.addEventListener(Event.ENTER_FRAME,apply,false,-100);
                        menu.addEventListener(Event.ENTER_FRAME,populate);
                        menu.addEventListener(Event.ENTER_FRAME,verify,false,-200);
                        function clicked() {
                            if (calls.length == 0) {
                                wait(1,clicked);
                                return;
                            }
                            check(calls.join(",") == "2", "original row action");
                            var clickedRow:flash.geom.Rectangle=list.GetClipByIndex(1).getBounds(root);
                            menu.HideButtonHelp();
                            Layout.confirm(root,hud,320);
                            Native.confirm(root);
                            wait(3,function() {
                                var currentRow:flash.geom.Rectangle=list.GetClipByIndex(1).getBounds(root);
                                check(Math.abs(currentRow.x-clickedRow.x)<.1 && Math.abs(currentRow.y-clickedRow.y)<.1 &&
                                    Math.abs(currentRow.width-clickedRow.width)<.1 && Math.abs(currentRow.height-clickedRow.height)<.1 &&
                                    Math.abs(holder.scaleX-1.1)<.001 && hud.parent==holder.Neutral,
                                    "selected row retains its screen position, wrapping and zoom");
                                check(!holder.Neutral.mouseChildren, "confirmation read only");
                                Lib.trace("Dialogue passed");
                            });
                        }
                        wait(1,clicked);
                    });
                }
                wait(2,bind);
            });
        });
    }
}
