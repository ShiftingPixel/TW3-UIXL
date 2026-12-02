package uixl
{
	import flash.utils.getDefinitionByName;
	import flash.utils.getQualifiedClassName;
	import flash.utils.getQualifiedSuperclassName;

	/**
	 * Members of the game's objects that AS3 does not let a mod reach (private, protected, internal):
	 *   Access.get(self, "entriesDic"), Access.set(self, "_visible", true), Access.call(self, "updateLayout", 1, 2)
	 * Public members need no Access (self.name works). No Proxy: Scaleform does not support it (plan S9).
	 *
	 * UIXL adds accessors uixl$get$<class> and uixl$set$<class> to every class a mod hooks, to their base classes in
	 * the same file, and to the classes under access: in the YAML. Access tries them from the object's own class up
	 * to its bases; the first that has the member answers. A member whose value is undefined counts as missing
	 * (Scaleform reads a member it cannot reach as undefined instead of throwing).
	 */
	public class Access
	{
		public static function get(self:Object, name:String):*
		{
			var v:* = find(self, name);
			if (v === undefined) throw missing(self, name);
			return v;
		}

		public static function set(self:Object, name:String, value:*):void
		{
			// the class whose accessor sees the member (its value is not undefined) gets the write; else the first
			// accessor that takes it without an error
			var list:Array = accessors(self);
			var i:int;
			for (i = 0; i < list.length; i++)
			{
				var v:* = undefined;
				try
				{
					v = self["uixl$get$" + list[i]](name);
				}
				catch (e:*)
				{
				}
				if (v !== undefined)
				{
					self["uixl$set$" + list[i]](name, value);
					return;
				}
			}
			var first:* = null;
			for (i = 0; i < list.length; i++)
			{
				try
				{
					self["uixl$set$" + list[i]](name, value);
					if (value === undefined || self["uixl$get$" + list[i]](name) !== undefined) return;
				}
				catch (e2:*)
				{
					if (first == null) first = e2;
				}
			}
			throw first != null ? first : missing(self, name);
		}

		public static function call(self:Object, name:String, ... args):*
		{
			var f:Function = find(self, name) as Function;
			if (f == null) throw new TypeError("uixl.Access: " + name + " of " + getQualifiedClassName(self) + " is no method");
			return f.apply(null, args);
		}

		// The member through the accessors, own class first. A member the accessor's namespaces do not reach throws
		// in Flash but reads as undefined in Scaleform (game test T2): both mean "try the base class".
		private static function find(self:Object, name:String):*
		{
			var list:Array = accessors(self);
			if (list.length == 0) throw new ReferenceError("uixl.Access: " + getQualifiedClassName(self) +
				" has no accessors (hook the class or name it under access: in the YAML)");
			for (var i:int = 0; i < list.length; i++)
			{
				try
				{
					var v:* = self["uixl$get$" + list[i]](name);
					if (v !== undefined) return v;
				}
				catch (e:*)
				{
				}
			}
			return undefined;
		}

		// the keys of the object's classes that have accessors, own class first
		private static function accessors(self:Object):Array
		{
			var out:Array = [];
			var cls:String = getQualifiedClassName(self);
			while (cls != null && cls != "Object")
			{
				var k:String = key(cls);
				if (("uixl$get$" + k) in self) out.push(k);
				try
				{
					cls = getQualifiedSuperclassName(getDefinitionByName(cls));
				}
				catch (e:*)
				{
					cls = null;
				}
			}
			return out;
		}

		private static function missing(self:Object, name:String):ReferenceError
		{
			return new ReferenceError("uixl.Access: " + getQualifiedClassName(self) + " has no member " + name +
				" (or its value is undefined)");
		}

		// "red.game.witcher3.hud::Hud" -> "red_game_witcher3_hud_Hud" (as UIXL names the accessors)
		private static function key(cls:String):String
		{
			return cls.split("::").join(".").split(".").join("_");
		}
	}
}
