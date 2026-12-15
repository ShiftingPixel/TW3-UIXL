package uixl
{
	import flash.display.DisplayObject;
	import flash.events.Event;

	/**
	 * One listener per frame for everything that watches something (Pixel.keep, Place.follow), instead of one each:
	 *
	 *   var stop:Function = Ticker.on(d, function(first:Boolean):void { ... });
	 *
	 * fn runs at once when d is on the stage or gets there (first is true), then on every frame while d is on the stage.
	 * Returns a function that ends it. Errors of fn are reported (uixl.Log). For work on every frame fn has to be cheap.
	 */
	public class Ticker
	{
		/** counts the frames on which something is watched */
		public static var frame:int = 0;

		private static var items:Array = [];    // the ones on the stage
		private static var stage:Object;        // the stage whose frames call tick

		public static function on(d:DisplayObject, fn:Function):Function
		{
			var item:Object = {d: d, fn: fn};
			var start:Function = function(e:Event = null):void {
				if (!d.stage || items.indexOf(item) >= 0) return;
				items.push(item);
				if (stage != d.stage)
				{
					if (stage) stage.removeEventListener(Event.ENTER_FRAME, tick);
					stage = d.stage;
					stage.addEventListener(Event.ENTER_FRAME, tick, false, 0, false);
				}
				run(item, true);
			};
			var end:Function = function(e:Event = null):void {
				var i:int = items.indexOf(item);
				if (i >= 0) items.splice(i, 1);
				if (items.length > 0 || !stage) return;
				stage.removeEventListener(Event.ENTER_FRAME, tick);
				stage = null;
			};
			d.addEventListener(Event.ADDED_TO_STAGE, start, false, 0, false);
			d.addEventListener(Event.REMOVED_FROM_STAGE, end, false, 0, false);
			start();
			return function():void {
				end();
				d.removeEventListener(Event.ADDED_TO_STAGE, start);
				d.removeEventListener(Event.REMOVED_FROM_STAGE, end);
			};
		}

		private static function tick(e:Event):void
		{
			frame++;
			// backwards: an item may end itself or others
			for (var i:int = items.length - 1; i >= 0; i--) if (i < items.length) run(items[i], false);
		}

		private static function run(item:Object, first:Boolean):void
		{
			try { item.fn(first); }
			catch (e:*) { Log.repeated("Ticker: the function failed: " + String(e), item.d); }
		}
	}
}
