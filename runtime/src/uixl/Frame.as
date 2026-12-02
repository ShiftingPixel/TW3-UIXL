package uixl
{
	import flash.display.DisplayObject;
	import flash.events.Event;

	/**
	 * Work on the next frames, for what the game does one frame later (a list that selects on its next draw, a
	 * selection that moves after the input event):
	 *
	 *   Frame.next(menu, function():void { ... });                    // once, on the next frame
	 *   Frame.repeat(menu, 3, function(n:int):Boolean { ... });       // on each of the next 3 frames; true stops
	 *
	 * Both return a function that cancels. Errors of fn are reported (uixl.Log).
	 */
	public class Frame
	{
		public static function next(d:DisplayObject, fn:Function):Function
		{
			return repeat(d, 1, function(n:int):Boolean { fn(); return true; });
		}

		public static function repeat(d:DisplayObject, frames:int, fn:Function):Function
		{
			var n:int = 0;
			var f:Function = null;
			var stop:Function = function():void { if (d) d.removeEventListener(Event.ENTER_FRAME, f); };
			f = function(e:Event):void {
				var done:Boolean = true;
				try { done = fn(n) == true; } catch (err:*) { Log.report("Frame: the function failed: " + String(err), d); }
				n++;
				if (done || n >= frames) stop();
			};
			if (!d || frames <= 0) return function():void {};
			d.addEventListener(Event.ENTER_FRAME, f, false, 0, false);
			return stop;
		}
	}
}
