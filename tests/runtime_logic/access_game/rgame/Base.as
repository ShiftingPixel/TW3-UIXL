package rgame
{
	import flash.display.Sprite;

	/** Stands in for a game class: members a mod cannot reach without uixl.Access. */
	public class Base extends Sprite
	{
		private var baseSecret:String = "b1";
		protected var guarded:int = 7;

		public function Base()
		{
			super();
		}

		// phase 16b: inherited by Target, which does not define them (!override)
		public function greet(x:int, tail:String = "."):String
		{
			return "base" + x + tail;
		}

		protected function inner(x:int):int
		{
			return x + 1;
		}

		public function useInner(x:int):int
		{
			return inner(x);
		}
	}
}
