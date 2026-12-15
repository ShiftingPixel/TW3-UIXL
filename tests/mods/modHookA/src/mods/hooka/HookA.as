package mods.hooka
{
	import uixl.Access;
	import uixl.State;

	/** Code for the automatic tests: one function for each kind of hook. It only counts; the tests check the files. */
	public class HookA
	{
		public static var order:Array = [];

		// !after on a method without arguments
		public static function afterHudConfig(self:Object):void
		{
			order.push("A");
			State.of(self).hooka = order.length;
		}

		// !wrap on a method with an argument and a return value
		public static function wrapFind(self:Object, original:Function, name:String):*
		{
			var r:* = original(name);
			if (r != null) order.push(name);
			return r;
		}

		// !after on a class that several files define
		public static function afterModuleConfig(self:Object):void
		{
			order.push(String(self));
		}

		// !after with uixl.Access, errors caught
		public static function afterFind(self:Object, name:String):void
		{
			try
			{
				for (var k:* in Access.get(self, "entriesDic")) order.push(k);
			}
			catch (e:*)
			{
				order.push("error: " + e);
			}
		}

		// !add
		public static function ping(self:Object, text:String):String
		{
			return "pong " + text;
		}
	}
}
