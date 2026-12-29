package rgame
{
	/** Stands in for a game class with a hook (wrap on work), an !add method (ping, boom) and private members. */
	public class Target extends Base
	{
		private var secret:String = "s1";

		public function Target()
		{
			super();
		}

		override protected function refresh(x:int):int
		{
			trail += "t" + x;
			return super.refresh(x + 1) * 10;
		}

		override protected function show(x:int, ... more):String
		{
			return "t" + super.show(x + 1, more);
		}

		override public function get rank():int
		{
			return super.rank + 10;
		}

		override public function set rank(v:int):void
		{
			trail += "t" + v;
			super.rank = v + 1;
		}

		public static function named(x:int):String
		{
			return "t" + Base.named(x);
		}

		private function priv(x:int):int
		{
			return x * 2;
		}

		public function work(x:int):int
		{
			return x;
		}
	}
}
