package mods.uixlt2a
{
	import flash.display.DisplayObjectContainer;
	import flash.utils.getDefinitionByName;

	import uixl.Access;

	/** Game test T2, mod A: hooks from YAML built by UIXL.dll, !add called from WitcherScript, uixl.Access. */
	public class T2A
	{
		private static var accessDone:Boolean = false;
		public static var order:Array = [];   // the after hooks of Hud.configUI as they ran (T2B adds "B")

		// Hud.configUI !after
		public static function afterHudConfig(self:Object):void
		{
			order.push("A");
			Box.create(self as DisplayObjectContainer);
			Box.set("1", "hooks from YAML, built by UIXL.dll at game start: OK");
			Box.set("3", "after hooks of Hud.configUI ran in the order: " + order.join(", ") + " (expected: the chain order of uixl_report.txt)");
			var base:String;
			try
			{
				var f:* = Access.get(self, "registerHud");
				base = f is Function ? "OK (a function)" : "FAILED (" + f + ")";
			}
			catch (err:*)
			{
				base = "FAILED: " + err;
			}
			Box.set("5", "uixl.Access, private method of the base class CoreHud: " + base);
			Box.set("2", "!add from WitcherScript: waiting (expected: 'hello from WitcherScript')");
			// WitcherScript (uixl_t2.ws) answers this event by calling Hud.uixlT2Ping
			try
			{
				var ge:Class = getDefinitionByName("red.core.events.GameEvent") as Class;
				self.dispatchEvent(new ge("callGameEvent", "OnUixlT2Ready", ["ready"]));
			}
			catch (e:*)
			{
				Box.set("2", "!add from WitcherScript: GameEvent failed: " + e);
			}
		}

		// Hud.uixlT2Ping !add: called from WitcherScript
		public static function ping(self:Object, text:String):String
		{
			Box.set("2", "!add from WitcherScript: OK, got '" + text + "'");
			return "pong";
		}

		// HudModuleManager.FindModuleByName !after: uixl.Access on the game's private and protected members
		public static function afterFind(self:Object, name:String):void
		{
			if (accessDone) return;
			accessDone = true;
			var out:Array = [];
			try
			{
				var dic:Object = Access.get(self, "entriesDic");
				var n:int = 0;
				for (var k:* in dic) n++;
				out.push("get private entriesDic: " + n + " keys");
				Access.set(self, "entriesDic", dic);
				out.push("set private: " + (Access.get(self, "entriesDic") === dic ? "OK" : "FAILED"));
				var e:* = self.entries[0];
				out.push("call protected sortModulesByDepth: " + Access.call(self, "sortModulesByDepth", e, e));
			}
			catch (err:*)
			{
				out.push("FAILED: " + err);
			}
			try
			{
				Access.get(self, "noSuchMember");
				out.push("missing member: no error (FAILED)");
			}
			catch (err2:*)
			{
				out.push("missing member throws: OK");
			}
			Box.set("4", "uixl.Access: " + out.join("; ") + " (expected: N > 0 keys, OK, 0, OK)");
		}
	}
}
