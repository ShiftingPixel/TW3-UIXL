package uixl
{
	import flash.utils.getDefinitionByName;
	import flash.utils.getTimer;

	/**
	 * UIXL's runtime: every trampoline UIXL writes calls Hooks.call(chain, this, original, args).
	 *
	 * chain: "<target>;<kind>|<mod>|<function>;..." - the hooked class and method (for messages), then the hooks in
	 * load order. kind: b (before), w (wrap), r (replace), a (after), f (filter). function: "package.Class.method", a
	 * public static function of the mod.
	 *
	 * before and after get (self, args...); wrap gets (self, original, args...); replace gets (self, args...) and
	 * stands in for the original. The first wrap of the load order is the outermost.
	 *
	 * Errors of a mod never stop the game's code:
	 *   before, after          reported, skipped
	 *   wrap, replace          reported; if the original has not run yet, it runs now (with the same arguments)
	 *   function not found     reported once, skipped
	 * Errors of the original itself pass through as they would without UIXL.
 *
 * A chain with only before and after hooks (and a fixed number of arguments) does not come through call(): its
 * trampoline calls before(), the original and after() itself.
 *
 * UIXL.ini stats=1 (";s" in the chain): time per frame. Slow frames (40 ms or more) are logged with the hooks that
 * ran in them, every 10 s a summary (frames, average, longest, the busiest hooks).
	 *
	 * Inside a method (phase 16b): a call there goes through site(), which passes the object the call goes to after
	 * self; a read or write of a field goes through filter().
	 */
	public class Hooks
	{
		public static const VERSION:String = "1";

		private static var chains:Object = {};

		public static function call(chain:String, self:Object, original:Function, args:Array):*
		{
			return run(chain, self, [self], original, args);
		}

		/**
		 * A call inside a hooked method (key "<method> call <name>"): the functions get (self, target, args...), a wrap
		 * (self, target, original, args...); self is the object whose method makes the call, target the object it goes to.
		 */
		public static function site(chain:String, self:Object, target:Object, original:Function, args:Array):*
		{
			return run(chain, self, [self, target], original, args);
		}

		/**
		 * A read or write of a field inside a hooked method (keys "<method> read <name>", "<method> write <name>"): each
		 * !filter function gets (self, target, value) and returns the value to use, in load order. An error is reported
		 * and the value goes on unchanged. target is null for a name read without an object (getlex).
		 */
		public static function filter(chain:String, self:Object, target:Object, value:*):*
		{
			var c:Object = parsed(chain);
			if (c.debug) Log.report("debug: " + c.target + " (" + c.filter.length + " filter)", self);
			for (var i:int = 0; i < c.filter.length; i++)
			{
				try
				{
					value = c.filter[i].fn(self, target, value);
				}
				catch (e:*)
				{
					Log.hookError(self, c.filter[i], e, false);
				}
			}
			return value;
		}

		private static function parsed(chain:String):Object
		{
			if (chain === lastChain) return lastParsed;   // hot methods call the same chain many times in a row
			var c:Object = chains[chain];
			if (c == null)
			{
				c = parse(chain);
				chains[chain] = c;
			}
			lastChain = chain;
			lastParsed = c;
			return c;
		}

		private static var lastChain:String;
		private static var lastParsed:Object;

		/**
		 * One record per wrap that is running: {c, level, self, pre, original, called, result}. The function a wrap gets
		 * as original is made once per wrap at parse time (c.inner[level]) and finds its call here, so a call makes no
		 * closures (closures per call formed cycles Scaleform frees late; thousands per frame on validateNow).
		 * A mod calls original only while its wrap runs; kept and called later it does nothing useful.
		 */
		private static var frames:Array = [];

		private static function run(chain:String, self:Object, pre:Array, original:Function, args:Array):*
		{
			var c:Object = parsed(chain);
			if (c.simple) return step(c, 0, self, pre, original, args);   // wraps and/or a replace only
			var i:int;
			if (c.debug) Log.report("debug: " + c.target + " (" + c.before.length + " before, " + c.wrap.length + " wrap, " +
				(c.replace ? 1 : 0) + " replace, " + c.after.length + " after)", self);
			var full:Array = pre.concat(args);   // one argument list for every before and after hook of this call
			for (i = 0; i < c.before.length; i++) guarded(c.before[i], self, full);
			var result:* = step(c, 0, self, pre, original, args);
			for (i = 0; i < c.after.length; i++) guarded(c.after[i], self, full);
			return result;
		}

		// the wrap at level (load order, the first is the outermost), after the last the replace, then the original
		private static function step(c:Object, level:int, self:Object, pre:Array, original:Function, args:Array):*
		{
			if (level < c.wrap.length)
			{
				var h:Object = c.wrap[level];
				var f:Object = {c: c, level: level, self: self, pre: pre, original: original, called: false, result: undefined};
				frames.push(f);
				var t:int = h.stats ? enter(h, self) : 0;
				try
				{
					return h.fn.apply(null, pre.concat([c.inner[level]], args));
				}
				catch (e:*)
				{
					Log.hookError(self, h, e, !f.called);
				}
				finally
				{
					frames.pop();
					if (h.stats) leave(h, t);   // with the time of the original and inner wraps
				}
				return f.called ? f.result : step(c, level + 1, self, pre, original, args);
			}
			if (c.replace != null)
			{
				var t2:int = c.replace.stats ? enter(c.replace, self) : 0;
				try
				{
					return c.replace.fn.apply(null, pre.concat(args));
				}
				catch (e2:*)
				{
					Log.hookError(self, c.replace, e2, true);
				}
				finally
				{
					if (c.replace.stats) leave(c.replace, t2);
				}
			}
			return original.apply(null, args);
		}

		private static function innerFor(c:Object, level:int):Function
		{
			return function(... args):* {
				for (var k:int = frames.length - 1; k >= 0; k--)
				{
					var f:Object = frames[k];
					if (f.c !== c || f.level != level) continue;
					f.called = true;
					f.result = step(c, level + 1, f.self, f.pre, f.original, args);
					return f.result;
				}
				return undefined;   // called after its wrap returned
			};
		}

		/**
		 * The end of a constructor (chain with !after hooks only): UIXL calls this before each of its returns. The
		 * functions get (self, args...); an error is reported and skipped.
		 */
		public static function after(chain:String, self:Object, args:Array):void
		{
			var c:Object = parsed(chain);
			if (c.debug) Log.report("debug: " + c.target + " (constructor, " + c.after.length + " after)", self);
			var full:Array = withSelf(self, args);
			for (var i:int = 0; i < c.after.length; i++) guarded(c.after[i], self, full);
		}

		/** The start of a method whose chain has only before and after hooks (its trampoline calls the original). */
		public static function before(chain:String, self:Object, args:Array):void
		{
			var c:Object = parsed(chain);
			if (c.debug) Log.report("debug: " + c.target + " (" + c.before.length + " before, " + c.after.length + " after)", self);
			var full:Array = withSelf(self, args);
			for (var i:int = 0; i < c.before.length; i++) guarded(c.before[i], self, full);
		}

		/**
		 * A method that !add made: chain "<target>;r|<mod>|<function>". The function gets (self, args...) and its
		 * result is returned; an error is reported and the method returns undefined.
		 */
		public static function added(chain:String, self:Object, args:Array):*
		{
			var c:Object = parsed(chain);
			if (c.replace == null) return undefined;
			try
			{
				return c.replace.fn.apply(null, withSelf(self, args));
			}
			catch (e:*)
			{
				Log.report(c.replace.mod + ": !add " + c.replace.path + " as " + c.replace.target + " failed: " + String(e), self);
			}
			return undefined;
		}

		// (self, args...) in one new array: one allocation instead of [self].concat(args)'s two
		private static function withSelf(self:Object, args:Array):Array
		{
			var full:Array = args.slice();
			full.unshift(self);
			return full;
		}

		// full: the hook's arguments, (self, args...); apply copies them, so one list serves every hook of a call
		private static function guarded(h:Object, self:Object, full:Array):void
		{
			var t:int = h.stats ? enter(h, self) : 0;
			try
			{
				h.fn.apply(null, full);
			}
			catch (e:*)
			{
				Log.hookError(self, h, e, false);
			}
			if (h.stats) leave(h, t);
		}

		// ---- UIXL.ini stats=1: time per frame, as Improved UI Performance XL's Measure does ----
		// A hook's time counts once when it calls itself (depth); the hooks' total counts the outermost hook only.
		// Every frame of SLOW_MS or more goes to the log with the hooks that ran in it; every 10 s a summary of the
		// frames (count, average, longest) and the hooks' share. "rest" is the frame minus the hooks: the game's own
		// Flash, WitcherScript, drawing, the 3D scene.
		private static const SLOW_MS:int = 40;
		private static var statsHooks:Array = [];
		private static var statsActive:int = 0;     // measured hooks running
		private static var frameHooks:int = 0;      // ms of the hooks in this frame (outermost only)
		private static var lastFrame:int = -1;
		private static var clock:Object;            // the stage whose ENTER_FRAME ticks the frames
		private static var winStart:int = -1;
		private static var winFrames:int = 0;
		private static var winMax:int = 0;
		private static var winHooks:int = 0;

		private static function enter(h:Object, self:Object):int
		{
			// every menu is a movie with a stage of its own: the clock moves to the hooked menu once the old one stops
			if (self != null && ("stage" in self) && self.stage != null && self.stage != clock &&
				(clock == null || getTimer() - lastFrame > 500))
			{
				if (clock != null) clock.removeEventListener("enterFrame", onFrame);
				clock = self.stage;
				lastFrame = -1;
				clock.addEventListener("enterFrame", onFrame, false, -1000, true);   // weak: keeps nothing alive
			}
			h.depth++;
			statsActive++;
			return getTimer();
		}

		private static function leave(h:Object, start:int):void
		{
			var ms:int = getTimer() - start;
			h.depth--;
			statsActive--;
			if (h.depth == 0)
			{
				h.fCalls++;
				h.fMs += ms;
			}
			if (statsActive == 0) frameHooks += ms;
		}

		private static function onFrame(e:Object):void
		{
			var now:int = getTimer();
			var frame:int = lastFrame < 0 ? 0 : now - lastFrame;
			lastFrame = now;
			var h:Object;
			if (frame >= SLOW_MS && frame < 10000)
			{
				var used:Array = [];
				for each (h in statsHooks) if (h.fCalls > 0) used.push(h);
				used.sortOn("fMs", Array.NUMERIC | Array.DESCENDING);
				var text:String = "stats: frame " + frame + " ms | hooks " + frameHooks + " ms | rest " +
					Math.max(0, frame - frameHooks) + " ms";
				for (var i:int = 0; i < used.length && i < 8; i++)
					text += " | " + used[i].mod + " " + used[i].kind + " " + used[i].target + " " + used[i].fCalls + "x " +
						used[i].fMs + " ms";
				Log.report(text, clock);
			}
			if (frame > 0 && frame < 10000)
			{
				if (winStart < 0) winStart = now;
				winFrames++;
				winHooks += frameHooks;
				if (frame > winMax) winMax = frame;
				for each (h in statsHooks)
				{
					h.wCalls += h.fCalls;
					h.wMs += h.fMs;
				}
				if (now - winStart >= 10000) summary(now);
			}
			for each (h in statsHooks)
			{
				h.fCalls = 0;
				h.fMs = 0;
			}
			frameHooks = 0;
		}

		private static function summary(now:int):void
		{
			var busy:Array = [];
			var h:Object;
			for each (h in statsHooks) if (h.wCalls > 0) busy.push(h);
			busy.sortOn(["wMs", "wCalls"], [Array.NUMERIC | Array.DESCENDING, Array.NUMERIC | Array.DESCENDING]);
			var secs:Number = (now - winStart) / 1000;
			var text:String = "stats: " + Math.round(secs) + " s | frames " + winFrames + " | avg " +
				Math.round((now - winStart) / winFrames) + " ms | max " + winMax + " ms | hooks " + winHooks + " ms";
			for (var i:int = 0; i < busy.length && i < 8; i++)
				text += " | " + busy[i].mod + " " + busy[i].kind + " " + busy[i].target + " " +
					Math.round(busy[i].wCalls / secs) + "/s " + busy[i].wMs + " ms";
			Log.report(text, clock);
			for each (h in statsHooks)
			{
				h.wCalls = 0;
				h.wMs = 0;
			}
			winStart = now;
			winFrames = 0;
			winMax = 0;
			winHooks = 0;
		}

		private static function parse(chain:String):Object
		{
			var c:Object = {before: [], wrap: [], after: [], filter: [], replace: null, debug: false, target: ""};
			var parts:Array = chain.split(";");
			var target:String = parts[0];
			c.target = target;
			for (var i:int = 1; i < parts.length; i++)
			{
				if (parts[i] == "d")   // UIXL.ini debug=1: report every call (phase 17)
				{
					c.debug = true;
					continue;
				}
				if (parts[i] == "s")   // UIXL.ini stats=1: count calls and time
				{
					c.stats = true;
					continue;
				}
				var f:Array = String(parts[i]).split("|");
				if (f.length != 3) continue;
				var h:Object = {kind: f[0], mod: f[1], path: f[2], target: target, fn: resolve(f[2])};
				if (h.fn == null)
				{
					Log.report(h.mod + ": hook " + h.path + " for " + target + " not found, skipped");
					continue;
				}
				if (c.stats)
				{
					h.stats = true;
					h.depth = 0;
					h.fCalls = 0;
					h.fMs = 0;
					h.wCalls = 0;
					h.wMs = 0;
					statsHooks.push(h);
				}
				switch (h.kind)
				{
					case "b": c.before.push(h); break;
					case "w": c.wrap.push(h); break;
					case "a": c.after.push(h); break;
					case "f": c.filter.push(h); break;
					case "r": if (c.replace == null) c.replace = h; break;
				}
			}
			c.inner = [];
			for (var w:int = 0; w < c.wrap.length; w++) c.inner.push(innerFor(c, w));
			c.simple = !c.debug && c.before.length == 0 && c.after.length == 0;
			return c;
		}

		// "package.Class.method" -> the static function, or null
		private static function resolve(path:String):Function
		{
			var dot:int = path.lastIndexOf(".");
			if (dot <= 0) return null;
			try
			{
				var cls:Object = getDefinitionByName(path.substr(0, dot));
				return cls[path.substr(dot + 1)] as Function;
			}
			catch (e:*)
			{
			}
			return null;
		}
	}
}
