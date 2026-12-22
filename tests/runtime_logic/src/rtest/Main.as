package rtest
{
	import flash.display.Sprite;
	import flash.events.Event;
	import flash.system.fscommand;
	import scaleform.clik.managers.InputDelegate;
	import uixl.Control;
	import uixl.Data;
	import uixl.Hooks;
	import uixl.Log;
	import uixl.State;

	/**
	 * The runtime's logic outside the game: uixl.Hooks, State, Data and Log here, the rest in the classes beside. Each case
	 * traces one line "UIXLTEST ok|FAIL <name> | <details>", then "UIXLTEST END", then the movie quits.
	 */
	public class Main extends Sprite
	{
		private static const T:String = "c.Target.m";
		private static const M:String = "rtest.Mods.";
		private var self:Object = {name: "self1"};

		public function Main()
		{
			run("order", ";b|A|" + M + "beforeA;b|B|" + M + "beforeB;w|A|" + M + "wrapA;w|B|" + M + "wrapB;a|A|" + M + "afterA;a|B|" + M + "afterB",
				3, "bA3,bB3,wA<,wB<,O6,wB>,wA>,aA3,aB3", 116, 0);
			run("replace", ";r|A|" + M + "replaceA", 3, "rA", -3, 0);
			run("wrap around replace", ";w|A|" + M + "wrapA;r|A|" + M + "replaceA", 3, "wA<,rA,wA>", 97, 0);
			run("second replace ignored", ";r|A|" + M + "replaceA;r|B|" + M + "replaceB", 3, "rA", -3, 0);
			run("before fails", ";b|A|" + M + "beforeFail;b|B|" + M + "beforeB;a|A|" + M + "afterA", 3, "bF,bB3,O3,aA3", 3, 1);
			run("wrap fails before original", ";w|A|" + M + "wrapFailEarly", 3, "wFe,O3", 3, 1);
			run("wrap fails after original", ";w|A|" + M + "wrapFailLate", 3, "O3,wFl", 3, 1);
			run("replace fails", ";r|A|" + M + "replaceFail", 3, "rF,O3", 3, 1);
			run("self passed", ";b|A|" + M + "selfCheck", 3, "self1,O3", 3, 0);
			run("not found", ";a|A|" + M + "nope;a|B|" + M + "afterB", 3, "O3,aB3", 3, 1);
			run("not found reported once", ";a|A|" + M + "nope;a|B|" + M + "afterB", 3, "O3,aB3", 3, 0);   // same chain again
			run("no hooks", "", 3, "O3", 3, 0);
			run("debug: one message per call", ";d;a|A|" + M + "afterA", 3, "O3,aA3", 3, 1);   // UIXL.ini debug=1
			Fixture.check("debug message text", Log.lines[Log.lines.length - 1] == "debug: c.Target.m (0 before, 0 wrap, 0 replace, 1 after)",
				Log.lines[Log.lines.length - 1]);
			originalThrows();
			state();
			data();
			logLimit();
			stage.scaleMode = "noScale";                  // the file has no size of its own: the window's
			addEventListener(Event.ENTER_FRAME, ui);
		}

		private function ui(e:Event):void
		{
			if (stage.stageWidth == 0) return;
			removeEventListener(Event.ENTER_FRAME, ui);
			InputDelegate.getInstance().stage = stage;
			for each (var part:Class in [Layout, Keys, Groups, Timing, Entry])
			{
				try { part["run"](this); } catch (err:*) { Fixture.check(part + " ran to its end", false, String(err)); }
			}
			trace("UIXLTEST END");
			fscommand("quit");
		}

		private function original(x:int):int
		{
			Mods.seq.push("O" + x);
			return x;
		}

		private function run(name:String, hooks:String, arg:int, wantSeq:String, wantResult:int, wantMessages:int):void
		{
			Mods.seq = [];
			var before:int = Log.lines.length;
			var result:* = null;
			try
			{
				result = Hooks.call(T + hooks, self, original, [arg]);
			}
			catch (e:*)
			{
				result = "threw " + e;
			}
			var got:String = Mods.seq.join(",");
			var messages:int = Log.lines.length - before;
			Fixture.check(name, got == wantSeq && result === wantResult && messages == wantMessages,
				"seq " + got + " result " + result + " messages " + messages + " (want " + wantSeq + " " + wantResult + " " + wantMessages + ")"
				+ (messages ? ": " + Log.lines[Log.lines.length - 1] : ""));
		}

		private function originalThrows():void
		{
			var thrown:String = "";
			try
			{
				Hooks.call(T + ";a|A|" + M + "afterA", self, function(x:int):int { throw new Error("orig boom"); }, [1]);
			}
			catch (e:Error)
			{
				thrown = e.message;
			}
			Fixture.check("original's error passes through", thrown == "orig boom", thrown);
		}

		private function state():void
		{
			var a:Object = {};
			var b:Object = {};
			State.of(a).x = 1;
			State.of(b).x = 2;
			Fixture.check("State.of", State.of(a).x == 1 && State.of(b).x == 2 && State.of(a) === State.of(a),
				State.of(a).x + " " + State.of(b).x);
		}

		private function data():void
		{
			var menu:Sprite = new Sprite();
			var bound:Array = [];
			menu.addEventListener("registerDataBinding", function(e:Object):void { bound.push(e.eventName, e.eventArgs[0]); });
			var got:Array = [];
			Data.bind(menu, "m.list", function(v:Array):void { got.push(v.join("+")); });
			Data.bind(menu, "m.fail", function(v:Object):void { throw new Error("data boom"); });
			var before:int = Log.lines.length;
			var ok:Boolean = bound.length == 4 && bound[0] == "m.list" && bound[2] == "m.fail";
			if (ok)
			{
				bound[1](["a", "b"]);
				bound[3]({});
			}
			Fixture.check("Data.bind", ok && got.join() == "a+b" && Log.lines.length == before + 1
				&& String(Log.lines[Log.lines.length - 1]).indexOf("data m.fail") == 0,
				bound.length + " " + got.join() + " " + Log.lines[Log.lines.length - 1]);
		}

		private function logLimit():void
		{
			var from:int = Log.lines.length;
			var c:Control = new Control(new Sprite(), function(c:Control):void { throw new Error("again"); });
			for (var k:int = 1; k < 150; k++) c.redraw();
			Fixture.check("an error that repeats", Log.lines.length == from + 5 && String(Log.lines[from + 4]).indexOf("(100 times now)") > 0,
				(Log.lines.length - from) + " lines, the last " + Log.lines[Log.lines.length - 1]);
			for (var i:int = 0; i < Log.LIMIT + 50; i++) Log.report("fill " + i);
			Fixture.check("Log.lines limit", Log.lines.length == Log.LIMIT && Log.lines[Log.LIMIT - 1] == "fill " + (Log.LIMIT + 49),
				String(Log.lines.length));
		}
	}
}
