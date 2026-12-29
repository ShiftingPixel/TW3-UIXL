package red.game.witcher3.menus.common_menu
{
	import flash.display.Sprite;
	import red.game.witcher3.data.KeyBindingData;
	import red.game.witcher3.managers.InputManager;
	import uixl.KeyHints;

	/**
	 * Stand-in for the bar of button hints in the game's popups: its two lists, and what happens on a key. The two methods
	 * UIXL hooks go through KeyHints here, as the build does it in the game's file.
	 */
	public class ModuleInputFeedback extends Sprite
	{
		public var buttons:Array = [];      // the hints shown
		public var actions:Array = [];      // what the popup was told to do
		private var data:Array;
		private var common:Array = [];

		public function handleSetupButtons(list:Object):void
		{
			data = list as Array;
			refreshButtonList();
		}

		public function appendButton(action:int, nav:String, key:int, label:String):void
		{
			common.push(hint(action, nav, key, label));
			refreshButtonList();
		}

		public function refreshButtonList():void
		{
			if (!data && common.length == 0) return;
			buttons = KeyHints.barList(this, prepareButtonsList, data, common, InputManager.pad);
		}

		private function prepareButtonsList(a:Array, b:Array, pad:Boolean):Array
		{
			var out:Array = [];
			for each (var h:Object in (a ? a : []).concat(b)) if (pad ? h.gamepad_navEquivalent : h.keyboard_keyCode > 0) out.push(h);
			return out;
		}

		/** a key let go: the hint for it acts, and without one Escape does too, as action 0 */
		public function release(nav:String, key:int):void
		{
			for each (var h:Object in buttons)
				if (InputManager.pad ? h.gamepad_navEquivalent == nav : h.keyboard_keyCode == key) { act(h); return; }
			if (key == 27) act(hint(0, "escape-gamepad_B", 27, ""));
		}

		private function act(h:Object):void
		{
			KeyHints.barAction(this, activateButton, h, null, false);
		}

		private function activateButton(h:KeyBindingData, event:Object = null, mouse:Boolean = false):void
		{
			actions.push(h.actionId);
		}

		public static function hint(action:int, nav:String, key:int, label:String):KeyBindingData
		{
			var h:KeyBindingData = new KeyBindingData();
			h.actionId = action;
			h.gamepad_navEquivalent = nav;
			h.keyboard_keyCode = key;
			h.label = label;
			return h;
		}
	}
}
