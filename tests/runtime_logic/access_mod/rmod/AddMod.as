package rmod
{
	/** The mod of the access test: an !add function, a failing one and a wrap. */
	public class AddMod
	{
		public static function ping(self:Object, a:int, b:int):String
		{
			return "ping " + self.name + " " + a + "," + b;
		}

		public static function boom(self:Object):String
		{
			throw new Error("boom in !add");
		}

		public static function wrapWork(self:Object, original:Function, x:int):int
		{
			return original(x) + 100;
		}

		// getter, setter, static method, constructor
		public static function wrapLevel(self:Object, original:Function):int
		{
			return original() + 10;
		}

		public static function beforeSetLevel(self:Object, v:int):void
		{
			self.path += "set" + v;
		}

		public static function wrapTwice(self:Object, original:Function, x:int):int
		{
			return original(x) + 1;
		}

		public static function afterKinds(self:Object, mode:int, label:String = null):void
		{
			self.path += "+after(" + mode + "," + label + ")";
		}

		// !override, places inside a method
		public static function wrapGreet(self:Object, original:Function, x:int, tail:String = "."):String
		{
			return original(x, tail) + "!";
		}

		// a method and its override in a derived class: the same functions on both
		public static function beforeRefresh(self:Object, x:int):void
		{
			self.trail += "<" + x;
		}

		public static function afterRefresh(self:Object, x:int):void
		{
			self.trail += ">" + x;
		}

		public static function wrapShow(self:Object, original:Function, x:int, ... more):String
		{
			return "[" + original.apply(null, [x].concat(more)) + "]";
		}

		public static function wrapRank(self:Object, original:Function):int
		{
			return original() + 100;
		}

		public static function wrapNamed(self:Object, original:Function, x:int):String
		{
			return "[" + original(x) + "]";
		}

		public static function wrapInner(self:Object, original:Function, x:int):int
		{
			return original(x) * 10;
		}

		public static function wrapHelper(self:Object, target:Object, original:Function, x:int):int
		{
			return original(x) + 1000;
		}

		public static function beforeNote(self:Object, target:Object, s:String):void
		{
			self.path += "<" + (self === target) + ">";
		}

		public static function filterBonus(self:Object, target:Object, value:int):int
		{
			return value * 2;
		}

		public static function filterLevel(self:Object, target:Object, value:int):int
		{
			return value + 100;
		}
	}
}
