package scaleform.clik.events
{
	import flash.events.Event;

	/** Stand-in for CLIK's InputEvent (uixl.Input finds it by name) */
	public class InputEvent extends Event
	{
		public static const INPUT:String = "input";

		public var details:Object;
		public var handled:Boolean;

		public function InputEvent(type:String, details:Object)
		{
			super(type, true, true);
			this.details = details;
		}
	}
}
