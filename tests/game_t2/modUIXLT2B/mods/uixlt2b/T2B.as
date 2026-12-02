package mods.uixlt2b
{
	import flash.utils.getDefinitionByName;

	/** Game test T2, mod B: a second mod from YAML ($requires modUIXLT2A); its after hook runs in the chain order. */
	public class T2B
	{
		// Hud.configUI !after
		public static function afterHudConfig(self:Object):void
		{
			var t2a:Object = getDefinitionByName("mods.uixlt2a.T2A");
			t2a.order.push("B");
			var box:Object = getDefinitionByName("mods.uixlt2a.Box");
			box.set("3", "after hooks of Hud.configUI ran in the order: " + t2a.order.join(", ") + " (expected: the chain order of uixl_report.txt)");
		}
	}
}
