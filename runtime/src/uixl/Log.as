package uixl
{
	import flash.utils.getDefinitionByName;

	/**
	 * UIXL's messages. trace output reaches no log in the game (plan S8), so each message also goes to WitcherScript
	 * as the GameEvent "OnUixlLog" (text), dispatched by the object the hook ran on; UIXL's WitcherScript part writes
	 * it to the log (phase 17). The last LIMIT messages stay in Log.lines.
	 */
	public class Log
	{
		public static const LIMIT:int = 200;
		public static const EVENT:String = "OnUixlLog";

		public static var lines:Array = [];

		public static function report(text:String, from:Object = null):void
		{
			lines.push(text);
			if (lines.length > LIMIT) lines.shift();
			trace("GFX [UIXL] " + text);
			send(from, text);
		}

		internal static function hookError(self:Object, h:Object, e:*, originalRuns:Boolean):void
		{
			var kinds:Object = {b: "before", w: "wrap", r: "replace", a: "after"};
			report(h.mod + ": " + kinds[h.kind] + " hook " + h.path + " on " + h.target + " failed: " + String(e)
				+ (originalRuns ? "; the original runs" : ""), self);
		}

		// the last sender that was on the display list: lines from objects that are not (a FiniteStateMachine, a class,
		// a Gwent card) go through it, since only an event on the display list reaches WitcherScript
		private static var anchor:Object;

		private static function sender(from:Object):Object
		{
			if (from != null && ("stage" in from))
			{
				var st:Object = from.stage;
				if (st != null && from === st) return st.numChildren > 0 ? st.getChildAt(0) : anchor;   // the movie, not the stage
				if (st != null)
				{
					anchor = from;
					return from;
				}
			}
			if (anchor != null && anchor.stage != null) return anchor;
			return from;
		}

		private static function send(from:Object, text:String):void
		{
			from = sender(from);
			if (from == null || !("dispatchEvent" in from)) return;
			try
			{
				var ge:Class = getDefinitionByName("red.core.events.GameEvent") as Class;
				from.dispatchEvent(new ge("callGameEvent", EVENT, [text]));
			}
			catch (e:*)
			{
			}
		}
	}
}
