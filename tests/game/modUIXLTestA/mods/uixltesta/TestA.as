package mods.uixltesta
{
	import flash.display.DisplayObjectContainer;
	import flash.utils.getQualifiedClassName;

	import uixl.State;

	/**
	 * Hooks of modUIXLTestA (first in the load order). Expected results are in each line; the game test sheet
	 * (tests/game/README.md) lists them.
	 */
	public class TestA
	{
		public static var order:Array = [];
		private static var finds:int = 0;
		private static var found:int = 0;
		private static var modules:Array = [];

		// Hud.configUI !after
		public static function afterHudConfig(self:Object):void
		{
			Box.create(self as DisplayObjectContainer);
			Box.set("1", "after on an override method with super: OK (" + getQualifiedClassName(self) + ")");
			State.of(self).uixltesta = "kept";
			Box.set("7", "State.of: " + (State.of(self).uixltesta == "kept" ? "OK" : "FAILED"));
		}

		// HudModuleManager.FindModuleByName !wrap (outer: A comes first in the load order)
		public static function wrapFind(self:Object, original:Function, name:String):*
		{
			order.length = 0;
			order.push("A");
			var r:* = original(name);
			order.push("A done");
			finds++;
			if (r != null) found++;
			Box.set("3", "wrap chain A(B(original)): " + order.join(" > ") + " | " + finds + " calls, " + found
				+ " found, return value " + (r == null ? "null" : "passed"));
			return r;
		}

		// HudModuleBase.configUI !after (only the copy in hud.redswf is hooked: S4)
		public static function afterModuleConfig(self:Object):void
		{
			var n:String = getQualifiedClassName(self);
			modules.push(n.substr(n.lastIndexOf(":") + 1));
			Box.set("6", "S4: hook in hud.redswf ran for " + modules.length + " modules: "
				+ modules.slice(0, 5).join(", ") + (modules.length > 5 ? " ..." : ""));
		}
	}
}
