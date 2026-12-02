package scaleform.clik.managers
{
	import flash.display.Stage;
	import flash.events.EventDispatcher;

	/** Stand-in for CLIK's InputDelegate (uixl.Input.capture listens on it); the test dispatches its InputEvents */
	public class InputDelegate extends EventDispatcher
	{
		private static var instance:InputDelegate;
		public var stage:Stage;

		public static function getInstance():InputDelegate
		{
			if (!instance) instance = new InputDelegate();
			return instance;
		}
	}
}
