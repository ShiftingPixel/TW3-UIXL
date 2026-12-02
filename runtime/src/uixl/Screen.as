package uixl
{
	import flash.display.DisplayObject;
	import flash.events.Event;
	import flash.geom.Point;
	import flash.geom.Rectangle;

	/**
	 * The visible screen in an object's coordinates. The game draws its menus in a 16:9 area; on other aspect ratios
	 * part of the screen lies outside it (left and right on 21:9 and 32:9), and mods such as Ultrawide Menus move the
	 * game's panels out there. A mod that wants to use or avoid that area reads it here instead of assuming 1920 x 1080:
	 *
	 *   var r:Rectangle = Screen.bounds(menu);     // the whole screen, in menu's units
	 *   Screen.onResize(menu, layout);             // layout(menu) again when the window changes
	 */
	public class Screen
	{
		/** the stage's area in d's coordinates; null while d is not on the stage */
		public static function bounds(d:DisplayObject):Rectangle
		{
			if (!d || !d.stage) return null;
			var a:Point = d.globalToLocal(new Point(0, 0));
			var b:Point = d.globalToLocal(new Point(d.stage.stageWidth, d.stage.stageHeight));
			return new Rectangle(Math.min(a.x, b.x), Math.min(a.y, b.y), Math.abs(b.x - a.x), Math.abs(b.y - a.y));
		}

		/** screen width / height */
		public static function aspect(d:DisplayObject):Number
		{
			if (!d || !d.stage || d.stage.stageHeight <= 0) return 16 / 9;
			return d.stage.stageWidth / d.stage.stageHeight;
		}

		/**
		 * fn(d) when the stage changes size, as long as d is on the stage; once at once if it is. Returns a function
		 * that stops it. Errors of fn are reported (uixl.Log).
		 */
		public static function onResize(d:DisplayObject, fn:Function):Function
		{
			var stage:Object = null;
			var call:Function = function(e:Event = null):void {
				try { fn(d); } catch (err:*) { Log.report("Screen.onResize: the function failed: " + String(err), d); }
			};
			var attach:Function = function(e:Event = null):void {
				if (stage || !d.stage) return;
				stage = d.stage;
				stage.addEventListener(Event.RESIZE, call, false, 0, false);
				call();
			};
			var detach:Function = function(e:Event = null):void {
				if (stage) stage.removeEventListener(Event.RESIZE, call);
				stage = null;
			};
			d.addEventListener(Event.ADDED_TO_STAGE, attach, false, 0, false);
			d.addEventListener(Event.REMOVED_FROM_STAGE, detach, false, 0, false);
			attach();
			return function():void {
				detach();
				d.removeEventListener(Event.ADDED_TO_STAGE, attach);
				d.removeEventListener(Event.REMOVED_FROM_STAGE, detach);
			};
		}
	}
}
