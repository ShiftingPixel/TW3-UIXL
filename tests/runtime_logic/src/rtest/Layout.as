package rtest
{
	import flash.display.BitmapData;
	import flash.display.Sprite;
	import flash.display.Stage;
	import flash.geom.Matrix;
	import flash.geom.Rectangle;
	import flash.text.TextField;
	import flash.text.TextFormat;
	import uixl.Control;
	import uixl.Pixel;
	import uixl.Place;
	import uixl.Screen;
	import uixl.Text;
	import uixl.style.Game;

	/** uixl.Pixel, Place, Screen, Text and style.Game: sizes and positions */
	public class Layout
	{
		private static var stage:Stage;
		private static var area:Sprite;     // what a test adds, new for each

		public static function run(root:Sprite):void
		{
			stage = root.stage;
			for each (var test:Function in [pixel, bounds, side, follow, followOptions, followOnScreen, screen, text, controls, frames])
			{
				area = new Sprite();
				root.addChild(area);
				test();
				root.removeChild(area);
			}
		}

		private static function near(a:Number, b:Number, by:Number = 0.06):Boolean { return Math.abs(a - b) < by; }

		private static function pixel():void
		{
			area.scaleX = 1.5;
			area.scaleY = 2;
			area.x = 0.3;
			area.y = 0.4;
			var d:Sprite = new Sprite();
			var off:Pixel = Pixel.of(d);
			area.addChild(d);
			var px:Pixel = Pixel.of(d);
			Fixture.check("Pixel.of", near(px.kx, 1.5) && near(px.ky, 2) && px.w(10) == 15 && px.h(10) == 20 && px.lineX(0.1) == 1 && off.kx == 1 && off.ky == 1,
				px.kx + " " + px.ky + ", off the stage " + off.kx + " " + off.ky);
			// Flash keeps positions in twips (1/20 unit): whole pixels within that
			d.x = 0.5;
			d.y = 0.3;
			Pixel.snap(d);
			var x:Number = 0.3 + d.x * 1.5;
			var y:Number = 0.4 + d.y * 2;
			Fixture.check("Pixel.snap", near(x, Math.round(x), 0.1) && near(y, Math.round(y), 0.1), x + " " + y);
			area.rotation = 90;
			px = Pixel.of(d);
			d.x = 0.5;
			d.y = 0.3;
			Pixel.snap(d);
			x = 0.3 - d.y * 2;
			y = 0.4 + d.x * 1.5;
			Fixture.check("Pixel, turned by 90 degrees", near(px.kx, 1.5) && near(px.ky, 2) && near(x, Math.round(x), 0.1) && near(y, Math.round(y), 0.1),
				px.kx + " " + px.ky + " " + x + " " + y);
			area.rotation = 0;
			var scales:Array = [];
			var stop:Function = Pixel.keep(d, function(p:Pixel):void { scales.push(p.kx.toFixed(1)); });
			area.scaleX = 1.8;
			Fixture.frame(stage);           // changed: waits until it stands still
			var moving:int = scales.length;
			Fixture.frame(stage);
			Fixture.frame(stage);
			area.scaleX = 6;                // more than a quarter off: at once
			Fixture.frame(stage);
			stop();
			area.scaleX = 12;
			Fixture.frame(stage);
			Fixture.frame(stage);
			Fixture.check("Pixel.keep", moving == 1 && scales.join() == "1.5,1.8,6.0", moving + " " + scales.join());
		}

		private static function bounds():void
		{
			var ref:Sprite = new Sprite();
			ref.x = 10;
			ref.y = 5;
			area.addChild(ref);
			var shown:Sprite = Fixture.box(ref, 20, 8);
			var hidden:Sprite = Fixture.box(ref, 20, 40);
			hidden.visible = false;
			var two:Sprite = Fixture.box(area, 10, 20);
			two.x = 50;
			Fixture.check("Place.bounds: only what is shown", String(Place.bounds(ref, area)) == String(new Rectangle(10, 5, 20, 8)), String(Place.bounds(ref, area)));
			var r:Rectangle = Place.bounds([ref, two, hidden, null], area);
			Fixture.check("Place.bounds of several", String(r) == String(new Rectangle(10, 0, 50, 20)) && Place.bounds([hidden], area) == null
				&& Place.bounds([], area) == null, String(r));
			shown.mask = Fixture.box(ref, 40, 40, 5, 2);
			r = Place.bounds(ref, area, false, false, true);
			Fixture.check("Place.bounds masked", String(r) == String(new Rectangle(15, 7, 15, 6)), String(r));
			shown.mask = null;
			ref.alpha = 0;
			var faded:Boolean = Place.bounds(ref, area) == null && Place.bounds(ref, area, false, true) != null && Place.visibleIn(shown, area);
			ref.visible = false;
			Fixture.check("Place: faded out is not hidden", faded && !Place.visibleIn(shown, area), String(faded));
		}

		private static function side():void
		{
			var ref:Sprite = Fixture.box(area, 20, 8);
			ref.x = 10;
			ref.y = 5;
			var two:Sprite = Fixture.box(area, 10, 20);
			two.x = 50;
			var d:Sprite = Fixture.box(area, 6, 4);
			d.x = 3;
			var at:Array = [];
			var put:Function = function(done:Boolean):void { at.push(done ? d.x + "/" + d.y : "no"); };
			put(Place.below(d, ref, 2));
			put(Place.below(d, [ref, two], 2, Place.CENTRE));
			put(Place.rightOf(d, ref, 1, Place.CENTRE));
			ref.visible = false;
			put(Place.below(d, ref, 2));
			Fixture.check("Place beside one and several, nothing shown", at.join() == "3/15,32/22,31/7,no" && d.x == 31, at.join());
			// placed while hidden, by its own drawing: its hidden child far above does not count
			ref.visible = true;
			d = Fixture.box(area, 6, 4, 0, -3);
			Fixture.box(d, 6, 4, 0, -50).visible = false;
			d.visible = false;
			Place.below(d, ref, 2);
			Fixture.check("Place by the own drawing", d.y == 18, String(d.y));
		}

		private static function follow():void
		{
			var refs:Array = [];
			for (var i:int = 0; i < 3; i++) (refs[i] = Fixture.box(area, 10, 10)).x = 20 * i;
			var d:Sprite = Fixture.box(area, 4, 4);
			var says:Array = [];
			var at:Array = [];
			var next:Function = function():void { Fixture.frame(stage); at.push(d.x + "/" + d.y); };
			var stop:Function = Place.follow(d, refs, Place.BELOW, 2, {align: Place.END, onShown: function(s:Boolean):void { says.push(s); }});
			next();
			refs[2].y = 30;
			next();
			refs[2].scaleY = 2;
			next();
			refs[2].visible = false;
			next();
			refs[0].visible = refs[1].visible = false;
			next();
			refs[0].visible = true;
			next();
			stop();
			refs[0].x = 100;
			next();
			Place.follow(d, [], Place.BELOW)();
			Fixture.check("Place.follow: moved, scaled, hidden, stopped", at.join() == "46/12,46/42,46/52,26/12,26/12,6/12,6/12" && says.join() == "true,false,true",
				at.join() + " " + says.join());
		}

		// followers of one element share its measuring, but only with the same options
		private static function followOptions():void
		{
			var ref:Sprite = Fixture.box(area, 10, 40);
			ref.mask = Fixture.box(area, 10, 20);
			ref.alpha = 0;
			var got:Array = [];
			for each (var options:Object in [{}, {fading: true}, {fading: true, masked: true}])
			{
				var d:Sprite = Fixture.box(area, 4, 4);
				Place.follow(d, ref, Place.BELOW, 2, options);
				got.push(d.y);
			}
			Fixture.check("Place.follow: one element, different options", got.join() == "0,42,22", got.join());
		}

		private static function followOnScreen():void
		{
			var ref:Sprite = Fixture.box(area, 20, 20);
			var d:Sprite = Fixture.box(area, 20, 20);
			var at:Function = function(x:Number, y:Number, side:String):String {
				ref.x = x;
				ref.y = y;
				var stop:Function = Place.follow(d, ref, side, 5, {align: Place.START, onScreen: true});
				Fixture.frame(stage);
				stop();
				return Math.round(d.x - x) + "," + Math.round(d.y - y);
			};
			var w:Number = stage.stageWidth;
			var h:Number = stage.stageHeight;
			var got:String = [at(50, 50, Place.BELOW), at(50, h - 22, Place.BELOW), at(50, 2, Place.ABOVE), at(w - 22, 50, Place.RIGHT),
				at(2, 50, Place.LEFT), at(w - 10, 50, Place.BELOW)].join(" ");
			Fixture.check("Place.follow onScreen", got == "0,25 0,-25 0,25 -25,0 25,0 -10,25", got);
		}

		private static function screen():void
		{
			area.scaleX = area.scaleY = 0.5;
			area.x = 8;
			var r:Rectangle = Screen.bounds(area);
			Fixture.check("Screen.bounds", r && r.equals(new Rectangle(-16, 0, stage.stageWidth * 2, stage.stageHeight * 2)), String(r));
			var calls:int = 0;
			Screen.onResize(area, function(d:Object):void { calls++; })();
			Fixture.check("Screen.onResize calls once at the start", calls == 1, String(calls));
		}

		private static function text():void
		{
			var f:TextField = Fixture.field(area, "a label that is far too wide", 10);
			var fmt:TextFormat = f.getTextFormat();
			var wrong:Array = [];
			for (var w:int = 10; w < 260; w += 7)
			{
				f.width = w;
				Text.fit(f, 20, 8);
				var got:int = int(f.getTextFormat().size);
				for (var want:int = 20; want > 8; want--)   // the same by trying every size
				{
					fmt.size = want;
					f.setTextFormat(fmt);
					if (f.textWidth <= f.width - 6) break;
				}
				if (got != want) wrong.push(w + ": " + got + " not " + want);
			}
			f.width = 10;
			Text.fit(f, 9, 12);             // max below min
			if (int(f.getTextFormat().size) != 9) wrong.push("max 9, min 12: " + f.getTextFormat().size);
			Fixture.check("Text.fit finds the largest size", wrong.length == 0, wrong.join());
		}

		// the game's look: the sizes asked for, the marker around it, the button's text
		private static function controls():void
		{
			area.scaleX = area.scaleY = 1.5;
			var size:Function = function(s:Sprite):String { return Math.round(s.getBounds(s).width) + "x" + Math.round(s.getBounds(s).height); };
			var slot:Control = new Control(new Sprite(), Game.slotDraw(40, 20));
			area.addChild(slot.sprite);
			slot.redraw();
			var sizes:Array = [size(slot.sprite)];
			slot.hover = true;
			slot.redraw();
			sizes.push(size(slot.sprite));
			var button:Control = new Control(new Sprite(), function(c:Control):void { Game.button(c, 40, 20); });
			area.addChild(button.sprite);
			var marked:Array = [button.sprite.numChildren];
			button.focused = true;
			button.redraw();
			marked.push(button.sprite.numChildren);
			button.focused = false;
			button.redraw();
			sizes.push(size(button.sprite));
			Fixture.check("Game: a slot, hovered with its marker, and a button", sizes.join() == "40x20,52x32,40x20" && marked.join() == "0,1", sizes.join() + " " + marked.join());
			var label:TextField = Fixture.field(button.sprite, "", 40);
			button.disabled = true;
			Game.button(button, 40, 20, {label: label, text: "Save", editing: true});
			Fixture.check("Game.button: label, editing, disabled", label.text == "Save_" && label.textColor == Game.BUTTON_TEXT && button.sprite.alpha < 0.5,
				label.text + " " + label.textColor + " " + button.sprite.alpha);
			var model:TextField = new TextField();
			model.defaultTextFormat = new TextFormat("_sans", 17, 0x123456);
			model.text = "model";
			var fmt:TextFormat = Game.textLike(label, model, {align: "center", color: 0xABCDEF});
			Fixture.check("Game.textLike", fmt.size == 17 && fmt.align == "center" && uint(label.defaultTextFormat.color) == 0xABCDEF, fmt.size + " " + fmt.align);
		}

		// the frames have no gaps: the outermost pixels are drawn, and all four corners are the same
		private static function frames():void
		{
			for each (var k:Number in [1, 4 / 3, 2])
			{
				var px:Pixel = new Pixel(k, k);
				var w:int = px.w(60);
				var h:int = px.h(40);
				var slot:Sprite = new Sprite();
				var band:Sprite = new Sprite();
				Game.slot(slot.graphics, px, w, h, null);
				Game.band(band.graphics, px, 0, 0, w, h);
				var wrong:Array = [];
				for each (var s:Sprite in [slot, band])
				{
					var bmp:BitmapData = new BitmapData(w, h, true, 0);
					bmp.draw(s, new Matrix(k, 0, 0, k));
					if (bmp.getPixel32(w / 2, 0) >>> 24 != 0xFF || bmp.getPixel32(0, h / 2) >>> 24 != 0xFF) wrong.push("no line at the edge");
					var differ:int = 0;
					for (var y:int = 0; y < h; y++)
						for (var x:int = 0; x < w; x++)
							if (bmp.getPixel32(x, y) != bmp.getPixel32(w - 1 - x, y) || bmp.getPixel32(x, y) != bmp.getPixel32(x, h - 1 - y)) differ++;
					if (differ) wrong.push(differ + " pixels differ");
				}
				Fixture.check("Game.slot and Game.band at scale " + k.toFixed(2), wrong.length == 0, wrong.join());
			}
		}
	}
}
