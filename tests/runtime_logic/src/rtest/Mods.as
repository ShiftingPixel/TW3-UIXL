package rtest
{
	/** Hook functions of two pretend mods; each writes to Mods.seq what it did. */
	public class Mods
	{
		public static var seq:Array = [];

		public static function beforeA(self:Object, x:int):void { seq.push("bA" + x); }
		public static function beforeB(self:Object, x:int):void { seq.push("bB" + x); }
		public static function beforeFail(self:Object, x:int):void { seq.push("bF"); throw new Error("before boom"); }
		public static function afterA(self:Object, x:int):void { seq.push("aA" + x); }
		public static function afterB(self:Object, x:int):void { seq.push("aB" + x); }

		public static function wrapA(self:Object, orig:Function, x:int):int
		{
			seq.push("wA<");
			var r:int = orig(x);
			seq.push("wA>");
			return r + 100;
		}

		public static function wrapB(self:Object, orig:Function, x:int):int
		{
			seq.push("wB<");
			var r:int = orig(x * 2);   // changes the argument
			seq.push("wB>");
			return r + 10;
		}

		public static function wrapFailEarly(self:Object, orig:Function, x:int):int
		{
			seq.push("wFe");
			throw new Error("wrap early boom");
		}

		public static function wrapFailLate(self:Object, orig:Function, x:int):int
		{
			var r:int = orig(x);
			seq.push("wFl");
			throw new Error("wrap late boom");
		}

		public static function replaceA(self:Object, x:int):int { seq.push("rA"); return -x; }
		public static function replaceB(self:Object, x:int):int { seq.push("rB"); return -2 * x; }
		public static function replaceFail(self:Object, x:int):int { seq.push("rF"); throw new Error("replace boom"); }
		public static function selfCheck(self:Object, x:int):void { seq.push(self.name); }
	}
}
