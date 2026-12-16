package rtest
{
	import flash.display.BitmapData;
	import flash.display.MovieClip;
	import flash.display.Shape;
	import flash.display.Sprite;
	import red.core.events.GameEvent;
	import scaleform.clik.managers.InputDelegate;
	import flash.display.Stage;
	import flash.events.Event;
	import flash.events.MouseEvent;
	import flash.geom.Matrix;
	import flash.geom.Rectangle;
	import flash.text.TextField;
	import flash.text.TextFormat;
	import scaleform.clik.constants.InputValue;
	import scaleform.clik.constants.NavigationCode;
	import scaleform.clik.events.InputEvent;
	import uixl.Control;
	import uixl.Focus;
	import uixl.Input;
	import uixl.Pixel;
	import uixl.TextEntry;
	import uixl.Place;
	import uixl.Screen;
	import uixl.Text;
	import flash.text.TextField;
	import uixl.style.Game;

	/** The UI helpers of the runtime (Pixel, Place, Screen, Input, Control, Focus, style.Game) outside the game */
	public class Ui
	{
		private static var check:Function;
		private static var now:int;

		public static function run(root:Sprite, checkFn:Function):void
		{
			check = checkFn;
			var oldClock:Function = Control.clock;
			Control.clock = function():int { return now; };
			try
			{
				pixel(root);
				place(root);
				placeOwn(root);
				screen(root);
					control(root);
				focus(root);
				game(root);
				extras(root);
				captureKeys(root);
			}
			catch (e:*)
			{
				check("ui cases ran", false, String(e));
			}
			Control.clock = oldClock;
			entry(root);    // last: its captures go on until the keys are let go
		}

		private static function scaled(root:Sprite, sx:Number, sy:Number, x:Number, y:Number):Sprite
		{
			var c:Sprite = new Sprite();
			c.scaleX = sx;
			c.scaleY = sy;
			c.x = x;
			c.y = y;
			root.addChild(c);
			return c;
		}

		private static function pixel(root:Sprite):void
		{
			var box:Sprite = scaled(root, 1.5, 2, 0.3, 0.4);
			var d:Sprite = new Sprite();
			box.addChild(d);
			var px:Pixel = Pixel.of(d);
			check("Pixel.of", Math.abs(px.kx - 1.5) < 1e-9 && Math.abs(px.ky - 2) < 1e-9 && px.w(10) == 15 && px.h(10) == 20
				&& px.lineX(0.1) == 1, px.kx + " " + px.ky + " " + px.w(10) + " " + px.h(10));
			var off:Pixel = Pixel.of(new Sprite());
			check("Pixel.of off stage", off.kx == 1 && off.ky == 1, off.kx + " " + off.ky);
			d.x = 0.5;
			d.y = 0.3;
			Pixel.snap(d);
			// Flash keeps positions in twips (1/20 unit): whole pixels within that
			var gx:Number = 0.3 + d.x * 1.5;
			var gy:Number = 0.4 + d.y * 2;
			check("Pixel.snap", Math.abs(gx - Math.round(gx)) < 0.1 && Math.abs(gy - Math.round(gy)) < 0.1, gx + " " + gy);
			d.graphics.clear();
			px.frame(d.graphics, 0, 0, 30, 20, 2, 0xFF0000);
			var b:Rectangle = d.getBounds(d);
			check("Pixel.frame size", Math.abs(b.width - 20) < 1e-6 && Math.abs(b.height - 10) < 1e-6, b.toString());
			box.rotation = 90;
			px = Pixel.of(d);
			check("Pixel.of turned", Math.abs(px.kx - 1.5) < 0.001 && Math.abs(px.ky - 2) < 0.001, px.kx + " " + px.ky);
			d.x = 0.5;
			d.y = 0.3;
			Pixel.snap(d);
			gx = 0.3 - d.y * 2;
			gy = 0.4 + d.x * 1.5;
			check("Pixel.snap turned", Math.abs(gx - Math.round(gx)) < 0.1 && Math.abs(gy - Math.round(gy)) < 0.1, gx + " " + gy);
			box.rotation = 0;
			var scales:Array = [];
			var stop:Function = Pixel.keep(d, function(p:Pixel):void { scales.push(p.kx); });
			box.scaleX = 1.8;
			root.stage.dispatchEvent(new Event(Event.ENTER_FRAME));   // changed: waits until it stands still
			var moving:int = scales.length;
			root.stage.dispatchEvent(new Event(Event.ENTER_FRAME));
			root.stage.dispatchEvent(new Event(Event.ENTER_FRAME));
			box.scaleX = 6;                                           // more than a quarter off: at once
			root.stage.dispatchEvent(new Event(Event.ENTER_FRAME));
			stop();
			box.scaleX = 12;
			root.stage.dispatchEvent(new Event(Event.ENTER_FRAME));
			root.stage.dispatchEvent(new Event(Event.ENTER_FRAME));
			check("Pixel.keep", moving == 1 && scales.length == 3 && Math.abs(scales[1] - 1.8) < 0.001 && Math.abs(scales[2] - 6) < 0.001, moving + " " + scales.join());
			root.removeChild(box);
		}

		private static function frame(root:Sprite):void { root.stage.dispatchEvent(new Event(Event.ENTER_FRAME)); }

		private static function place(root:Sprite):void
		{
			var box:Sprite = scaled(root, 1, 1, 0, 0);
			var ref:Sprite = new Sprite();
			ref.x = 10;
			ref.y = 5;
			var shown:Sprite = new Sprite();
			shown.graphics.beginFill(0);
			shown.graphics.drawRect(0, 0, 20, 8);
			shown.graphics.endFill();
			var hidden:Sprite = new Sprite();
			hidden.graphics.beginFill(0);
			hidden.graphics.drawRect(0, 0, 20, 40);
			hidden.graphics.endFill();
			hidden.visible = false;
			ref.addChild(shown);
			ref.addChild(hidden);
			box.addChild(ref);
			var r:Rectangle = Place.bounds(ref, box);
			check("Place.bounds visible only", r && r.x == 10 && r.y == 5 && r.width == 20 && r.height == 8, String(r));
			var d:Sprite = new Sprite();
			d.graphics.beginFill(0);
			d.graphics.drawRect(0, 0, 6, 4);
			d.graphics.endFill();
			d.x = 3;
			box.addChild(d);
			var ok:Boolean = Place.below(d, ref, 2);
			check("Place.below keeps x", ok && d.x == 3 && d.y == 15, ok + " " + d.x + " " + d.y);
			var two:Sprite = new Sprite();
			two.graphics.beginFill(0);
			two.graphics.drawRect(0, 0, 10, 20);
			two.graphics.endFill();
			two.x = 50;
			box.addChild(two);
			r = Place.bounds([ref, two, hidden, null], box);
			ok = Place.below(d, [ref, two], 2, Place.CENTRE);
			check("Place with several", r && r.x == 10 && r.y == 0 && r.width == 50 && r.height == 20 && ok && d.x == 32 && d.y == 22,
				r + " " + d.x + " " + d.y);
			check("Place with several, none shown", Place.bounds([hidden], box) == null && Place.bounds([], box) == null, "");
			box.removeChild(two);
			Place.rightOf(d, ref, 1, Place.CENTRE);
			check("Place.rightOf centre", d.x == 31 && d.y == 7, d.x + " " + d.y);
			ref.visible = false;
			check("Place.below nothing shown", !Place.below(d, ref, 2) && d.x == 31, d.x + " " + d.y);
			ref.visible = true;
			var m:Sprite = new Sprite();
			m.graphics.beginFill(0);
			m.graphics.drawRect(5, 2, 40, 40);
			m.graphics.endFill();
			ref.addChild(m);
			shown.mask = m;
			r = Place.bounds(ref, box, false, false, true);
			check("Place.bounds masked", r && r.x == 15 && r.y == 7 && r.width == 15 && r.height == 6, String(r));
			shown.mask = null;
			ref.removeChild(m);
			var says:Array = [];
			d.x = 3;
			var stop:Function = Place.follow(d, ref, Place.BELOW, 2, {onShown: function(s:Boolean):void { says.push(s); }});
			var at:Array = [d.y];
			ref.y = 30;
			frame(root);
			at.push(d.y);
			ref.scaleY = 2;
			frame(root);
			at.push(d.y);
			ref.visible = false;
			frame(root);
			ref.visible = true;
			frame(root);
			stop();
			ref.y = 60;
			frame(root);
			at.push(d.y);
			var own:Sprite = new Sprite();
			own.graphics.beginFill(0);
			own.graphics.drawRect(-10, -4, 60, 20);
			own.graphics.endFill();
			var gone:Shape = new Shape();
			gone.graphics.beginFill(0);
			gone.graphics.drawRect(0, 0, 300, 300);
			gone.graphics.endFill();
			gone.x = -100;
			gone.visible = false;
			own.addChild(gone);
			box.addChild(own);
			ref.scaleY = 1;
			r = Place.bounds(ref, box);
			Place.below(own, ref, 2, Place.START);
			check("Place: own drawing and a hidden child", own.x == r.x + 10 && own.y == r.bottom + 6 && gone.x == -100, own.x + " " + own.y + " " + r);
			check("Place.follow", at.join() == "15,40,48,48" && d.x == 3 && says.join() == "true,false,true", at.join() + " " + says.join());
			root.removeChild(box);
		}

		private static function entry(root:Sprite):void
		{
			var box:Sprite = scaled(root, 1, 1, 0, 0);
			var f:TextField = new TextField();
			f.width = 200;
			f.height = 20;
			f.text = "old";
			box.addChild(f);
			var log:Array = [];
			var vk:Function = function(code:int):String { return String.fromCharCode(0xE000 + code); };
			var done:Function = function(t:String, ok:Boolean):void { log.push(t + ":" + ok); };
			var e:TextEntry = TextEntry.start(f, {max: 6, allow: function(c:String):Boolean { return c != "x"; },
				onChange: function(t:String):void { log.push(t); }, onDone: done});
			e.type("a\u00E4xbc");                              // replaces the selected old text; x is not allowed
			e.type(vk(37) + vk(8));                          // Left, Backspace: deletes b
			e.type(vk(35) + vk(37 + 0x100) + "Z");           // End, Shift+Left, Z: replaces c
			e.type("123456");                                  // up to max
			var full:String = e.text;
			e.type(vk(8 + 0x200) + "hi" + vk(13) + "lost");  // Ctrl+Backspace, Enter
			var taken:String = f.text;
			e = TextEntry.start(f, {text: "new", onDone: done});
			e.type("q" + vk(27));
			check("TextEntry", full == "a\u00E4Z123" && taken == "hi" && f.text == "hi" && TextEntry.current == null && box.numChildren == 1
				&& log.join() == "a\u00E4bc,a\u00E4c,a\u00E4Z,a\u00E4Z123,hi:true,hi:false", full + " " + taken + " " + f.text + " " + log.join());
			e = TextEntry.start(f);
			for (var i:int = 0; i < 80; i++) e.type("w");
			check("TextEntry longer than the field", e.text.length == 80 && f.text.length < 80 && f.textWidth <= 200, f.text.length + " " + f.textWidth);
			e.end(false);
			// a field in a Control, drawn as Game.button, from a click that is still on its way to the stage
			var s:Sprite = new Sprite();
			box.addChild(s);
			s.addChild(f);
			f.x = 50;
			var c:Control = new Control(s, function(c:Control):void { Game.button(c, 300, 42, {label: f, text: "name"}); });
			e = TextEntry.start(f, {text: "ab"});
			s.dispatchEvent(new MouseEvent(MouseEvent.MOUSE_DOWN, true));
			var begun:Boolean = TextEntry.current == e && e.anchor == 0 && e.caret == 2;
			c.redraw();
			var kept:String = f.text;
			frame(root);
			s.dispatchEvent(new MouseEvent(MouseEvent.MOUSE_DOWN, true));
			var inside:Boolean = TextEntry.current == e;
			box.dispatchEvent(new MouseEvent(MouseEvent.MOUSE_DOWN, true));
			var outside:Boolean = TextEntry.current == null || f.mouseX >= 0;
			e.end(true);
			c.redraw();
			check("TextEntry in a Control", begun && kept == "ab" && inside && outside && f.text == "name",
				begun + " " + kept + " " + inside + " " + outside + " " + f.text);
			s.removeChild(f);
			box.addChild(f);
			f.x = 0;
			f.text = "hi";
			e = TextEntry.start(f);
			root.removeChild(box);
			check("TextEntry removed", TextEntry.current == null && f.text == "hi", f.text);
		}

		private static function screen(root:Sprite):void
		{
			var box:Sprite = scaled(root, 0.5, 0.5, 8, 0);
			var r:Rectangle = Screen.bounds(box);
			var st:Stage = root.stage;
			var want:Rectangle = new Rectangle(-16, 0, st.stageWidth * 2, st.stageHeight * 2);
			check("Screen.bounds", r && r.equals(want), String(r) + " want " + want);
			var calls:int = 0;
			var stop:Function = Screen.onResize(box, function(d:Object):void { calls++; });
			stop();
			check("Screen.onResize calls once on the stage", calls == 1, String(calls));
			root.removeChild(box);
		}

		private static function control(root:Sprite):void
		{
			var log:Array = [];
			var draws:int = 0;
			var c:Control = new Control(new Sprite(), function(c:Control):void { draws++; });
			c.onClick = function(c:Control):void { log.push("click"); };
			c.onHold = function(c:Control):void { log.push("hold"); };
			c.holdMs = 1000;
			now = 0;
			c.pressStart();
			now = 100;
			c.pressEnd(true);
			now = 1000;
			c.pressStart();
			now = 1500;
			c.tick();
			var half:Number = c.holdProgress();
			now = 2100;
			c.tick();
			c.tick();
			c.pressEnd(true);
			now = 3000;
			c.pressStart();
			now = 3500;
			c.pressEnd(true);   // given up: past clickMs, before holdMs
			c.pressStart();
			c.pressEnd(false);  // let go outside
			c.disabled = true;
			var started:Boolean = c.pressStart();
			check("Control click, hold, given up", log.join() == "click,hold" && Math.abs(half - 0.5) < 1e-9 && !started && draws > 5,
				log.join() + " half " + half + " started " + started + " draws " + draws);
			var plain:Control = new Control(new Sprite());
			var clicks:int = 0;
			plain.onClick = function(c:Control):void { clicks++; };
			now = 0;
			plain.pressStart();
			now = 5000;
			plain.pressEnd(true);
			check("Control without onHold: a long press clicks", clicks == 1, String(clicks));
		}

		private static function key(st:Stage, nav:String, value:String):void
		{
			st.dispatchEvent(new InputEvent(InputEvent.INPUT, {navEquivalent: nav, value: value, code: 0, fromJoystick: true}));
		}

		private static function focus(root:Sprite):void
		{
			var st:Stage = root.stage;
			var log:Array = [];
			var items:Array = [];
			for (var i:int = 0; i < 4; i++)
			{
				var s:Sprite = new Sprite();
				root.addChild(s);
				var c:Control = new Control(s);
				c.data = i;
				c.onClick = function(c:Control):void { log.push("click" + c.data); };
				items.push(c);
			}
			(items[2] as Control).disabled = true;
			var f:Focus = new Focus(items, 0);
			f.onLeave = function(f:Focus, how:String):void { log.push("leave:" + how); };
			var passed:int = 0;
			var game:Function = function(e:Object):void { passed++; };
			st.addEventListener(InputEvent.INPUT, game, false, 0, false);
			f.enter();
			var first:Boolean = f.index == 0 && (items[0] as Control).focused;
			key(st, NavigationCode.RIGHT, InputValue.KEY_DOWN);
			key(st, NavigationCode.RIGHT, InputValue.KEY_DOWN);   // skips the disabled one
			var third:int = f.index;
			key(st, NavigationCode.RIGHT, InputValue.KEY_DOWN);   // edge: stays (right does not leave)
			now = 0;
			key(st, NavigationCode.GAMEPAD_A, InputValue.KEY_DOWN);
			key(st, NavigationCode.GAMEPAD_A, InputValue.KEY_UP);
			key(st, "tab", InputValue.KEY_DOWN);                  // not the group's: passes to the game
			key(st, NavigationCode.UP, InputValue.KEY_DOWN);      // edge: leaves up
			var left:Boolean = !f.active && !(items[3] as Control).focused;
			key(st, NavigationCode.LEFT, InputValue.KEY_DOWN);    // no longer the group's
			st.removeEventListener(InputEvent.INPUT, game);
			check("Focus row, skip, press, leave", first && third == 3 && left && log.join() == "click3,leave:up" && passed == 2,
				"first " + first + " third " + third + " left " + left + " log " + log.join() + " passed " + passed);
			var g:Focus = new Focus(items, 2);
			check("Focus grid step", g.step(0, Input.DOWN) == -1 && g.step(1, Input.DOWN) == 3 && g.step(3, Input.UP) == 1
				&& g.step(1, Input.LEFT) == 0, g.step(0, Input.DOWN) + " " + g.step(1, Input.DOWN) + " " + g.step(3, Input.UP));
			// join: a list of three that moves on "down", in a menu that counts what is left over for it
			var module:MovieClip = new MovieClip();
			module.dataBindingKey = "test";
			module.focused = 1;
			var list:MovieClip = new MovieClip();
			module.addChild(list);
			root.addChild(module);
			var lists:Function = function(e:Object):void {
				if (e.details.navEquivalent == NavigationCode.DOWN && list.selectedIndex < 2) { list.selectedIndex++; e.handled = true; }
			};
			var menu:int = 0;
			var menus:Function = function(e:Object):void { if (!e.handled) menu++; };
			st.addEventListener(InputEvent.INPUT, lists, false, 0, false);
			st.addEventListener(InputEvent.INPUT, menus, false, -10, false);
			list.selectedIndex = 1;
			var part:Function = Focus.join(list, Input.DOWN, f, {at: 1});
			var said:Array = [];
			var press:Function = function(nav:String):void {
				key(st, nav, InputValue.KEY_DOWN);
				said.push(list.selectedIndex + "/" + f.index + "/" + menu);
			};
			press(NavigationCode.DOWN);      // moves in the list
			press(NavigationCode.UP);        // not the direction: the menu's
			press(NavigationCode.DOWN);      // the edge: the group, the list without a selection
			press(NavigationCode.DOWN);      // not left in that direction
			press(NavigationCode.UP);        // back to the list
			module.focused = 0;
			press(NavigationCode.DOWN);      // the module has not the focus: the menu's
			module.focused = 1;
			part();
			press(NavigationCode.DOWN);
			// the D-pad, as the game sends it: dpad_... and then the arrow key. One press is one step
			part = Focus.join(list, Input.DOWN, f);
			press("dpad_down");
			press("down");
			press("dpad_right");
			press("right");
			press("dpad_up");
			press("up");
			part();
			// a list that goes on at its other end: edge is asked before the list moves
			part = Focus.join(list, Input.UP, f, {edge: function(l:Object):Boolean { return l.selectedIndex == 0; }});
			list.selectedIndex = 1;
			key(st, "up", InputValue.KEY_DOWN);
			var stays:Boolean = !f.active;
			list.selectedIndex = 0;
			var entered:Array = [];
			f.onEnter = function(f:Focus):void { entered.push(f.index + "/" + list.selectedIndex); f.set(3); };
			key(st, "up", InputValue.KEY_DOWN);
			check("Focus.onEnter", entered.join() == "0/-1" && f.index == 3, entered.join() + " " + f.index);
			f.onEnter = null;
			var parked:int = list.selectedIndex;
			list.selectedIndex = 2;          // the game fills the list again
			frame(root);
			check("Focus.join: the list stays without a selection", parked == -1 && list.selectedIndex == -1, parked + " " + list.selectedIndex);
			check("Focus.join: edge", stays && f.active && list.selectedIndex == -1, stays + " " + f.active + " " + list.selectedIndex);
			f.leave();
			check("Focus.join: edge, back", list.selectedIndex == 0, String(list.selectedIndex));
			part();
			list.selectedIndex = 2;
			// the arrow that left the group, still held: nothing for the game before it is pressed again
			f.enter(0);
			press("up");
			var atLeave:int = menu;
			key(st, "up", InputValue.KEY_HOLD);
			key(st, "up", InputValue.KEY_UP);
			check("Focus: the arrow that left is used up until its release", !f.active && menu == atLeave, menu + ", was " + atLeave);
			key(st, "up", InputValue.KEY_HOLD);
			check("Focus: after the release the game has the arrow again", menu == atLeave + 1, menu + ", was " + atLeave);
			said.pop();
			st.removeEventListener(InputEvent.INPUT, lists);
			st.removeEventListener(InputEvent.INPUT, menus);
			root.removeChild(module);
			check("Focus.join", said.join(" ") == "2/-1/0 2/-1/1 -1/1/1 -1/1/1 2/-1/1 2/-1/2 2/-1/3 2/-1/4 -1/0/4 -1/0/4 -1/1/4 -1/1/4 2/-1/4", said.join(" "));
			for each (var it:Control in items) root.removeChild(it.sprite);
		}

		private static function game(root:Sprite):void
		{
			var box:Sprite = scaled(root, 1.5, 1.5, 0, 0);
			var s:Sprite = new Sprite();
			box.addChild(s);
			var c:Control = new Control(s, Game.slotDraw(40, 20));
			var b:Rectangle = s.getBounds(s);
			check("Game.slotDraw size", Math.abs(b.width - 40) < 0.06 && Math.abs(b.height - 20) < 0.06, b.toString());
			c.hover = true;
			c.redraw();
			b = s.getBounds(s);
			check("Game.slotDraw marker", s.numChildren == 1 && Math.abs(b.width - 52) < 0.06 && Math.abs(b.height - 32) < 0.06, b.toString());
			s = new Sprite();
			box.addChild(s);
			var px:Pixel = Pixel.of(s);
			Game.band(s.graphics, px, 0, 0, px.w(60), px.h(30));
			b = s.getBounds(s);
			check("Game.band size", Math.abs(b.width - 60) < 1e-6 && Math.abs(b.height - 30) < 1e-6, b.toString());
			var lbl:TextField = new TextField();
			var bs:Sprite = new Sprite();
			bs.addChild(lbl);
			box.addChild(bs);
			var bc:Control = new Control(bs);
			bc.disabled = true;
			var hs:Sprite = new Sprite();
			box.addChild(hs);
			var hc:Control = new Control(hs, function(c:Control):void { Game.button(c, 40, 20); });
			var none:int = hs.numChildren;
			hc.focused = true;
			hc.redraw();
			var shown:Number = hs.numChildren == 1 ? hs.getChildAt(0).alpha : 0;
			hc.focused = false;
			hc.redraw();
			var hb:Rectangle = hs.getBounds(hs);
			check("Game.button marker", none == 0 && shown > 0.3 && Math.abs(hb.width - 40) < 0.06 && Math.abs(hb.height - 20) < 0.06, none + " " + shown + " " + hb);
			Game.button(bc, 40, 20, {label: lbl, text: "Save", editing: true});
			var bb:Rectangle = bs.getBounds(bs);
			check("Game.button", lbl.text == "Save_" && lbl.textColor == Game.BUTTON_TEXT && bs.alpha < 0.5 && Math.abs(bb.width - 40) < 0.06,
				lbl.text + " " + lbl.textColor + " " + bs.alpha + " " + bb);
			root.removeChild(box);
			bandPixels();
			slotPixels();
			textLike();
		}

		// the slot against the game's shape 614 at three scales: where the lines begin and end from the edge inwards (0, 1.1,
		// 2.44 and 3.54 units), the steps 6.22 units from the edge, every corner the same, and when selected the marker covers nothing but the frame's outer line (at the corners)
		private static function slotPixels():void
		{
			for each (var k:Number in [1, 4 / 3, 2])
			{
				var px:Pixel = new Pixel(k, k);
				var W:int = px.w(60);
				var H:int = px.h(40);
				var bmp:BitmapData = slotAt(px, W, H, null);
				var sel:BitmapData = slotAt(px, W, H, {active: true});
				var edges:Array = [];
				var on:Boolean = false;
				var x:int;
				var y:int;
				for (x = 0; x < W / 2; x++)
				{
					var line:Boolean = (bmp.getPixel32(x, H / 2) >>> 24) == 0xFF;
					if (line != on) edges.push(x);
					on = line;
				}
				var ok:Boolean = edges.length == 4;
				var want:Array = [0, 1.1, 2.44, 3.54];
				for (var i:int = 0; ok && i < 4; i++) ok = Math.abs(edges[i] - want[i] * k) <= 0.81;
				var c:int = px.w(6.22);
				ok = ok && (bmp.getPixel32(c, c) & 0xFFFFFF) == 0x212121 && bmp.getPixel32(c - 1, c - 1) >>> 24 == 0;
				var asym:int = 0;
				for (y = 0; y < H; y++)
					for (x = 0; x < W; x++)
						if (bmp.getPixel32(x, y) != bmp.getPixel32(W - 1 - x, y) || bmp.getPixel32(x, y) != bmp.getPixel32(x, H - 1 - y)
							|| (sel.getPixel32(x, y) != bmp.getPixel32(x, y) && (sel.getPixel32(x, y) != 0xFFFFFFFF || (bmp.getPixel32(x, y) & 0xFFFFFF) != 0x45362D))) asym++;
				ok = ok && (bmp.getPixel32(0, H / 2) & 0xFFFFFF) == 0x45362D;
				check("Game.slot at scale " + k.toFixed(2), ok && asym == 0, "edges " + edges + ", differing " + asym);
			}
		}

		private static function slotAt(px:Pixel, W:int, H:int, state:Object):BitmapData
		{
			var s:Sprite = new Sprite();
			Game.slot(s.graphics, px, W, H, state);
			var bmp:BitmapData = new BitmapData(W, H, true, 0);
			bmp.draw(s, new Matrix(px.kx, 0, 0, px.ky));
			return bmp;
		}

		// the band at scale 1, pixel by pixel, against the values of the game's shape 812 (line 1, inner line 2 from the
		// edge, steps to 6): no gaps or missing corners (even-odd), the same in all four corners
		private static function bandPixels():void
		{
			var s:Sprite = new Sprite();
			var W:int = 40;
			var H:int = 24;
			Game.band(s.graphics, new Pixel(1, 1), 0, 0, W, H);
			var bmp:BitmapData = new BitmapData(W, H, true, 0);
			bmp.draw(s);
			var line:uint = Game.BAND_LINE;
			var want:Array = [[0, 0, true], [W - 1, H - 1, true], [10, 2, true], [2, 10, true], [6, 4, true], [3, 6, true],
				[6, 6, true], [1, 1, false], [4, 4, false], [3, 3, false], [10, 1, false], [20, 12, false], [7, 3, false]];
			var bad:Array = [];
			for each (var p:Array in want)
			{
				var isLine:Boolean = (bmp.getPixel32(p[0], p[1]) & 0xFFFFFF) == line && (bmp.getPixel32(p[0], p[1]) >>> 24) == 0xFF;
				if (isLine != p[2]) bad.push(p[0] + "," + p[1] + " " + bmp.getPixel32(p[0], p[1]).toString(16));
			}
			var asym:int = 0;
			for (var y:int = 0; y < H; y++)
				for (var x:int = 0; x < W; x++)
					if (bmp.getPixel32(x, y) != bmp.getPixel32(W - 1 - x, y) || bmp.getPixel32(x, y) != bmp.getPixel32(x, H - 1 - y))
						asym++;
			check("Game.band pixels", bad.length == 0 && asym == 0, "wrong: " + bad.join("; ") + " asymmetric: " + asym);

			var f:Sprite = new Sprite();
			new Pixel(1, 1).frameXY(f.graphics, 0, 0, 20, 10, 3, 1, 0xFF0000);
			bmp = new BitmapData(20, 10, true, 0);
			bmp.draw(f);
			var red:Function = function(x:int, y:int):Boolean { return bmp.getPixel32(x, y) == 0xFFFF0000; };
			check("Pixel.frameXY", red(2, 5) && !red(3, 5) && red(17, 5) && !red(16, 5) && red(10, 0) && !red(10, 1)
				&& red(10, 9) && !red(10, 8), "");
		}

		private static function textLike():void
		{
			var model:TextField = new TextField();
			var mf:TextFormat = new TextFormat("_sans", 17, 0x123456);
			model.defaultTextFormat = mf;
			model.text = "model";
			var t:TextField = new TextField();
			var fmt:TextFormat = Game.textLike(t, model, {leading: 0, align: "center", color: 0xABCDEF});
			check("Game.textLike", fmt.size == 17 && fmt.leading == 0 && fmt.align == "center" && uint(fmt.color) == 0xABCDEF
				&& uint(t.defaultTextFormat.color) == 0xABCDEF, fmt.size + " " + fmt.leading + " " + fmt.align + " " + fmt.color);
		}

		// d placed while hidden, with a hidden child far above: placed by its own drawing, the hidden child left out
		private static function placeOwn(root:Sprite):void
		{
			var box:Sprite = scaled(root, 1, 1, 0, 0);
			var ref:Sprite = new Sprite();
			ref.graphics.beginFill(0);
			ref.graphics.drawRect(0, 0, 20, 10);
			ref.graphics.endFill();
			box.addChild(ref);
			var d:Sprite = new Sprite();
			d.graphics.beginFill(0);
			d.graphics.drawRect(0, -3, 6, 4);
			d.graphics.endFill();
			var far:Sprite = new Sprite();
			far.graphics.beginFill(0);
			far.graphics.drawRect(0, -50, 6, 4);
			far.graphics.endFill();
			far.visible = false;
			d.addChild(far);
			var shownChild:Sprite = new Sprite();
			shownChild.graphics.beginFill(0);
			shownChild.graphics.drawRect(0, -3, 6, 4);
			shownChild.graphics.endFill();
			d.addChild(shownChild);
			d.visible = false;
			box.addChild(d);
			var ok:Boolean = Place.below(d, ref, 2);
			check("Place.below own bounds", ok && d.y == 15, ok + " " + d.y + " (want 15: 10 + 2 + 3)");
			root.removeChild(box);
		}

		// Input.capture: consumes before the game's listener on the delegate, counts Caps Lock, tells the menu's script
		// (OnUixlCapture), and stop() waits for the release of keys pressed during the capture
		private static function captureKeys(root:Sprite):void
		{
			var st:Stage = root.stage;
			var delegate:InputDelegate = InputDelegate.getInstance();
			delegate.stage = st;
			var told:Array = [];
			var onCall:Function = function(e:GameEvent):void { if (e.eventName == "OnUixlCapture") told.push(e.eventArgs[0]); };
			st.addEventListener(GameEvent.CALL, onCall, false, 0, false);
			var got:Array = [];
			var gameFn:Function = function(e:InputEvent):void { got.push(e.details.code + " " + e.details.value); };
			delegate.addEventListener(InputEvent.INPUT, gameFn, false, 0, false);
			var press:Function = function(code:int, value:String):void {
				delegate.dispatchEvent(new InputEvent(InputEvent.INPUT, {type: "key", code: code, value: value, fromJoystick: false}));
			};
			var seen:Array = [];
			var stop:Function = Input.capture(function(e:Object):void { seen.push(Input.read(e)); Input.consume(e); });
			check("Input.capture tells the menu's script", told.join() == "true", told.join());
			press(32, InputValue.KEY_DOWN);
			press(32, InputValue.KEY_UP);
			check("Input.capture consumes before the game", got.length == 0 && seen.length == 2, got.join(", ") + " / " + seen.length);
			var caps:Boolean = Input.capsLock;
			press(20, InputValue.KEY_DOWN);
			press(20, InputValue.KEY_UP);
			press(65, InputValue.KEY_DOWN);
			check("Input.capsLock counts Caps Lock while capturing", Input.capsLock == !caps && Input.char(seen[4]) == (caps ? "a" : "A"),
				Input.capsLock + " " + Input.char(seen[4]));
			press(65, InputValue.KEY_UP);
			press(20, InputValue.KEY_DOWN);
			press(20, InputValue.KEY_UP);
			press(27, InputValue.KEY_DOWN);          // Escape ends the name: stop() waits for its release
			seen.length = 0;
			stop();
			press(27, InputValue.KEY_HOLD);
			check("Input.capture stop() waits for the release", got.length == 0 && seen.length == 0 && told.join() == "true",
				got.join(", ") + " / " + seen.length + " / " + told.join());
			press(27, InputValue.KEY_UP);
			press(66, InputValue.KEY_DOWN);
			check("Input.capture ends with the release", got.join(", ") == "66 " + InputValue.KEY_DOWN && seen.length == 0 && told.join() == "true,false"
				&& Input.capsLock == caps, got.join(", ") + " / " + told.join());
			var stop2:Function = Input.capture(function(e:Object):void { Input.consume(e); });
			press(13, InputValue.KEY_DOWN);
			stop2(true);
			got.length = 0;
			press(13, InputValue.KEY_UP);
			check("Input.capture stop(true) ends at once", got.length == 1 && told.join() == "true,false,true,false", got.join(", ") + " / " + told.join());
			// Input.frame: the glossary's frame, whose field the script sets while a menu in it captures
			var frame:Sprite = new Sprite();
			Input.frame(frame);
			var flag:TextField = frame.getChildByName("uixlCapture") as TextField;
			got.length = 0;
			press(137, InputValue.KEY_DOWN);
			press(137, InputValue.KEY_UP);
			check("Input.frame leaves the keys without a capture", got.length == 2, got.join(", "));
			got.length = 0;
			flag.text = "1";
			press(137, InputValue.KEY_DOWN);
			flag.text = "";
			press(137, InputValue.KEY_HOLD);
			press(137, InputValue.KEY_UP);
			check("Input.frame consumes while captured, with the release", got.length == 0, got.join(", "));
			press(137, InputValue.KEY_DOWN);
			check("Input.frame ends", got.length == 1, got.join(", "));
			delegate.removeEventListener(InputEvent.INPUT, gameFn);
			st.removeEventListener(GameEvent.CALL, onCall);
		}

		private static function extras(root:Sprite):void
		{
			var i:Object = Input.read({details: {code: 65, value: InputValue.KEY_DOWN, shiftKey: true, fromJoystick: false}});
			var a:Object = Input.read({details: {code: 136, navEquivalent: NavigationCode.GAMEPAD_A, value: InputValue.KEY_DOWN, fromJoystick: false}});
			check("Input.read: a gamepad button", a.pad && a.nav == Input.PRESS && Input.char(a) == null, a.pad + " " + a.nav);
			var j:Object = Input.read({details: {code: 98, value: InputValue.KEY_DOWN, fromJoystick: false}});
			check("Input.char", Input.char(i) == "A" && Input.char(j) == "2" && Input.char({code: 32}) == " " && Input.char({code: 65, pad: true}) == null
				&& Input.isBackspace({code: 8, pad: false}), Input.char(i) + " " + Input.char(j));
			var top:Sprite = new Sprite();
			var mid:Sprite = new Sprite();
			var leaf:Sprite = new Sprite();
			leaf.graphics.beginFill(0);
			leaf.graphics.drawRect(0, 0, 10, 10);
			leaf.graphics.endFill();
			top.addChild(mid);
			mid.addChild(leaf);
			root.addChild(top);
			top.alpha = 0;
			var fadeOk:Boolean = Place.bounds(top, root) == null && Place.bounds(top, root, false, true) != null && Place.visibleIn(leaf, top);
			mid.visible = false;
			check("Place fading, visibleIn", fadeOk && !Place.visibleIn(leaf, top), String(fadeOk));
			root.removeChild(top);
			var f:TextField = new TextField();
			f.width = 40;
			f.text = "a long name for a button";
			Text.fit(f, 20, 8);
			check("Text.fit", int(f.getTextFormat().size) < 20 && int(f.getTextFormat().size) >= 8, String(f.getTextFormat().size));
			var c:Control = new Control(new Sprite());
			var right:int = 0;
			var over:Array = [];
			c.onRightClick = function(c:Control):void { right++; };
			c.onHover = function(c:Control, on:Boolean):void { over.push(on); };
			var down:MouseEvent = new MouseEvent(MouseEvent.MOUSE_DOWN);
			var o:Object = down;
			c.sprite.dispatchEvent(new MouseEvent(MouseEvent.ROLL_OVER));
			c.sprite.dispatchEvent(new MouseEvent(MouseEvent.ROLL_OUT));
			check("Control onHover", over.join() == "true,false", over.join());
		}
	}
}
