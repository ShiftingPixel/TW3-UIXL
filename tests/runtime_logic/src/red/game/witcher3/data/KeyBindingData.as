package red.game.witcher3.data
{
	/** Stand-in for the game's class: one button hint */
	public class KeyBindingData
	{
		public var actionId:uint;
		public var gamepad_navEquivalent:String = "";
		public var keyboard_keyCode:int;
		public var label:String;
		public var holdDuration:Number;
		public var hasHoldPrefix:Boolean;
	}
}
