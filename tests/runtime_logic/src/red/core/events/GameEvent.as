package red.core.events
{
	import flash.events.Event;

	/** Stand-in for the game's GameEvent (uixl.Data and uixl.Log find it by name) */
	public class GameEvent extends Event
	{
		public static const REGISTER:String = "registerDataBinding";
		public static const CALL:String = "callGameEvent";

		public var eventName:String;
		public var eventArgs:Array;

		public function GameEvent(type:String, name:String = "", args:Array = null)
		{
			super(type, true, true);
			eventName = name;
			eventArgs = args ? args : [];
		}
	}
}
