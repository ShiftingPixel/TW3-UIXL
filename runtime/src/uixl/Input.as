package uixl
{
	import flash.display.DisplayObject;
	import flash.display.DisplayObjectContainer;
	import flash.events.Event;
	import flash.events.MouseEvent;
	import flash.events.EventPhase;
	import flash.text.TextField;
	import flash.utils.getDefinitionByName;

	/**
	 * The game's input (CLIK InputEvent: keyboard and gamepad) for a mod's own elements.
	 *
	 * Where to listen: input goes InputDelegate -> FocusHandler -> the focused component -> the stage; without a
	 * focused component the stage itself is the target, and a capture listener sees nothing. listen() hangs one
	 * listener on the stage for the capture phase and one for the target phase (that one only acts at the target), so
	 * every event arrives once, before the game's own listeners (priority 1000; the inventory listens on the stage at 0).
	 *
	 *   var stop:Function = Input.listen(menu.stage, function(e:Object):void {
	 *       var i:Object = Input.read(e);
	 *       if (i.nav == Input.BACK && i.up) { Input.consume(e); close(); }
	 *   });
	 *
	 * read() gives every event the same shape, whatever the device:
	 *   nav     LEFT, RIGHT, UP, DOWN, PRESS (A, Enter, Space), BACK (B, Escape) or null; the raw code is in navCode.
	 *           The D-pad comes twice: with nav null (navCode dpad_up ...), then as the arrow key with pad false
	 *   down    pressed now; up: let go; repeat: held and repeated by the game
	 *   stick   the right stick: LEFT, RIGHT, UP, DOWN, else null
	 *   pad     from the gamepad; code: the key code (keyboard)
	 */
	public class Input
	{
		public static const LEFT:String = "left";
		public static const RIGHT:String = "right";
		public static const UP:String = "up";
		public static const DOWN:String = "down";
		public static const PRESS:String = "press";
		public static const BACK:String = "back";

		public static const PRIORITY:int = 1000;
		private static const FIRST:int = 5001;
		private static const STICK:String = "rightStick";   // the game's names: rightStickLeft ...

		/** fn(event) for every input event on the stage; returns a function that stops listening */
		public static function listen(stage:Object, fn:Function, priority:int = 1000):Function
		{
			var type:String = eventType();
			if (!stage || !type) return function():void {};
			var atTarget:Function = function(e:Event):void { if (e.eventPhase == EventPhase.AT_TARGET) safe(fn, e); };
			var capture:Function = function(e:Event):void { safe(fn, e); };
			stage.addEventListener(type, capture, true, priority, false);
			stage.addEventListener(type, atTarget, false, priority, false);
			return function():void {
				stage.removeEventListener(type, capture, true);
				stage.removeEventListener(type, atTarget, false);
			};
		}

		/**
		 * listen() on d's stage for as long as d is on the stage (also when d gets there later, and again after it came
		 * back). Returns a function that stops it.
		 */
		public static function listenFor(d:DisplayObject, fn:Function, priority:int = 1000):Function
		{
			var stop:Function = null;
			var on:Function = function(e:Event = null):void { if (!stop && d.stage) stop = listen(d.stage, fn, priority); };
			var off:Function = function(e:Event = null):void { if (stop != null) stop(); stop = null; };
			d.addEventListener(Event.ADDED_TO_STAGE, on, false, 0, false);
			d.addEventListener(Event.REMOVED_FROM_STAGE, off, false, 0, false);
			on();
			return function():void {
				off();
				d.removeEventListener(Event.ADDED_TO_STAGE, on);
				d.removeEventListener(Event.REMOVED_FROM_STAGE, off);
			};
		}

		/**
		 * fn(event) for every input event of this UI file before anything of it sees it (on CLIK's InputDelegate): for
		 * text entry. Consume what you take. The menu's frame (panel_common) gets the keys through a delegate of its own;
		 * so capture() sends OnUixlCapture to the script of the menu or popup, and uixl.ws turns off the menus'
		 * OnInputHandled, the frame's hotkeys and the navigation meanwhile (until the menu or popup closes at the
		 * latest). The glossary's frame: see frame().
		 *
		 * Returns stop(now:Boolean = false): stop() waits for the release of the keys pressed during the capture, as the
		 * game acts on a release (Escape would close the menu), consuming everything meanwhile without calling fn;
		 * stop(true) ends at once.
		 */
		public static function capture(fn:Function, priority:int = 5000):Function
		{
			var type:String = eventType();
			var delegate:Object = null;
			try { delegate = (def("scaleform.clik.managers.InputDelegate") as Object).getInstance(); } catch (e:*) {}
			if (!delegate || !type) return function(now:Boolean = false):void {};
			var menu:Object = null;
			try { menu = delegate.stage.getChildAt(0); } catch (e:*) {}   // the movie's root: the menu or popup
			var held:Object = {};
			var count:int = 0;
			var ending:Boolean = false;
			var done:Boolean = false;
			var finish:Function = function():void {
				if (done) return;
				done = true;
				captures--;
				delegate.removeEventListener(type, f);
				if (menu) Data.call(menu, "OnUixlCapture", false);
			};
			var f:Function = function(e:Event):void {
				var i:Object = read(e);
				device(e, i);
				var key:String = i.pad + ":" + i.code;
				if (i.down && !held[key]) { held[key] = true; count++; if (!ending && !i.pad && i.code == 20) caps = !caps; }
				else if (i.up && held[key]) { delete held[key]; count--; }
				if (!ending) safe(fn, e);
				else { consume(e); if (count <= 0) finish(); }
			};
			forgetHeld();
			delegate.addEventListener(type, f, false, priority, false);
			captures++;
			if (menu) Data.call(menu, "OnUixlCapture", true);
			return function(now:Boolean = false):void {
				ending = true;
				if (now || count <= 0) finish();
			};
		}

		/** a capture() runs: the keys are its own */
		internal static function get capturing():Boolean { return captures > 0; }

		private static var captures:int = 0;

		/** fn(event) before anything of this UI file sees the event, also before a capture(); returns a function that stops it */
		internal static function first(fn:Function):Function
		{
			var type:String = eventType();
			var delegate:Object = null;
			try { delegate = (def("scaleform.clik.managers.InputDelegate") as Object).getInstance(); } catch (e:*) {}
			if (!delegate || !type) return function():void {};
			var f:Function = function(e:Event):void { device(e, read(e)); safe(fn, e); };
			delegate.addEventListener(type, f, false, FIRST, false);
			return function():void { delegate.removeEventListener(type, f); };
		}

		/**
		 * UIXL's own hook (build.cpp) after configUI of the glossary's frame, a UI file around the glossary's menus with
		 * keys of its own: LT and RT change the tab, B and Escape close it. uixl.ws writes into the frame's field "uixlCapture"
		 * which keys a menu in it takes: "1" for all (capture), else their codes, each between spaces (KeyHints). The frame's
		 * input is consumed then, and so is the release of a key pressed then.
		 */
		public static function frame(self:Object):void
		{
			var type:String = eventType();
			var delegate:Object = (def("scaleform.clik.managers.InputDelegate") as Object).getInstance();
			var flag:TextField = new TextField();
			flag.name = "uixlCapture";
			flag.visible = false;
			self.addChild(flag);
			var held:Object = {};
			delegate.addEventListener(type, function(e:Event):void {
				var i:Object = read(e);
				var key:String = i.pad + ":" + i.code;
				var on:Boolean = flag.text == "1" || (i.navCode && flag.text.indexOf(" " + i.navCode + " ") >= 0)
					|| (!i.pad && i.code > 0 && flag.text.indexOf(" " + i.code + " ") >= 0);
				if (!on && !held[key]) return;
				if (!i.up) held[key] = true;
				else if (held[key]) delete held[key];
				else forgetHeld();
				consume(e);
			}, false, 5000, false);
		}

		/**
		 * Caps Lock as far as UIXL knows: Scaleform's Keyboard.capsLock gives nothing, so its presses are counted while a
		 * capture() runs, from off. On before, or pressed while nothing captured: the wrong way round.
		 */
		public static function get capsLock():Boolean
		{
			return caps;
		}

		/**
		 * The character a key types (keyboard only, read() of the event), or null: letters (capital with Shift or
		 * capsLock, not both), digits, the number pad, space and minus (US layout). Space is " ", although its nav is
		 * PRESS: text entry checks char() before nav.
		 */
		public static function char(i:Object):String
		{
			if (!i || i.pad) return null;
			var code:int = i.code;
			if (code >= 65 && code <= 90) return String.fromCharCode(Boolean(i.shift) != caps ? code : code + 32);
			if (code >= 48 && code <= 57) return String.fromCharCode(code);
			if (code >= 96 && code <= 105) return String.fromCharCode(code - 48);
			if (code == 32) return " ";
			if (code == 189 || code == 109) return "-";
			return null;
		}

		/** the key is Backspace (keyboard) */
		public static function isBackspace(i:Object):Boolean
		{
			return i && !i.pad && i.code == 8;
		}

		/**
		 * fn() when the mouse is pressed anywhere outside d (to end an edit or close a popup). Returns a function that
		 * stops listening.
		 */
		public static function clickOutside(d:DisplayObject, fn:Function):Function
		{
			var stage:Object = d ? d.stage : null;
			if (!stage) return function():void {};
			var f:Function = function(e:MouseEvent):void {
				var t:DisplayObject = e.target as DisplayObject;
				if (t && (t == d || (d is DisplayObjectContainer && (d as DisplayObjectContainer).contains(t)))) return;
				safe(fn, e);
			};
			stage.addEventListener(MouseEvent.MOUSE_DOWN, f, false, 0, false);
			return function():void { stage.removeEventListener(MouseEvent.MOUSE_DOWN, f); };
		}

		/** the player uses the gamepad now (the game's InputManager, which also decides on the button hints) */
		public static function get isPad():Boolean
		{
			var m:Object = manager();
			return m != null && m.isGamepad() == true;
		}

		/**
		 * fn(pad:Boolean) now and whenever the player changes between gamepad and keyboard or mouse, as long as d is on
		 * the stage (also when d gets there later). Returns a function that stops it.
		 */
		public static function onDevice(d:DisplayObject, fn:Function):Function
		{
			var m:Object = null;
			var last:int = -1;
			var tell:Function = function(e:Event = null):void {
				var pad:Boolean = isPad;
				if (last == int(pad)) return;
				last = int(pad);
				try { fn(pad); } catch (err:*) { Log.report("Input.onDevice: the function failed: " + String(err), d); }
			};
			var on:Function = function(e:Event = null):void {
				if (m || !d.stage) return;
				m = manager();
				if (!m) return;
				m.addEventListener("controller_change", tell, false, 0, false);
				tell();
				// the manager starts as "gamepad" without an event when the menu sets itself up
				Frame.repeat(d, 3, function(n:int):Boolean { if (m) tell(); return m == null; });
			};
			var off:Function = function(e:Event = null):void {
				if (m) m.removeEventListener("controller_change", tell);
				m = null;
			};
			d.addEventListener(Event.ADDED_TO_STAGE, on, false, 0, false);
			d.addEventListener(Event.REMOVED_FROM_STAGE, off, false, 0, false);
			on();
			return function():void {
				off();
				d.removeEventListener(Event.ADDED_TO_STAGE, on);
				d.removeEventListener(Event.REMOVED_FROM_STAGE, off);
			};
		}

		// The game repeats a key by itself until it sees the release. A capture takes the release of a key that was already
		// down when it began, and without this the game would go on pressing that key.
		private static function forgetHeld():void
		{
			var m:Object = manager();
			if (m) m.reset();
		}

		private static var told:Event;           // the last event device() has seen
		private static var arrow:String;         // the D-pad was pressed: its arrow key follows, which is no keyboard

		// The game's InputManager tells gamepad and keyboard apart by the keys, which it does not get when they are taken
		// before it: without this isPad and the button hints would stay with the device used before. In a few UI files it
		// cannot be told
		private static function device(e:Event, i:Object):void
		{
			if (e == told || !i.down) return;
			told = e;
			if (i.pad) arrow = i.navCode && i.navCode.indexOf("dpad_") == 0 ? i.navCode.substr(5) : null;
			else if (arrow && i.nav == arrow)
			{
				arrow = null;
				return;
			}
			var m:Object = manager();
			if (m && "setControllerType" in m && m.isGamepad() != i.pad) m.setControllerType(i.pad);
		}

		private static function manager():Object
		{
			var c:Object = def("red.game.witcher3.managers.InputManager");
			return c ? c.getInstance() : null;
		}

		/** the event in one shape (see above); an event that is not an input event gives nav null and down false */
		public static function read(event:Object):Object
		{
			var out:Object = {nav: null, stick: null, navCode: null, code: 0, down: false, up: false, repeat: false, pad: false, shift: false};
			var d:Object = event ? event.details : null;
			if (!d) return out;
			var value:Object = def("scaleform.clik.constants.InputValue");
			var nav:Object = def("scaleform.clik.constants.NavigationCode");
			var n:String = d.navEquivalent ? String(d.navEquivalent) : null;
			out.navCode = n;
			if (n && n.indexOf(STICK) == 0) out.stick = n.substr(STICK.length).toLowerCase();
			out.code = int(d.code);
			// The game sets fromJoystick for the left stick alone; the buttons and the D-pad have codes of their own (KeyCode)
			out.pad = d.fromJoystick == true || (out.code >= 136 && out.code <= 151) || (out.code >= 201 && out.code <= 208) || out.code >= 1000;
			out.shift = d.shiftKey == true;
			if (value)
			{
				out.down = d.value == value.KEY_DOWN;
				out.up = d.value == value.KEY_UP;
				out.repeat = d.value == value.KEY_HOLD;
			}
			if (nav && n)
			{
				if (n == nav.LEFT) out.nav = LEFT;
				else if (n == nav.RIGHT) out.nav = RIGHT;
				else if (n == nav.UP) out.nav = UP;
				else if (n == nav.DOWN) out.nav = DOWN;
				else if (n == nav.GAMEPAD_A || n == nav.ENTER) out.nav = PRESS;
				else if (n == nav.GAMEPAD_B || n == nav.ESCAPE) out.nav = BACK;
			}
			if (!out.nav && !out.pad)
			{
				if (out.code == 13) out.nav = PRESS;
				else if (out.code == 27) out.nav = BACK;
			}
			return out;
		}

		/** the game does not act on the event any more (handled, no further listeners) */
		public static function consume(event:Object):void
		{
			if (!event) return;
			try { event.handled = true; } catch (e:*) {}
			if (event is Event) (event as Event).stopImmediatePropagation();
		}

		private static var caps:Boolean = false;

		private static function safe(fn:Function, e:Event):void
		{
			try { fn.length == 0 ? fn() : fn(e); } catch (err:*) { Log.report("Input: the function failed: " + String(err), e.target); }
		}

		internal static function eventType():String
		{
			var ie:Object = def("scaleform.clik.events.InputEvent");
			return ie ? String(ie.INPUT) : null;
		}

		private static var found:Object = {};

		internal static function def(name:String):Object
		{
			var c:Object = found[name];
			if (c == null) try { c = found[name] = getDefinitionByName(name); } catch (e:*) {}
			return c;
		}
	}
}
