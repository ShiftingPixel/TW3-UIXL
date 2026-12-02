package rgame
{
	/**
	 * Phase 16: a getter, a setter, a static method and a constructor with branches, a switch, a try/catch and two
	 * returns, so UIXL's code before each returnvoid moves branch offsets and the exception table.
	 */
	public class Kinds
	{
		public static var made:Array = [];
		private var _level:int = 1;
		public var path:String = "";

		public function Kinds(mode:int, label:String = "x")
		{
			try
			{
				if (mode < 0) throw new Error("negative");
			}
			catch (e:Error)
			{
				path = "caught";
				return;
			}
			switch (mode)
			{
				case 0: path = "zero"; break;
				case 1: path = "one"; break;
				case 2: path = "two"; break;
				default: path = "many";
			}
			for (var i:int = 0; i < mode && i < 3; i++) path += ".";
			if (mode == 7) return;
			path += "|" + label;
		}

		public function get level():int
		{
			return _level;
		}

		public function set level(v:int):void
		{
			_level = v;
		}

		public static function twice(x:int):int
		{
			return x * 2;
		}

		// phase 16b: places inside a method
		public var bonus:int = 5;

		private function helper(x:int):int
		{
			return x * 2;
		}

		private function note(s:String):void
		{
			path += s;
		}

		public function sum(a:int):int
		{
			var s:int = helper(a) + helper(a + 1);
			note("n");
			if (a > 100)
			{
				s = 0;
			}
			return s + this.bonus + 30;
		}

		public function label():String
		{
			return a > 0 ? "yes" : "no";
		}

		private function get a():int
		{
			return 1;
		}
	}
}
