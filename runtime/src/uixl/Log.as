package uixl
{
	import flash.utils.getDefinitionByName;

	/**
	 * UIXL's messages. trace output reaches no log in the game, so each message also goes to WitcherScript
	 * as the GameEvent "OnUixlLog" (text), dispatched by the object the hook ran on; UIXL's WitcherScript part writes
	 * it to the log. The last LIMIT messages stay in Log.lines.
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

		// An error that comes again and again, in a method that runs every frame for example: the first SAME times it is
		// reported, then at the 10th, 100th, 1000th ... time with the count. Every message is a script event and a line in
		// the log file.
		private static const SAME:int = 3;
		private static const TEXTS:int = 500;
		private static var counts:Object = {};
		private static var texts:int = 0;

		internal static function repeated(text:String, from:Object = null):void
		{
			var n:int = int(counts[text]) + 1;
			if (n == 1 && ++texts > TEXTS)   // texts that differ each time: forget the old ones
			{
				counts = {};
				texts = 1;
			}
			counts[text] = n;
			if (n > SAME)
			{
				var p:int = n;
				while (p % 10 == 0) p /= 10;
				if (p != 1) return;
				text += " (" + n + " times now)";
			}
			report(text, from);
		}

		internal static function hookError(self:Object, h:Object, e:*, originalRuns:Boolean):void
		{
			var kinds:Object = {b: "before", w: "wrap", r: "replace", a: "after"};
			repeated(h.mod + ": " + kinds[h.kind] + " hook " + h.path + " on " + h.target + " failed: " + String(e)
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
