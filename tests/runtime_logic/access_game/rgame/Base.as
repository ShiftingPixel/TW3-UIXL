package rgame
{
	import flash.display.Sprite;

	/** Stands in for a game class: members a mod cannot reach without uixl.Access. */
	public class Base extends Sprite
	{
		private var baseSecret:String = "b1";
		protected var guarded:int = 7;

		// overridden by Target, which calls super; both are hooked
		public var trail:String = "";

		protected function refresh(x:int):int
		{
			trail += "b" + x;
			return x + 1;
		}

		// inherited by Target, hooked here and there (!override)
		public function step(x:int):int
		{
			return x + 1;
		}

		protected function show(x:int, ... more):String
		{
			return "b" + x + more.length;
		}

		public function get rank():int
		{
			return 1;
		}

		public function set rank(v:int):void
		{
			trail += "b" + v;
		}

		public static function named(x:int):String
		{
			return "b" + x;
		}

		public function Base()
		{
			super();
		}

		// inherited by Target, which does not define them (!override)
		public function greet(x:int, tail:String = "."):String
		{
			return "base" + x + tail;
		}

		protected function inner(x:int):int
		{
			return x + 1;
		}

		public function useRefresh(x:int):int
		{
			return refresh(x);
		}

		public function useShow(x:int):String
		{
			return show(x, 1, 2);
		}

		public function useInner(x:int):int
		{
			return inner(x);
		}
	}
}
