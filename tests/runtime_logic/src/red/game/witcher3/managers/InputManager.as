package red.game.witcher3.managers
{
	import flash.events.EventDispatcher;

	/** Stand-in for the game's InputManager, which repeats held keys until reset() or their release */
	public class InputManager extends EventDispatcher
	{
		public static var resets:int = 0;
		public static var pad:Boolean = false;
		private static var instance:InputManager;

		public static function getInstance():InputManager
		{
			if (!instance) instance = new InputManager();
			return instance;
		}

		public function isGamepad():Boolean { return pad; }

		public function setControllerType(gamepad:Boolean):void { pad = gamepad; }

		public function reset():void { resets++; }
	}
}
