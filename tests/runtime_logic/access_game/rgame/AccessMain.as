package rgame
{
	import flash.display.Sprite;
	import flash.system.fscommand;
	import uixl.Access;
	import uixl.Log;

	/**
	 * Runs after UIXL patched this SWF (uixl-cli patch): accessors on Target and Base, !add ping and boom, a wrap on
	 * Target.work. One line "UIXLTEST ok|FAIL <case> | <details>" per case, then "UIXLTEST END", then quits.
	 */
	public class AccessMain extends Sprite
	{
		public function AccessMain()
		{
			var t:Target = new Target();
			t.name = "t1";
			var o:Object = t;
			check("Access.get private", attempt(function():* { return Access.get(t, "secret"); }), "s1");
			check("Access.get private of the base class", attempt(function():* { return Access.get(t, "baseSecret"); }), "b1");
			check("Access.get protected of the base class", attempt(function():* { return Access.get(t, "guarded"); }), 7);
			attempt(function():* { Access.set(t, "secret", "s2"); });
			check("Access.set private", attempt(function():* { return Access.get(t, "secret"); }), "s2");
			check("Access.call private method", attempt(function():* { return Access.call(t, "priv", 21); }), 42);
			check("Access.get public", attempt(function():* { return Access.get(t, "name"); }), "t1");
			var missing:String = String(attempt(function():* { return Access.get(t, "nope"); }));
			check("Access.get missing throws", missing.indexOf("threw") == 0, true, missing);
			check("!add with arguments", attempt(function():* { return o.ping(1, 2); }), "ping t1 1,2");
			var before:int = Log.lines.length;
			var r:* = attempt(function():* { return o.boom(); });
			check("!add failing: undefined and reported", r === undefined && Log.lines.length == before + 1, true,
				String(r) + " / " + Log.lines[Log.lines.length - 1]);
			check("wrap on a method", attempt(function():* { return t.work(5); }), 105);
			// getters, setters, static methods, constructors
			var k:Kinds = new Kinds(1);
			check("constructor !after (switch, loop)", k.path, "one.|x+after(1,x)");
			check("constructor !after, first return (catch)", new Kinds(-1).path, "caught+after(-1,x)");
			check("constructor !after, second return", new Kinds(7, "y").path, "many...+after(7,y)");
			check("constructor !after, default case", new Kinds(5, "z").path, "many...|z+after(5,z)");
			check("wrap on a getter", attempt(function():* { return k.level; }), 11);
			k.path = "";
			k.level = 4;
			check("before on a setter, filter on its write", k.path + "/" + k.level, "set4/114");
			check("wrap on a static method", attempt(function():* { return Kinds.twice(5); }), 11);
			// inside a method: helper(1) = 2, helper(2) + 1000 (only the 2nd call), bonus 5 * 2, const 30 -> 60
			k.path = "";
			check("call #2, read, const in one method", attempt(function():* { return k.sum(1); }), 2 + 1004 + 10 + 60);
			check("before on a void call (self and target)", k.path, "<true>n");
			check("const text and its branch", k.label(), "YES");
			check("override of a public method", attempt(function():* { return t.greet(2); }), "base2.!");
			check("override: the base class itself unchanged", new Base().greet(2, "?"), "base2?");
			check("override of a protected method", attempt(function():* { return t.useInner(1); }), 20);
			check("override: base object unchanged", new Base().useInner(1), 2);
			// a method and its override in a derived class, both hooked: each trampoline calls its own class's method
			t.trail = "";
			check("before and after on a method and its override", attempt(function():* { return t.useRefresh(1); }), 30);
			check("... each hook and method once", t.trail, "<1t1<2b2>2>1");
			check("wrap on a method and its override", attempt(function():* { return t.useShow(1); }), "[t[b21]]");
			check("wrap on a getter and its override", attempt(function():* { return t.rank; }), 211);
			t.trail = "";
			attempt(function():* { t.rank = 3; return null; });
			check("before on a setter and its override", t.trail, "<3t3<4b4");
			check("wrap on static methods of the same name", attempt(function():* { return Target.named(1); }), "[t[b1]]");
			check("wrap on a method and !override in a derived class", attempt(function():* { return t.step(1); }), 200);
			var base:Base = new Base();
			check("the base class with both hooked", attempt(function():* { return base.useRefresh(1); }) + base.trail, "2<1b1>1");
			trace("UIXLTEST END");
			fscommand("quit");
		}

		private static function attempt(f:Function):*
		{
			try
			{
				return f();
			}
			catch (e:*)
			{
				return "threw " + e;
			}
			return null;
		}

		private static function check(name:String, got:*, want:*, details:String = null):void
		{
			trace("UIXLTEST " + (got === want ? "ok " : "FAIL ") + name + " | " + (details != null ? details : "got " + got + ", want " + want));
		}
	}
}
