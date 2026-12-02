package mods.uixlexamplequicksave
{
	import flash.display.DisplayObject;
	import flash.display.DisplayObjectContainer;
	import flash.display.Sprite;
	import flash.geom.Rectangle;
	import flash.text.TextField;
	import flash.text.TextFieldAutoSize;

	import uixl.Control;
	import uixl.Data;
	import uixl.Focus;
	import uixl.Input;
	import uixl.Place;
	import uixl.Screen;
	import uixl.State;
	import uixl.style.Game;

	/**
	 * Two buttons under the pause menu's list, in the game's look (uixl.style.Game.button):
	 *   "Quick save"           a click saves (greyed out where the game does not allow saving)
	 *   "Hold: quick load"     hold it for one second to load the last save (holding guards against a slip)
	 * and a status line under them ("Saved"). Mouse, keyboard and pad: down at the end of the menu's list moves into the
	 * buttons (uixl.Input, uixl.Focus), left and right move between them, A/Enter presses, B/Escape or up goes back.
	 */
	public class QuickSave
	{
		private static const W:Number = 220;
		private static const H:Number = 44;

		public static function afterConfigUI(self:Object):void
		{
			var menu:DisplayObjectContainer = self as DisplayObjectContainer;
			var list:Object = self.menuListModule;
			if (!menu || !(list is DisplayObject)) return;   // another mod changed the menu: do nothing rather than fail
			var s:Object = State.of(self);

			var bar:Sprite = new Sprite();
			menu.addChild(bar);
			var save:Control = button(bar, self, 0, "Quick save");
			save.onClick = function(c:Control):void {
				status(self, "Saving ...");
				Data.call(self, "OnUixlQuickSave", "save");
			};
			var load:Control = button(bar, self, W + 16, "Hold: quick load");
			load.onHold = function(c:Control):void {
				Data.call(self, "OnUixlQuickSave", "load");
			};
			s.uixlQuickSave = save;

			var line:TextField = new TextField();
			line.autoSize = TextFieldAutoSize.LEFT;
			line.selectable = false;
			line.mouseEnabled = false;
			Game.textLike(line, self.txtVersion);
			line.y = H + 10;
			bar.addChild(line);
			s.uixlQuickSaveLine = line;

			// under the list; at a fixed place if the list shows nothing or the bar would be off the screen
			var screen:Rectangle = Screen.bounds(menu);
			if (!Place.below(bar, list, 40, Place.START) || (screen && !screen.containsRect(bar.getBounds(menu))))
				Place.at(bar, 120, 960);

			var focus:Focus = new Focus([save, load]);
			focus.leaveAt = {up: true, down: false, left: false, right: false};
			s.uixlQuickSaveFocus = focus;
			Input.listen(menu.stage, function(e:Object):void {
				var i:Object = Input.read(e);
				if (i.down && i.nav == Input.DOWN && !focus.active && Focus.atBottom(list))
				{
					Input.consume(e);
					focus.enter(0);
				}
			});

			Data.bind(self, "uixlquicksave.status", function(text:String):void { status(self, text); });
			Data.call(self, "OnUixlQuickSaveReady");
		}

		// !add IngameMenu.uixlQuickSaveEnable(allowed): WitcherScript says whether the game allows saving now
		public static function enable(self:Object, allowed:Boolean):void
		{
			var save:Control = State.of(self).uixlQuickSave as Control;
			if (save) save.disabled = !allowed;
		}

		private static function status(self:Object, text:String):void
		{
			var line:TextField = State.of(self).uixlQuickSaveLine as TextField;
			if (line) line.text = text;
		}

		private static function button(bar:Sprite, self:Object, x:Number, text:String):Control
		{
			var sprite:Sprite = new Sprite();
			var label:TextField = new TextField();
			label.selectable = false;
			Game.textLike(label, self.txtVersion);
			sprite.addChild(label);
			sprite.x = x;
			bar.addChild(sprite);
			return new Control(sprite, function(c:Control):void {
				Game.button(c, W, H, {label: label, text: text});
			});
		}
	}
}
