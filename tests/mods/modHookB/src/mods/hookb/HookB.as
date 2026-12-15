package mods.hookb
{
	import flash.utils.getDefinitionByName;

	/** The second mod of the automatic tests: hooks on the same methods as HookA, some of which fail. */
	public class HookB
	{
		private static function note(what:String):void
		{
			getDefinitionByName("mods.hooka.HookA").order.push(what);
		}

		// !before that fails
		public static function beforeHudConfig(self:Object):void
		{
			throw new Error("an error in a before hook");
		}

		// !after on the same method as HookA's
		public static function afterHudConfig(self:Object):void
		{
			note("B");
		}

		// !wrap inside or outside of HookA's
		public static function wrapFind(self:Object, original:Function, name:String):*
		{
			note("B");
			var r:* = original(name);
			note("B done");
			return r;
		}

		// !wrap that fails before it calls the original
		public static function wrapFindFile(self:Object, original:Function, file:String):*
		{
			throw new Error("an error before the original");
		}
	}
}
