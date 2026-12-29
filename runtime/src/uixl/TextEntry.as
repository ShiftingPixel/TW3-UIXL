package uixl
{
	import flash.display.DisplayObject;
	import flash.display.DisplayObjectContainer;
	import flash.display.Sprite;
	import flash.events.Event;
	import flash.events.MouseEvent;
	import flash.geom.Point;
	import flash.geom.Rectangle;
	import flash.text.TextField;
	import flash.text.TextFormat;
	import flash.utils.getTimer;

	/**
	 * Typing a line of text into a field of the mod, in a menu or a popup: every character of the player's keyboard
	 * layout, caret, selection, copy and paste. With the gamepad the game's on-screen keyboard opens, where there is one.
	 *
	 *   TextEntry.start(label, {max: 30, title: "Name", onDone: function(text:String, ok:Boolean):void {
	 *       if (ok) rename(text);
	 *   }});
	 *
	 * field keeps its look (font, size, colour, place); it has to be on the stage and have one line. Meanwhile nothing
	 * else gets keys (Input.capture). Enter, A or a click elsewhere (outside the uixl.Control the field is in) takes the
	 * text, Escape or B gives it up and puts the old text back. One entry runs at a time: another start takes the text of
	 * the one before.
	 *
	 * options, all optional:
	 *   text      the text to begin with (default: the field's)
	 *   max       the most characters (default 100)
	 *   allow     function(c:String):Boolean, which characters may be typed or pasted
	 *   title     the heading of the on-screen keyboard
	 *   onChange  function(text:String), after every change
	 *   onDone    function(text:String, ok:Boolean), once; text is the old one when it was given up
	 *   onKey     function(i:Object), a press the entry does not use itself, as Input.read gives it: gamepad buttons, with nav
	 *             also set for the D-pad, and the keyboard's up and down, unless an input method needs them. For example to
	 *             end the entry with "down" (TextEntry.current.end)
	 *   color     of the caret (default: the text's); selection: of the selection's background
	 *   list      the look of an input method's list: {fill, fillAlpha, line, text, digit, mark}, colours and an alpha
	 *
	 * X (Square) on the gamepad deletes the character before the caret, held down more and more quickly.
	 *
	 * Chinese, Japanese and Korean input methods work too: the unfinished word is shown underlined and is not in text yet,
	 * and their choices are listed at the field, to choose by key or click.
	 *
	 * Limits: menus and popups only (the HUD has no script that keeps the game from acting on the keys).
	 */
	public class TextEntry
	{
		/** the running entry, or null */
		public static var current:TextEntry = null;

		// keys in what UIXL.dll sends (typing.cpp): KEY + Windows' key code, + SHIFT, + CTRL
		private static const KEY:int = 0xE000;
		private static const SHIFT:int = 0x100;
		private static const CTRL:int = 0x200;
		// the state of an input method, behind the keys: IME caret IME_WORD word, then for the choices a IME_CHOICE before each
		private static const IME:String = "\uF000";
		private static const IME_WORD:String = "\uF001";
		private static const IME_CHOICE:String = "\uF002";
		private static const BLINK_MS:int = 530;
		private static const NO_KEYBOARD_MS:int = 1000;    // not open by then, or an empty answer earlier: there is no on-screen keyboard
		private static const RELEASE_MS:int = 200;
		private static const SELECTION:uint = 0x4A6A8A;
		private static const ERASE_DELAY:int = 400;        // X held down: ms until the second character,
		private static const ERASE_GAP:Number = 120;       // from there to the third,
		private static const ERASE_FASTER:Number = 0.85;   // each gap compared to the one before,
		private static const ERASE_GAP_MIN:Number = 25;    // down to this

		public var field:TextField;
		/** the text as it is now */
		public var text:String;
		/** where the next character goes, and the other end of the selection (the same without one) */
		public var caret:int;
		public var anchor:int;

		private static var noKeyboard:Boolean = false;     // found out once, not asked for again

		private var options:Object;
		private var old:String;
		private var max:int;
		private var format:TextFormat;
		private var first:int = 0;             // the first character shown, when the text is wider than the field
		private var marks:Sprite = new Sprite(); // caret and selection, and the place of the input method's list
		private var unfinished:String = "";    // the input method's unfinished word, shown at the caret
		private var wordCaret:int = 0;
		private var choices:ImeChoices;
		private var blinkAt:int;
		private var caretShown:Boolean;
		private var root:DisplayObjectContainer;
		private var answer:TextField;          // the script writes its answers here
		private var windows:Boolean;           // UIXL.dll reads the keyboard
		private var padAskedAt:int = -1;       // the on-screen keyboard is open since then
		private var keyboardOpen:Boolean = true;
		private var stopTicker:Function;
		private var stopCapture:Function;
		private var stage:Object;
		private var ended:Boolean;
		private var eraseGap:Number = 0;       // X is held down: ms to the next character; 0: it is not
		private var eraseAt:Number;
		private var dpad:String;               // held down: its arrow key follows, which is the same press
		private var mouse:Boolean;             // from the first frame on: not the click that started the entry

		/** starts typing into field; null when it is not on the stage. A field that is being typed into just goes on */
		public static function start(field:TextField, options:Object = null):TextEntry
		{
			if (!field || !field.stage) return null;
			if (current && current.field == field) return current;
			if (current) current.end(true);
			current = new TextEntry(field, options ? options : {});
			current.begin();
			return current;
		}

		public function TextEntry(field:TextField, options:Object)
		{
			this.field = field;
			this.options = options;
			old = field.text;
			text = options.text != null ? String(options.text) : old;
			max = options.max > 0 ? options.max : 100;
			caret = text.length;
			anchor = 0;                        // all selected, as text fields of Windows begin
			format = old != "" ? field.getTextFormat() : field.defaultTextFormat;
		}

		private function begin():void
		{
			stage = field.stage;
			root = stage.getChildAt(0) as DisplayObjectContainer;
			stopCapture = Input.capture(onInput);
			if (root && Input.def("red.core.events.GameEvent"))
			{
				answer = new TextField();
				answer.name = "uixlText";
				answer.visible = false;
				root.addChild(answer);
				windows = ask("start") == "ok";
				if (!windows) Log.report("TextEntry: UIXL.dll does not read the keyboard; only letters, digits, space and minus", field);
				if (Input.isPad && !noKeyboard)
				{
					padAskedAt = getTimer();
					Data.call(root, "OnUixlKeyboard", options.title ? String(options.title) : "", text);
				}
			}
			field.parent.addChildAt(marks, field.parent.getChildIndex(field));
			stage.addEventListener(MouseEvent.MOUSE_DOWN, onMouse, false, 0, false);
			field.addEventListener(Event.REMOVED_FROM_STAGE, onRemoved, false, 0, false);
			show();
			stopTicker = Ticker.on(field, frame);
		}

		/** ends the entry: ok takes the text, else the old one comes back */
		public function end(ok:Boolean = true):void
		{
			finish(ok, false);
		}

		private function finish(ok:Boolean, gone:Boolean):void
		{
			if (ended) return;
			if (ok && unfinished != "") takeWord();
			if (ended) return;                 // by what onChange did
			ended = true;
			unfinished = "";
			if (choices) choices.remove();
			if (current == this) current = null;
			if (stopTicker != null) stopTicker();
			field.removeEventListener(Event.REMOVED_FROM_STAGE, onRemoved);
			stage.removeEventListener(MouseEvent.MOUSE_DOWN, onMouse);
			if (answer)
			{
				ask("stop");
				if (padAskedAt >= 0) ask("closekeyboard");
				if (answer.parent) answer.parent.removeChild(answer);
			}
			if (marks.parent) marks.parent.removeChild(marks);
			if (!ok) text = old;
			write(text);
			// The game acts on a key's release, and UIXL.dll is faster than Flash: the release of the key that ended the
			// entry (Escape would close the menu) may still be to come
			var stop:Function = stopCapture;
			var at:int = getTimer();
			if (gone) stop(true);
			else Frame.repeat(stage as DisplayObject, 100000, function(n:int):Boolean {
				if (getTimer() - at < RELEASE_MS) return false;
				stop();
				return true;
			});
			tellDone(ok);
		}

		/** types s at the caret, as if it came from the keyboard (max and allow count) */
		public function type(s:String):void
		{
			var was:String = text;
			for (var i:int = 0; i < s.length && !ended; i++)
			{
				var c:int = s.charCodeAt(i);
				if (c >= KEY && c < KEY + 0x400) key(c & 0xFF, (c & SHIFT) != 0, (c & CTRL) != 0);
				else insert(s.charAt(i));
			}
			if (ended) return;
			show();
			if (text != was) tellChange();
		}

		private function key(code:int, shift:Boolean, ctrl:Boolean):void
		{
			var from:int = Math.min(caret, anchor);
			var to:int = Math.max(caret, anchor);
			if (code == 37) move(ctrl ? word(-1) : (from < to && !shift ? from : caret - 1), shift);
			else if (code == 39) move(ctrl ? word(1) : (from < to && !shift ? to : caret + 1), shift);
			else if (code == 36) move(0, shift);
			else if (code == 35) move(text.length, shift);
			else if (code == 8 || code == 46)
			{
				var way:int = code == 8 ? -1 : 1;
				if (from == to) anchor = limit(ctrl ? word(way) : caret + way);
				remove();
			}
			else if (code == 65 && ctrl)
			{
				anchor = 0;
				caret = text.length;
			}
			else if ((code == 67 || code == 88) && ctrl && from < to)
			{
				if (answer) ask("copy " + text.substring(from, to));
				if (code == 88) remove();
			}
			else if (code == 13) end(true);
			else if (code == 27) end(false);
		}

		private function limit(i:int):int { return Math.max(0, Math.min(text.length, i)); }

		private function move(to:int, select:Boolean):void
		{
			caret = limit(to);
			if (!select) anchor = caret;
		}

		// the start of the word before the caret, or of the next one
		private function word(way:int):int
		{
			var i:int = caret;
			if (way < 0)
			{
				while (i > 0 && text.charAt(i - 1) == " ") i--;
				while (i > 0 && text.charAt(i - 1) != " ") i--;
			}
			else
			{
				while (i < text.length && text.charAt(i) != " ") i++;
				while (i < text.length && text.charAt(i) == " ") i++;
			}
			return i;
		}

		private function remove():void
		{
			var from:int = Math.min(caret, anchor);
			text = text.substring(0, from) + text.substring(Math.max(caret, anchor));
			caret = from;
			anchor = from;
		}

		private function insert(c:String):void
		{
			if (options.allow != null)
			{
				var may:Boolean = false;
				try { may = options.allow(c) == true; } catch (e:*) { Log.report("TextEntry: allow failed: " + String(e), field); }
				if (!may) return;
			}
			if (caret != anchor) remove();
			if (text.length >= max) return;
			text = text.substring(0, caret) + c + text.substring(caret);
			caret++;
			anchor = caret;
		}

		// Called directly: a helper call(fn, ... args) with fn.apply ended in a TypeError (#1034) in the game, not in Ruffle
		private function tellChange():void
		{
			var fn:Function = options.onChange;
			if (fn == null) return;
			try { fn(text); } catch (e:*) { Log.report("TextEntry: onChange failed: " + String(e), field); }
		}

		private function tellDone(ok:Boolean):void
		{
			var fn:Function = options.onDone;
			if (fn == null) return;
			try { fn(text, ok); } catch (e:*) { Log.report("TextEntry: onDone failed: " + String(e), field); }
		}

		// ----- where the keys come from -----

		// what UIXL.dll has read: keys and characters, and behind them what the input method shows, when that changed
		private function typed(s:String):void
		{
			var at:int = s.indexOf(IME);
			var keys:String = at < 0 ? s : s.substring(0, at);
			if (at >= 0) unfinished = "";      // it belongs behind the keys
			if (keys != "") type(keys);
			if (at < 0 || ended) return;
			var parts:Array = s.substring(at + 1).split(IME_CHOICE);
			var begin:Array = String(parts[0]).split(IME_WORD);
			if (begin[1] != "" && caret != anchor)
			{
				remove();                      // as every key does with the selection
				tellChange();
				if (ended) return;
			}
			var begins:Boolean = unfinished == "";
			unfinished = begin[1];
			// Korean has no caret in the word: 0
			wordCaret = int(begin[0]) > 0 ? int(begin[0]) : unfinished.length;
			show();
			if (begins) place();
			if (parts.length > 2 && unfinished != "")
			{
				if (!choices) choices = new ImeChoices(top(), marks, field, format, look(), function(i:int):void { typed(ask("choose " + i)); });
				choices.show(parts.slice(2), int(parts[1]), x(caret));
			}
			else if (choices) choices.hide();
		}

		// the field's movie: the stage can hold others, and the mouse of the menu reaches only what lies in its own
		private function top():DisplayObjectContainer
		{
			var d:DisplayObjectContainer = field.parent;
			while (d.parent && d.parent != stage) d = d.parent;
			return d;
		}

		private function look():Object
		{
			var o:Object = {};
			if (options.selection != null) o.mark = uint(options.selection);
			for (var k:String in options.list) o[k] = options.list[k];
			return o;
		}

		// tells UIXL.dll where the word is, for input methods that draw a window of their own
		private function place():void
		{
			var top:Point = field.localToGlobal(new Point(x(caret), 0));
			var bottom:Point = field.localToGlobal(new Point(x(caret), field.height / field.scaleY));
			ask("at " + int(top.x / stage.stageWidth * 10000) + " " + int(top.y / stage.stageHeight * 10000) + " " + int(bottom.y / stage.stageHeight * 10000));
		}

		// the unfinished word as it is, for example when the player clicks elsewhere
		private function takeWord():void
		{
			typed(ask("take"));
			unfinished = "";
		}

		// a command to UIXL.dll or the on-screen keyboard; the script writes the answer before the event returns
		private function ask(command:String):String
		{
			answer.text = "";
			Data.call(root, "OnUixlText", command);
			return answer.text;
		}

		private function frame(begins:Boolean):void
		{
			if (!begins) mouse = true;
			if (eraseGap > 0 && getTimer() >= eraseAt)
			{
				eraseAt = getTimer() + eraseGap;
				eraseGap = Math.max(ERASE_GAP_MIN, eraseGap * ERASE_FASTER);
				erase();
				if (ended) return;
			}
			if (answer && !begins)
			{
				var s:String = windows ? ask("read") : "";
				if (s != "")
				{
					dropKeyboard();            // the player types on the real one
					typed(s);
				}
				else if (padAskedAt >= 0) keyboard();
				if (ended) return;
			}
			var on:Boolean = int((getTimer() - blinkAt) / BLINK_MS) % 2 == 0;
			if (on != caretShown || marks.x != field.x || marks.y != field.y) mark(on);
			// hidden with the field, the list too (they share its parent, which hides both by itself)
			if (marks.visible != field.visible) marks.visible = field.visible;
			if (marks.alpha != field.alpha) marks.alpha = field.alpha;
		}

		private function dropKeyboard():void
		{
			if (padAskedAt < 0) return;
			padAskedAt = -1;
			ask("closekeyboard");
		}

		// the on-screen keyboard: "" while it is open, "-" while it is not (the PC game never opens one and never
		// answers), then "+" and the text
		private function keyboard():void
		{
			var s:String = ask("keyboard");
			keyboardOpen = s != "-";
			if (s == "") return;
			var early:Boolean = getTimer() - padAskedAt < NO_KEYBOARD_MS;
			if (s == "-")
			{
				if (early) return;
				noKeyboard = true;
				dropKeyboard();
				return;
			}
			padAskedAt = -1;
			if (s.length > 1)
			{
				anchor = 0;
				caret = text.length;
				type(s.substr(1));
				end(true);
			}
			else if (early) noKeyboard = true;
			else end(false);                   // closed without a text
		}

		private function onInput(e:Object):void
		{
			var i:Object = Input.read(e);
			Input.consume(e);
			var x:Boolean = i.navCode == "gamepad_X";
			if (x && i.up) eraseGap = 0;
			if (ended || (padAskedAt >= 0 && keyboardOpen)) return;
			if (i.pad)
			{
				if (i.navCode && i.navCode.indexOf("dpad_") == 0)
				{
					i.nav = i.navCode.substr(5);
					dpad = i.up ? null : i.nav;
				}
				if (!i.down) return;
				if (i.nav == Input.PRESS) end(true);
				else if (i.nav == Input.BACK) end(false);
				else if (x)
				{
					eraseGap = ERASE_GAP;
					eraseAt = getTimer() + ERASE_DELAY;
					erase();
				}
				else tellKey(i);
				return;
			}
			if (i.nav == Input.UP || i.nav == Input.DOWN)
			{
				if (!i.down || i.nav == dpad) return;
				if (windows) typed(ask("read"));   // what was typed before this key
				if (!ended && unfinished == "") tellKey(i);
				return;
			}
			if (windows || (!i.down && !i.repeat)) return;
			var c:String = Input.char(i);
			if (c == null && [8, 13, 27, 35, 36, 37, 39, 46].indexOf(i.code) >= 0) c = String.fromCharCode(KEY + i.code + (i.shift ? SHIFT : 0));
			if (c != null) type(c);
		}

		// without the selection: an entry begins with all selected, and one press would delete everything
		private function erase():void
		{
			if (unfinished != "") return;     // the input method's word is not in text yet
			anchor = caret;
			type(String.fromCharCode(KEY + 8));
		}

		private function tellKey(i:Object):void
		{
			var fn:Function = options.onKey;
			if (fn == null) return;
			try { fn(i); } catch (e:*) { Log.report("TextEntry: onKey failed: " + String(e), field); }
		}

		private function onMouse(e:MouseEvent):void
		{
			if (!mouse || (choices && choices.has(e.target as DisplayObject))) return;
			var c:DisplayObject = Control.around(field);
			if (!(c && Control.around(e.target as DisplayObject) == c)
				&& (field.mouseX < 0 || field.mouseY < 0 || field.mouseX > field.width / field.scaleX || field.mouseY > field.height / field.scaleY))
			{
				end(true);
				return;
			}
			if (unfinished != "") takeWord();
			if (ended) return;
			var i:int = first;
			while (i < text.length && (x(i) + x(i + 1)) / 2 < field.mouseX) i++;
			move(i, false);
			show();
		}

		private function onRemoved(e:Event):void { finish(false, true); }

		// ----- how it looks -----

		private function write(s:String):void
		{
			field.text = s;
			if (s != "") field.setTextFormat(format);
		}

		// the left edge of character i of the text in the field's units (its length: the end of the last one)
		private function x(i:int):Number
		{
			var n:int = field.text.length;
			i -= first;
			var r:Rectangle = null;
			if (n > 0) r = field.getCharBoundaries(Math.min(i, n - 1));
			if (r) return i < n ? r.left : r.right;
			var w:Number = field.width / field.scaleX;
			var start:Number = 2;
			if (format.align == "center") start = (w - field.textWidth) / 2;
			else if (format.align == "right") start = w - 2 - field.textWidth;
			return start + (n > 0 ? field.textWidth * Math.min(i, n) / n : 0);
		}

		// the part of the text that fits, with the caret in it
		private function show():void
		{
			var w:Number = field.width / field.scaleX - 4;
			var line:String = text.substring(0, caret) + unfinished + text.substring(caret);
			var at:int = unfinished != "" ? caret + wordCaret : caret;
			if (at < first) first = at;
			write(line.substring(first));
			while (first < at && field.textWidth > w && x(at) > w)
			{
				first++;
				write(line.substring(first));
			}
			while (first > 0)
			{
				first--;
				write(line.substring(first));
				if (field.textWidth <= w) continue;
				first++;
				write(line.substring(first));
				break;
			}
			blinkAt = getTimer();
			mark(true);
		}

		private function mark(on:Boolean):void
		{
			caretShown = on;
			marks.transform.matrix = field.transform.matrix;
			var px:Pixel = Pixel.of(field);
			var size:Number = format.size ? Number(format.size) : 12;
			var high:Number = field.text != "" ? field.textHeight : size * 1.2;
			marks.graphics.clear();
			if (caret != anchor)
			{
				var a:Number = x(Math.max(first, Math.min(caret, anchor)));
				var b:Number = Math.min(x(Math.max(caret, anchor)), field.width / field.scaleX);
				marks.graphics.beginFill(options.selection != null ? uint(options.selection) : SELECTION, 0.8);
				marks.graphics.drawRect(a, 2, b - a, high);
				marks.graphics.endFill();
			}
			var color:uint = 0xFFFFFF;
			if (options.color != null) color = uint(options.color);
			else if (format.color != null) color = uint(format.color);
			if (unfinished != "")
			{
				var left:Number = x(Math.max(first, caret));
				var right:Number = Math.min(x(caret + unfinished.length), field.width / field.scaleX);
				marks.graphics.beginFill(color);
				marks.graphics.drawRect(left, 2 + high, right - left, px.uy(px.lineY(1)));
				marks.graphics.endFill();
			}
			if (!on) return;
			marks.graphics.beginFill(color);
			marks.graphics.drawRect(px.ux(Math.round(x(unfinished != "" ? caret + wordCaret : caret) * px.kx)), 2, px.ux(px.lineX(1)), high);
			marks.graphics.endFill();
		}
	}
}
