package mods.uixltestb
{
	import flash.utils.getDefinitionByName;

	/** Hooks of modUIXLTestB (second in the load order): the inner wrap, and hooks that fail on purpose. */
	public class TestB
	{
		private static var throws:int = 0;

		private static function box(key:String, text:String):void
		{
			try
			{
				getDefinitionByName("mods.uixltesta.Box").set(key, text);
			}
			catch (e:*)
			{
			}
		}

		// Hud.configUI !before: fails on purpose. Expected: reported in the log, configUI and the after hooks run.
		public static function beforeHudConfig(self:Object):void
		{
			throw new Error("deliberate error in a before hook");
		}

		// HudModuleManager.FindModuleByName !wrap (inner)
		public static function wrapFind(self:Object, original:Function, name:String):*
		{
			var order:Array = getDefinitionByName("mods.uixltesta.TestA").order;
			order.push("B");
			var r:* = original(name);
			order.push("B done");
			return r;
		}

		// HudModuleManager.FindModuleByFilename !wrap: fails before calling the original, every time.
		// Expected: the original runs anyway, so the HUD modules load (minimap, buffs, quests on screen).
		public static function wrapFindFile(self:Object, original:Function, file:String):*
		{
			throws++;
			box("4", "wrap failing before original: " + throws + " times; HUD modules still there?");
			throw new Error("deliberate error before original");
		}

		// Hud.configUI !after: a second mod's after hook on the same method, after A's
		public static function afterHudConfig(self:Object):void
		{
			box("2", "before with an error, then two after hooks of two mods: OK (configUI went on)");
		}
	}
}
