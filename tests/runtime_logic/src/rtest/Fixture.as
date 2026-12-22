package rtest
{
	import flash.display.DisplayObjectContainer;
	import flash.display.Sprite;
	import flash.display.Stage;
	import flash.events.Event;
	import flash.text.TextField;
	import flash.utils.getTimer;
	import red.core.events.GameEvent;
	import scaleform.clik.constants.InputValue;
	import scaleform.clik.events.InputEvent;
	import scaleform.clik.managers.InputDelegate;

	/** What the tests share: the result of a case, things to place, frames and keys sent by hand */
	public class Fixture
	{

		public static function check(name:String, ok:Boolean, details:String = ""):void
		{
			trace("UIXLTEST " + (ok ? "ok " : "FAIL ") + name + " | " + details);
		}

		/** a sprite with a filled rectangle, in parent unless that is null */
		public static function box(parent:DisplayObjectContainer, w:Number, h:Number, left:Number = 0, top:Number = 0):Sprite
		{
			var s:Sprite = new Sprite();
			s.graphics.beginFill(0);
			s.graphics.drawRect(left, top, w, h);
			s.graphics.endFill();
			if (parent) parent.addChild(s);
			return s;
		}

		public static function field(parent:DisplayObjectContainer, text:String, width:Number):TextField
		{
			var f:TextField = new TextField();
			f.width = width;
			f.height = 20;
			f.text = text;
			parent.addChild(f);
			return f;
		}

		/** the next frame, at least ms milliseconds from now: for listeners on the stage and on the menu (its first child) */
		public static function frame(stage:Stage, ms:int = 0):void
		{
			var from:int = getTimer();
			while (getTimer() - from < ms) {}
			stage.dispatchEvent(new Event(Event.ENTER_FRAME));
			stage.getChildAt(0).dispatchEvent(new Event(Event.ENTER_FRAME));
		}

		/** a key or button as the game's delegate gets it */
		public static function send(nav:String, code:int, value:String):void
		{
			InputDelegate.getInstance().dispatchEvent(new InputEvent(InputEvent.INPUT,
				{type: "key", navEquivalent: nav, code: code, value: value, fromJoystick: false}));
		}

		public static function tap(nav:String, code:int):void
		{
			send(nav, code, InputValue.KEY_DOWN);
			send(nav, code, InputValue.KEY_UP);
		}

		/** adds "code value" to into for every key that reaches the game; returns the end of it */
		public static function gameKeys(into:Array):Function
		{
			var fn:Function = function(e:InputEvent):void { into.push(e.details.code + " " + e.details.value); };
			InputDelegate.getInstance().addEventListener(InputEvent.INPUT, fn, false, 0, false);
			return function():void { InputDelegate.getInstance().removeEventListener(InputEvent.INPUT, fn); };
		}

		/** fn(event, arguments) for every call of the menu's script; returns the end of it */
		public static function scriptCalls(stage:Stage, fn:Function):Function
		{
			var on:Function = function(e:GameEvent):void { fn(e.eventName, e.eventArgs); };
			stage.addEventListener(GameEvent.CALL, on, false, 0, false);
			return function():void { stage.removeEventListener(GameEvent.CALL, on); };
		}
	}
}
