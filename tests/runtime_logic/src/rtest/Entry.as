package rtest
{
	import flash.display.Sprite;
	import flash.display.Stage;
	import flash.events.MouseEvent;
	import flash.geom.Rectangle;
	import flash.text.TextField;
	import red.game.witcher3.managers.InputManager;
	import scaleform.clik.constants.InputValue;
	import uixl.Control;
	import uixl.TextEntry;
	import uixl.style.Game;

	/** uixl.TextEntry: typing, and an input method (Chinese, Japanese, Korean) with the test in place of UIXL.dll */
	public class Entry
	{
		private static const LONG:String = "WWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWW";
		private static var stage:Stage;
		private static var area:Sprite;
		private static var f:TextField;

		public static function run(root:Sprite):void
		{
			stage = root.stage;
			for each (var test:Function in [inputMethod, type, gamepad, inControl])
			{
				area = new Sprite();
				root.addChild(area);
				f = Fixture.field(area, "old", 200);
				test();
				if (area.parent) root.removeChild(area);
				Fixture.frame(stage, 300);          // the entry still takes the keys for a moment
			}
		}

		private static function key(code:int):String { return String.fromCharCode(0xE000 + code); }

		private static function type():void
		{
			var log:Array = [];
			var done:Function = function(t:String, ok:Boolean):void { log.push(t + ":" + ok); };
			var e:TextEntry = TextEntry.start(f, {max: 6, allow: function(c:String):Boolean { return c != "x"; },
				onChange: function(t:String):void { log.push(t); }, onDone: done});
			e.type("a\u00E4xbc");                               // replaces the selected old text; x is not allowed
			e.type(key(37) + key(8));                           // Left, Backspace: deletes b
			e.type(key(35) + key(37 + 0x100) + "Z");            // End, Shift+Left, Z: replaces c
			e.type("123456");                                   // up to max
			e.type(key(8 + 0x200) + "hi" + key(13) + "lost");   // Ctrl+Backspace, Enter
			TextEntry.start(f, {text: "new", onDone: done}).type("q" + key(27));
			Fixture.check("TextEntry: typing, keys, Enter, Escape", log.join() == "a\u00E4bc,a\u00E4c,a\u00E4Z,a\u00E4Z123,hi:true,hi:false"
				&& f.text == "hi" && TextEntry.current == null && area.numChildren == 1, log.join() + " / " + f.text);
			e = TextEntry.start(f);
			for (var i:int = 0; i < 80; i++) e.type("w");
			Fixture.check("TextEntry longer than the field", e.text.length == 80 && f.text.length < 80 && f.textWidth <= 200, f.text.length + " " + f.textWidth);
			e.end(false);
			TextEntry.start(f);
			area.parent.removeChild(area);
			Fixture.check("TextEntry ends with its field", TextEntry.current == null && f.text == "hi", f.text);
		}

		// X deletes, held down more and more; other buttons go to onKey
		private static function gamepad():void
		{
			var pads:Array = [];
			InputManager.pad = false;
			var e:TextEntry = TextEntry.start(f, {text: "abcdefgh", onKey: function(i:Object):void { pads.push(i.nav + "/" + i.navCode); }});
			var texts:Array = [];
			var wait:Function = function(ms:int):void { Fixture.frame(stage, ms); texts.push(e.text); };
			Fixture.send("gamepad_X", 138, InputValue.KEY_DOWN);
			wait(20);
			wait(400);
			wait(125);
			Fixture.send("gamepad_X", 138, InputValue.KEY_UP);
			wait(125);
			Fixture.send("dpad_down", 143, InputValue.KEY_DOWN);
			Fixture.send("down", 40, InputValue.KEY_DOWN);      // the D-pad's second event
			Fixture.send("dpad_down", 143, InputValue.KEY_UP);
			Fixture.send("down", 40, InputValue.KEY_UP);
			Fixture.tap("up", 38);                              // the keyboard
			Fixture.check("TextEntry: X deletes, other buttons go to onKey", texts.join() == "abcdefg,abcdef,abcde,abcde" && pads.join() == "down/dpad_down,up/up",
				texts.join() + " " + pads.join());
			e.end(false);
		}

		// a field in a Control that draws itself again meanwhile, begun by a click that is still on its way to the stage
		private static function inControl():void
		{
			var s:Sprite = new Sprite();
			area.addChild(s);
			s.addChild(f);
			f.x = 50;
			var c:Control = new Control(s, function(c:Control):void { Game.button(c, 300, 42, {label: f, text: "name"}); });
			var e:TextEntry = TextEntry.start(f, {text: "ab"});
			var click:Function = function(on:Sprite):Boolean { on.dispatchEvent(new MouseEvent(MouseEvent.MOUSE_DOWN, true)); return TextEntry.current == e; };
			var begun:Boolean = click(s) && e.anchor == 0 && e.caret == 2;
			c.redraw();
			var kept:String = f.text;
			Fixture.frame(stage);
			var inside:Boolean = click(s);
			e.end(true);
			c.redraw();
			Fixture.check("TextEntry in a Control", begun && kept == "ab" && inside && f.text == "name", begun + " " + kept + " " + inside + " " + f.text);
		}

		// ----- input method -----
		// what UIXL.dll answers to "read": the text done, \uF000 caret, \uF001 the unfinished word, \uF002 the chosen offer
		// and the offers (see plugin/src/typing.cpp)

		private static function inputMethod():void
		{
			f.text = "ab";
			var log:Array = [];
			var asked:Array = [];
			var next:String = "";       // the answer to the next read
			var take:String = "";       // the answer when a word is taken
			var at:Array = [];
			var root:Sprite = area.parent as Sprite;
			var endCalls:Function = Fixture.scriptCalls(stage, function(event:String, args:Array):void {
				if (event != "OnUixlText") return;
				var what:String = args[0];
				var answer:String = "";
				if (what == "start") answer = "ok";
				else if (what == "read") { answer = next; next = ""; }
				else if (what.indexOf("at ") == 0) at = what.split(" ");
				else asked.push(what);
				if (what == "take" || what.indexOf("choose ") == 0) answer = take;
				(root.getChildByName("uixlText") as TextField).text = answer;
			});
			var before:int = root.numChildren;
			var options:Object = {text: "ab", onChange: function(s:String):void { log.push(s); }, onDone: function(s:String, ok:Boolean):void { log.push(s + ":" + ok); }};
			var e:TextEntry = TextEntry.start(f, options);
			e.type(key(36) + key(39));                          // Home, Right: between a and b
			var children:int = root.numChildren;
			var read:Function = function(s:String):void { next = s; Fixture.frame(stage); };

			read("\uF0002\uF001ni\uF0021\uF002\u4F60\uF002\u5C3C");
			Fixture.check("Input method: the unfinished word is shown, not taken", f.text == "anib" && e.text == "ab" && log.length == 0 && Number(at[3]) > Number(at[2]),
				f.text + " " + e.text + " " + log.join() + " at " + at.join(" "));
			var list:Sprite = root.numChildren == children + 1 ? root.getChildAt(children) as Sprite : null;
			Fixture.check("Input method: the list is there", list != null);
			if (!list) { e.end(false); endCalls(); return; }
			var word:Function = function(i:int):TextField { return (list.getChildAt(i) as Sprite).getChildAt(0) as TextField; };
			var words:String = word(0).text + "," + word(1).text;
			var ten:String = "\uF0001\uF001n\uF0029";
			for (var i:int = 0; i < 10; i++) ten += "\uF002" + LONG;
			read(ten);
			var all:Rectangle = list.getBounds(stage);
			var wide:Boolean = all.left < -1 || all.right > stage.stageWidth + 1;
			var last:String = word(9).text.charAt(0);
			read("\uF0001\uF001n\uF002-1\uF002new");            // offers without a choice have no digits
			Fixture.check("Input method: the list's words", words == "1  \u4F60,2  \u5C3C" && !wide && last == "0" && word(0).text == "new" && !word(1).parent.visible,
				words + " / " + all + " " + last + " / " + word(0).text);

			var y:Number = list.y;
			f.y += 30;
			Fixture.frame(stage);
			Fixture.frame(stage);
			var moved:Number = list.y - y;
			f.y = stage.stageHeight - 25;
			Fixture.frame(stage);
			Fixture.frame(stage);
			var above:Boolean = list.getBounds(stage).bottom <= f.y;
			f.visible = false;
			Fixture.frame(stage);
			Fixture.frame(stage, 300);                          // what the field shows is measured four times a second
			var hidden:Boolean = list.alpha == 0;
			f.visible = true;
			Fixture.frame(stage);
			Fixture.frame(stage, 300);
			Fixture.check("Input method: the list stays at the field, on the screen", Math.abs(moved - 30) <= 1 && above && hidden && list.alpha == 1,
				moved + " " + above + " " + hidden + " " + list.alpha);

			asked = [];
			var row:Sprite = list.getChildAt(0) as Sprite;
			row.dispatchEvent(new MouseEvent(MouseEvent.ROLL_OVER));
			row.dispatchEvent(new MouseEvent(MouseEvent.MOUSE_DOWN, true));
			stage.dispatchEvent(new MouseEvent(MouseEvent.MOUSE_UP, true));
			Fixture.check("Input method: a click takes a word, the entry goes on", TextEntry.current == e && asked.join() == "choose 0", asked.join());

			read("\u4F60\uF0001\uF001h");                       // a word is done, the next one has begun
			var both:String = e.text + "," + f.text;
			read("\uF0000\uF001");                              // Escape in the input method
			Fixture.check("Input method: word after word, one given up", both == "a\u4F60b,a\u4F60hb" && f.text == "a\u4F60b" && log.join() == "a\u4F60b", both + " " + f.text + " " + log.join());
			e.type(String.fromCharCode(0xE200 + 65));           // Ctrl+A
			read("\uF0000\uF001\u3142");
			var over:String = f.text;
			take = "\uD55C\uF0000\uF001";
			asked = [];
			e.end(true);
			Fixture.check("Input method: replaces the selection, the end takes the unfinished word", over == "\u3142" && f.text == "\uD55C" && asked.join() == "take,stop"
				&& log[log.length - 1] == "\uD55C:true" && root.numChildren == before, over + " " + f.text + " " + asked.join() + " " + log.join());
			e = TextEntry.start(f, options);
			read("\uF0001\uF001n\uF0020\uF002\u4F60");
			asked = [];
			e.end(false);
			Fixture.check("Input method: giving up drops the unfinished word", f.text == "\uD55C" && asked.join() == "stop" && root.numChildren == before, f.text + " " + asked.join());
			endCalls();
		}
	}
}
