package uixl
{
	import flash.utils.getDefinitionByName;
	import flash.utils.getQualifiedClassName;
	import flash.utils.getQualifiedSuperclassName;

	/**
	 * Members of the game's objects that AS3 does not let a mod reach (private, protected, internal):
	 *   Access.get(self, "entriesDic"), Access.set(self, "_visible", true), Access.call(self, "updateLayout", 1, 2)
	 * Public members need no Access (self.name works). No Proxy: Scaleform does not support it.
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
			var list:Array = accessors(self);   // getter, setter, getter, setter ...
			var i:int;
			for (i = 0; i < list.length; i += 2)
			{
				var v:* = undefined;
				try
				{
					v = self[list[i]](name);
				}
				catch (e:*)
				{
				}
				if (v !== undefined)
				{
					self[list[i + 1]](name, value);
					return;
				}
			}
			var first:* = null;
			for (i = 0; i < list.length; i += 2)
			{
				try
				{
					self[list[i + 1]](name, value);
					if (value === undefined || self[list[i]](name) !== undefined) return;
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
		// in Flash but reads as undefined in Scaleform: both mean "try the base class".
		private static function find(self:Object, name:String):*
		{
			var list:Array = accessors(self);
			if (list.length == 0) throw new ReferenceError("uixl.Access: " + getQualifiedClassName(self) +
				" has no accessors (hook the class or name it under access: in the YAML)");
			for (var i:int = 0; i < list.length; i += 2)
			{
				try
				{
					var v:* = self[list[i]](name);
					if (v !== undefined) return v;
				}
				catch (e:*)
				{
				}
			}
			return undefined;
		}

		// class name -> the names of its accessors: they are the same for every object of a class, and walking up the
		// base classes costs far more than the access itself
		private static var known:Object = {};

		// the names of the accessors of the object's classes, own class first: getter, setter, getter, setter ...
		private static function accessors(self:Object):Array
		{
			var own:String = getQualifiedClassName(self);
			var out:Array = known[own];
			if (out != null) return out;
			out = [];
			var cls:String = own;
			while (cls != null && cls != "Object")
			{
				var k:String = key(cls);
				if (("uixl$get$" + k) in self) out.push("uixl$get$" + k, "uixl$set$" + k);
				try
				{
					cls = getQualifiedSuperclassName(getDefinitionByName(cls));
				}
				catch (e:*)
				{
					cls = null;
				}
			}
			if (out.length > 0) known[own] = out;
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
