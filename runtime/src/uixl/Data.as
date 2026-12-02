package uixl
{
	import flash.utils.getDefinitionByName;

	/**
	 * Data from WitcherScript (m_flashValueStorage.SetFlashArray/SetFlashObject/...) into a mod's function:
	 *   Data.bind(self, "character.mymod.list", function(value:Array):void { ... });
	 * The game's menus register a method of their own (GameEvent.REGISTER with [this.method]); a plain function from
	 * a mod's static code is not what the game's binding expects. bind registers a method of a small object instead,
	 * which calls the function, and keeps that object as long as the menu lives. Errors of the function are reported
	 * (uixl.Log) and do not reach the game.
	 *
	 * menu: the object to register on, usually the hooked menu or one of its components (it must reach a CoreComponent
	 * through dispatchEvent, as the game's own registrations do).
	 */
	public class Data
	{
		private var key:String;
		private var fn:Function;
		private var menu:Object;

		public function Data(menu:Object, key:String, fn:Function)
		{
			this.menu = menu;
			this.key = key;
			this.fn = fn;
		}

		public static function bind(menu:Object, key:String, fn:Function):void
		{
			var d:Data = new Data(menu, key, fn);
			var s:Object = State.of(menu);
			if (s["uixl$data"] == null) s["uixl$data"] = [];
			s["uixl$data"].push(d);
			var ge:Class = getDefinitionByName("red.core.events.GameEvent") as Class;
			menu.dispatchEvent(new ge(ge.REGISTER, key, [d.receive]));
		}

		/**
		 * The other way: an event of the menu's WitcherScript class (event OnMyModSave(name : string) in the class of the
		 * menu, e.g. CR4MapMenu), called as the game's menus call theirs (GameEvent.CALL):
		 *   Data.call(self, "OnMyModSave", "slot 1");
		 * false when the event could not be sent (the error is reported); whether the script has the event is not known
		 * here: a missing one is ignored by the game.
		 */
		public static function call(menu:Object, event:String, ... args):Boolean
		{
			try
			{
				var ge:Class = getDefinitionByName("red.core.events.GameEvent") as Class;
				menu.dispatchEvent(args.length ? new ge(ge.CALL, event, args) : new ge(ge.CALL, event));
				return true;
			}
			catch (e:*)
			{
				Log.report("call " + event + ": " + String(e), menu);
			}
			return false;
		}

		public function receive(value:* = undefined):void
		{
			try
			{
				fn(value);
			}
			catch (e:*)
			{
				Log.report("data " + key + ": the function failed: " + String(e), menu);
			}
		}
	}
}
