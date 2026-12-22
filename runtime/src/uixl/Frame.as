package uixl
{
	import flash.display.DisplayObject;
	import flash.events.Event;
	import flash.utils.getTimer;

	/**
	 * Work on the next frames, for what the game does one frame later (a list that selects on its next draw, a
	 * selection that moves after the input event):
	 *
	 *   Frame.next(menu, function():void { ... });                    // once, on the next frame
	 *   Frame.repeat(menu, 3, function(n:int):Boolean { ... });       // on each of the next 3 frames; true stops
	 *
	 * and work by time, the same at every frame rate:
	 *
	 *   Frame.after(menu, 500, function():void { ... });              // once, half a second later
	 *   Frame.until(menu, 500, function(ms:int):Boolean { ... });     // on every frame for half a second; true stops
	 *
	 * and a task that is too long for one frame, split over several:
	 *
	 *   Frame.work(menu, function(count:int):int { return addItems(count); });
	 *
	 * All return a function that cancels. Errors of fn are reported (uixl.Log) and end it.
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

		/** fn once, on the first frame after ms milliseconds; not when d is off the stage then (a closed menu) */
		public static function after(d:DisplayObject, ms:int, fn:Function):Function
		{
			return wait(d, ms, fn, true);
		}

		/**
		 * fn on every frame until it returns true, for at most ms milliseconds. It gets the time since the call; the last
		 * call always gets exactly ms, so a fade by t / ms ends at 1. It also ends when d leaves the stage.
		 */
		public static function until(d:DisplayObject, ms:int, fn:Function):Function
		{
			return wait(d, ms, fn, false);
		}

		/**
		 * Splits a long task over several frames: fn(count) does up to count items and returns how many it did; 0 ends it.
		 * perSecond: items per second; most: the limit per frame, so slow frames are not made slower; pause: milliseconds
		 * before the first items. fn may do more than count, the next call then comes later. It also ends when d leaves the
		 * stage. The time starts with the first frame after the call, since the frame of the call is often a long one.
		 */
		public static function work(d:DisplayObject, fn:Function, perSecond:Number = 300, most:int = 5, pause:int = 0):Function
		{
			var start:int = -1;
			var last:int = 0;
			var due:Number = 0;              // pieces; below 0 after fn did more
			if (most < 1) most = 1;
			return until(d, int.MAX_VALUE, function(ms:int):Boolean {
				if (start < 0) start = last = ms;
				if (ms - start >= pause) due = Math.min(most, due + (ms - last) * perSecond / 1000);
				last = ms;
				if (due < 1) return false;
				var done:int = fn(int(due));
				due -= done;
				return done <= 0;
			});
		}

		// ----- waiting by time -----
		// All waits of all mods in the file share one frame listener on the stage, which is there only while one waits. A
		// wait is a Frame: its fields are typed, and after costs one comparison per frame until its time has come.

		private static var waits:Array = [];
		private static var stage:Object;     // the one whose frames call tick; null: no listener

		private var d:DisplayObject;         // null: ended, the next tick drops it
		private var fn:Function;
		private var ms:int;
		private var from:int;
		private var once:Boolean;

		private static function wait(d:DisplayObject, ms:int, fn:Function, once:Boolean):Function
		{
			if (!d) return function():void {};
			var w:Frame = new Frame();
			w.d = d;
			w.fn = fn;
			w.ms = ms > 0 ? ms : 0;
			w.once = once;
			w.from = getTimer();
			if (d.stage) w.enter();
			else d.addEventListener(Event.ADDED_TO_STAGE, w.enter, false, 0, false);
			return w.cancel;
		}

		private function enter(e:Event = null):void
		{
			if (e) d.removeEventListener(Event.ADDED_TO_STAGE, enter);
			waits.push(this);
			if (stage == d.stage) return;
			if (stage) stage.removeEventListener(Event.ENTER_FRAME, tick);
			stage = d.stage;
			stage.addEventListener(Event.ENTER_FRAME, tick, false, 0, false);
		}

		private function cancel():void
		{
			if (d) d.removeEventListener(Event.ADDED_TO_STAGE, enter);
			d = null;
			fn = null;
		}

		private static function tick(e:Event):void
		{
			var now:int = getTimer();
			var n:int = waits.length;        // one that begins meanwhile has its first frame next time
			var kept:int = 0;
			var i:int = 0;
			for (; i < n; i++)
			{
				var w:Frame = waits[i];
				if (w.d && (w.once && now - w.from < w.ms || w.run(now - w.from))) waits[kept++] = w;
			}
			if (kept == n) return;
			for (n = waits.length; i < n; i++) waits[kept++] = waits[i];
			waits.length = kept;
			if (kept > 0) return;
			stage.removeEventListener(Event.ENTER_FRAME, tick);
			stage = null;
		}

		// calls fn; true: it goes on
		private function run(t:int):Boolean
		{
			var target:DisplayObject = d;
			var last:Boolean = t >= ms;
			var done:Boolean = true;
			if (!target.stage) last = true;
			else
			{
				try
				{
					if (once) fn();
					else done = fn(last ? ms : t) == true;
				}
				catch (err:*) { Log.report("Frame: the function failed: " + String(err), target); }
			}
			if (last || done) cancel();
			return d != null;                // fn may have cancelled it
		}
	}
}
