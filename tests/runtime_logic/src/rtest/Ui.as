package rtest
{
	import flash.display.BitmapData;
	import flash.display.Sprite;
	import red.core.events.GameEvent;
	import scaleform.clik.managers.InputDelegate;
	import flash.display.Stage;
	import flash.events.MouseEvent;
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
			root.removeChild(box);
		}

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
			Place.rightOf(d, ref, 1, Place.CENTRE);
			check("Place.rightOf centre", d.x == 31 && d.y == 7, d.x + " " + d.y);
			ref.visible = false;
			check("Place.below nothing shown", !Place.below(d, ref, 2) && d.x == 31, d.x + " " + d.y);
			root.removeChild(box);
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
			for each (var it:Control in items) root.removeChild(it.sprite);
		}

		private static function game(root:Sprite):void
		{
			var box:Sprite = scaled(root, 1.5, 1.5, 0, 0);
			var s:Sprite = new Sprite();
			box.addChild(s);
			var c:Control = new Control(s, Game.slotDraw(40, 20));
			c.hover = true;
			c.redraw();
			var b:Rectangle = s.getBounds(s);
			check("Game.slotDraw size", Math.abs(b.width - 40) < 0.06 && Math.abs(b.height - 20) < 0.06, b.toString());
			var px:Pixel = Pixel.of(s);
			s.graphics.clear();
			Game.band(s.graphics, px, 0, 0, px.w(60), px.h(30));
			b = s.getBounds(s);
			check("Game.band size", Math.abs(b.width - 60) < 1e-6 && Math.abs(b.height - 30) < 1e-6, b.toString());
			var lbl:TextField = new TextField();
			var bs:Sprite = new Sprite();
			bs.addChild(lbl);
			box.addChild(bs);
			var bc:Control = new Control(bs);
			bc.disabled = true;
			Game.button(bc, 40, 20, {label: lbl, text: "Save", editing: true});
			var bb:Rectangle = bs.getBounds(bs);
			check("Game.button", lbl.text == "Save_" && lbl.textColor == Game.BUTTON_TEXT && bs.alpha < 0.5 && Math.abs(bb.width - 40) < 0.06,
				lbl.text + " " + lbl.textColor + " " + bs.alpha + " " + bb);
			root.removeChild(box);
			bandPixels();
			textLike();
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
			delegate.removeEventListener(InputEvent.INPUT, gameFn);
			st.removeEventListener(GameEvent.CALL, onCall);
		}

		private static function extras(root:Sprite):void
		{
			var i:Object = Input.read({details: {code: 65, value: InputValue.KEY_DOWN, shiftKey: true, fromJoystick: false}});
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
