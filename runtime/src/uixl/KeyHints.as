package uixl
{
	import flash.display.DisplayObject;
	import flash.display.DisplayObjectContainer;
	import flash.events.Event;
	import flash.utils.getDefinitionByName;

	/**
	 * The button hints at the bottom of a menu or in a popup: a mod's own in addition to the menu's or instead of them,
	 * for as long as its element is in use.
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
	 * A menu's hints are in the common menu's file, which uixl.ws fills. A popup has a bar of its own, where UIXL hooks what
	 * it shows (barList) and does (barAction). In a popup without one nothing happens.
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
		 * d has to be on the stage of a menu or popup.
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
				var all:Array = [];
				for (var i:int = 0; i < sets.length; i++)
					for each (var h:Object in sets[i].hints) if (i >= from || !h.text) all.push(h);
				if ("getPopupName" in root)
				{
					shown = sets.length > 0 ? {hints: all, alone: from >= 0} : null;
					refresh(root);
					return;
				}
				for each (h in all) tellOne(root, h);
				Data.call(root, "OnUixlKeyHints", from < 0);   // true: the menu's stay
			});
		}

		private static function tellOne(root:DisplayObject, h:Object):void
		{
			var keys:Object = keysOf(h);
			Data.call(root, "OnUixlKeyHint", keys.pad ? String(keys.pad) : "", int(keys.key), h.text ? String(h.text) : "", int(h.holdMs));
			if (keys == PRESS) Data.call(root, "OnUixlKeyHint", "", SPACE, "", 0);
		}

		private static function keysOf(h:Object):Object
		{
			return h.nav == Input.PRESS ? PRESS : (h.nav == Input.BACK ? BACK : h);
		}

		// ----- a popup's own bar -----

		private static const BAR:String = "red.game.witcher3.menus.common_menu.ModuleInputFeedback";
		private static var bar:Object;           // the popup's bar, once looked for
		private static var shown:Object;         // {hints, alone}: what the bar shows of the mods; null: only the popup's
		private static var asked:Boolean;        // the bar has asked for its list (barList)

		private static function refresh(root:DisplayObject):void
		{
			if (!bar || !bar.stage) bar = findBar(root);
			if (!bar) return;
			asked = false;
			bar.refreshButtonList();
			if (!asked && shown) bar.handleSetupButtons([]);   // without a list of its own it does not ask
		}

		// By its class, as its name differs between the popups. The window for choosing an item has two more bars beside its
		// title; the main one there has the usual name
		private static function findBar(root:DisplayObject):Object
		{
			var type:Class;
			try { type = getDefinitionByName(BAR) as Class; } catch (e:*) { return null; }
			var found:Object = null;
			var todo:Array = [root];
			for (var i:int = 0; i < todo.length; i++)
			{
				var d:DisplayObject = todo[i];
				if (d is type)
				{
					if (d.name == "mcInputFeedback") return d;
					if (!found) found = d;
					continue;
				}
				var c:DisplayObjectContainer = d as DisplayObjectContainer;
				for (var k:int = 0; c && k < c.numChildren; k++) if (c.getChildAt(k)) todo.push(c.getChildAt(k));
			}
			return found;
		}

		/**
		 * UIXL's own hook (build.cpp) around prepareButtonsList of a popup's bar: the hints for the device in use, from the
		 * popup's two lists. The lists stay as they are, so the popup may change them at any time.
		 */
		public static function barList(self:Object, original:Function, list:Array, more:Array, pad:Boolean):Array
		{
			if (self != bar) return original(list, more, pad);
			asked = true;
			if (!shown) return original(list, more, pad);
			var out:Array = [];
			if (!shown.alone)
				for each (var own:Object in original(list, more, pad)) if (!taken(own, pad)) out.push(own);
			var type:Class = getDefinitionByName("red.game.witcher3.data.KeyBindingData") as Class;
			var mods:Array = [];
			for each (var h:Object in shown.hints)
			{
				if (!h.text) continue;
				var keys:Object = keysOf(h);
				var b:Object = new type();
				b.actionId = mods.length;        // of two for one key the bar keeps the higher one: the last
				b.gamepad_navEquivalent = keys.pad ? String(keys.pad) : "";
				b.keyboard_keyCode = int(keys.key);
				b.label = String(h.text);
				if (int(h.holdMs) > 0)
				{
					b.hasHoldPrefix = true;      // the button writes the game's word for holding itself
					b.holdDuration = h.holdMs / 1000;
				}
				mods.push(b);
			}
			return out.concat(original(mods, [], pad));
		}

		/**
		 * UIXL's own hook around activateButton of a popup's bar, which acts on the key of a hint or a click on it: not for
		 * the mods' keys. The bar also acts on B and Escape without a hint for them.
		 */
		public static function barAction(self:Object, original:Function, hint:Object, ... more):void
		{
			if (self == bar && shown && (shown.alone || taken(hint, Input.isPad))) return;
			original.apply(null, [hint].concat(more));
		}

		// one of the mods' hints is for this key: the same button, or on the keyboard the same key
		private static function taken(hint:Object, pad:Boolean):Boolean
		{
			for each (var h:Object in shown.hints)
			{
				var keys:Object = keysOf(h);
				if (keys.pad && keys.pad == hint.gamepad_navEquivalent) return true;
				if (pad || !hint.keyboard_keyCode) continue;
				if (keys.key == hint.keyboard_keyCode || (keys == PRESS && hint.keyboard_keyCode == SPACE)) return true;
			}
			return false;
		}
	}
}
