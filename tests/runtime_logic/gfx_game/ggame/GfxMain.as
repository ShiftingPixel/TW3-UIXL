package ggame
{
	import flash.display.Sprite;
	import flash.system.fscommand;

	/**
	 * The graphics test (plan phase 14): UIXL put a mod's symbols into this SWF (uixl-cli patch). show() is hooked
	 * (!after); the mod's function runs the cases and traces "UIXLTEST ok|FAIL <case> | <details>". Then "UIXLTEST END".
	 */
	public class GfxMain extends Sprite
	{
		public function GfxMain()
		{
			show();
			trace("UIXLTEST END");
			fscommand("quit");
		}

		public function show():void
		{
		}
	}
}
