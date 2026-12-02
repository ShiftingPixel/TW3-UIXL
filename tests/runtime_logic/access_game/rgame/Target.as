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
