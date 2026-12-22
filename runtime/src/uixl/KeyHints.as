package uixl
{
	import flash.display.DisplayObject;
	import flash.events.Event;

	/**
	 * The button hints at the bottom of a menu: a mod's own in addition to the menu's or instead of them, for as
	 * long as its element is in use.
	 *
	 *   var hide:Function = KeyHints.show(panel, [
	 *       {nav: Input.PRESS, text: Text.loc("mymod_load")},
	 *       {nav: Input.PRESS, text: Text.loc("mymod_save"), holdMs: save.holdMs},
	 *       {nav: Input.BACK, text: Text.loc("panel_mainmenu_back")}]);
	 *
	 * A hint has a text and either nav (Input.PRESS: A and Enter, Input.BACK: B and Escape) or pad, the game's name of a
	 * gamepad button ("gamepad_X"), and key, a key code; without one of the two it is left out on that device. holdMs
	 * is for a key that has to be held: how long, as Control.holdMs. The hint then has the game's word for holding, and on
	 * the gamepad a circle around the button fills while it is held.
	 *
	 * The menu's hints stay, except those for a key that one of the mod's hints names. A hint without text shows nothing
	 * and only takes the menu's away; uixl.Focus does this for its keys by itself. With replace (the third argument) all
	 * of the menu's hints go.
	 *
	 * Hints only tell the player about the keys, the mod handles them itself. The menu does not act on a hint of its own
	 * that is not there.
	 */
	public class KeyHints
	{
		private static const PRESS:Object = {pad: "enter-gamepad_A", key: 13};
		private static const BACK:Object = {pad: "escape-gamepad_B", key: 27};
		private static const SPACE:int = 32;     // also Input.PRESS, but Enter is the one shown

		private static var sets:Array = [];      // {hints, replace}: the last one with replace is seen, and all after it
		private static var telling:Boolean = false;

		/**
		 * Shows hints until the returned function is called or d leaves the stage; then the hints shown before come back.
		 * replace: instead of what is shown now, else in addition to it.
		 * d has to be on the stage of a menu.
		 */
		public static function show(d:DisplayObject, hints:Array, replace:Boolean = false):Function
		{
			if (!d || !d.stage) return function():void {};
			var root:DisplayObject = d.stage.getChildAt(0);
			var item:Object = {hints: hints, replace: replace};
			var hide:Function = function(e:Event = null):void {
				var i:int = sets.indexOf(item);
				if (i < 0) return;
				sets.splice(i, 1);
				d.removeEventListener(Event.REMOVED_FROM_STAGE, hide);
				tell(root);
			};
			sets.push(item);
			d.addEventListener(Event.REMOVED_FROM_STAGE, hide, false, 0, false);
			tell(root);
			return hide;
		}

		// once for all changes of a frame, as one set often replaces another
		private static function tell(root:DisplayObject):void
		{
			if (telling) return;
			telling = true;
			Frame.next(root, function():void {
				telling = false;
				var from:int = sets.length - 1;
				while (from >= 0 && !sets[from].replace) from--;
				for (var i:int = 0; i < sets.length; i++)
					for each (var h:Object in sets[i].hints) if (i >= from || !h.text) tellOne(root, h);
				Data.call(root, "OnUixlKeyHints", from < 0);   // true: the menu's stay
			});
		}

		private static function tellOne(root:DisplayObject, h:Object):void
		{
			var keys:Object = h.nav == Input.PRESS ? PRESS : (h.nav == Input.BACK ? BACK : h);
			Data.call(root, "OnUixlKeyHint", keys.pad ? String(keys.pad) : "", int(keys.key), h.text ? String(h.text) : "", int(h.holdMs));
			if (keys == PRESS) Data.call(root, "OnUixlKeyHint", "", SPACE, "", 0);
		}
	}
}
