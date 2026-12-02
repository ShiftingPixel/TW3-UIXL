package ggame
{
	import flash.display.MovieClip;

	/** A game symbol with a frame script (phase 16): frame2 is a plain method that the timeline calls. */
	public class GameClip extends MovieClip
	{
		public var seen:String = "";

		public function GameClip()
		{
			addFrameScript(1, frame2);
			stop();
		}

		public function frame2():*
		{
			seen += "frame2";
		}
	}
}
