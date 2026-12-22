package uixl
{
	import flash.display.DisplayObject;
	import flash.display.DisplayObjectContainer;
	import flash.display.Graphics;
	import flash.display.Sprite;
	import flash.geom.Matrix;
	import flash.utils.getTimer;

	/**
	 * Drawing in whole screen pixels. The game's menus are scaled to the resolution, so a 1-unit line lands on the
	 * screen unevenly (blurred, thicker on one side). Pixel works out how many screen pixels one unit of an object is
	 * (x and y apart) and draws rectangles whose edges fall on whole pixels. What is drawn is up to the mod:
	 *
	 *   var px:Pixel = Pixel.of(button);           // after the button is on the stage
	 *   px.fill(g, 0, 0, px.w(155), px.h(42), 0x1A1A1A, 0.9);
	 *   px.frame(g, 0, 0, px.w(155), px.h(42), px.lineX(1), 0x8C7A5B);
	 *   Pixel.snap(bar);                           // the bar's own position on whole pixels
	 *
	 * Coordinates of fill, frame and rect are screen pixels from the object's origin (ints); w and h turn units into
	 * pixels, lineX and lineY the thickness of a line (at least one), ux and uy pixels back into units. Every call is
	 * its own fill, so pieces never cancel out (even-odd).
	 *
	 * A drawing is right for the scale it was made at. keep() draws it again when that scale changes:
	 *
	 *   Pixel.keep(panel, function(px:Pixel):void {
	 *       panel.graphics.clear();
	 *       px.frame(panel.graphics, 0, 0, px.w(400), px.h(60), px.lineX(1), 0x8C7A5B);
	 *   });
	 *
	 * The stage is not the screen: the game gives every menu a stage 1920 units wide (on 16:9 and 16:10) and draws it at
	 * the real resolution. Flash cannot see that one, so UIXL's script (uixl.ws) is asked for it.
	 *
	 * Limits: lines of an object turned by anything but 90, 180 or 270 degrees are slanted and never on whole pixels.
	 */
	public class Pixel
	{
		/** screen pixels per unit of the object, x and y */
		public var kx:Number;
		public var ky:Number;

		public function Pixel(kx:Number = 1, ky:Number = 1)
		{
			this.kx = kx > 0.01 ? kx : 1;
			this.ky = ky > 0.01 ? ky : 1;
		}

		/** the scale of d on the screen; 1:1 while d is not on the stage */
		public static function of(d:DisplayObject):Pixel
		{
			var m:Matrix = d && d.stage ? d.transform.concatenatedMatrix : null;   // null for an object turned in 3D
			return m ? by(m, screen(d.stage)) : new Pixel(1, 1);
		}

		private static function by(m:Matrix, k:Number):Pixel
		{
			return new Pixel(k * Math.sqrt(m.a * m.a + m.b * m.b), k * Math.sqrt(m.c * m.c + m.d * m.d));
		}

		/**
		 * draw(px) now (or as soon as d is on the stage) and again whenever d's scale on the screen has changed and
		 * stands still: the resolution, a panel of the game that is scaled, a mod that does it. While it changes the drawing
		 * is scaled along, and made again only when it is more than a quarter off: on every frame its lines would jump from
		 * pixel to pixel. All kept drawings share one check per frame. Returns a function that ends it. uixl.Control does
		 * this by itself.
		 */
		public static function keep(d:DisplayObject, draw:Function):Function
		{
			return watch(d, draw, null);
		}

		/** keep() for a drawing that was already made at the scale drawn (null: not drawn yet) */
		internal static function watch(d:DisplayObject, draw:Function, drawn:Pixel):Function
		{
			var item:Object = {d: d, draw: draw, kx: drawn ? drawn.kx : -1, ky: drawn ? drawn.ky : -1, lastX: 0, lastY: 0};
			var rests:Boolean = false;
			var last:Matrix = null;
			var lastK:Number = 0;
			return Ticker.on(d, function(first:Boolean):void {
				var m:Matrix = d.transform.concatenatedMatrix;
				if (!m) return;
				var k:Number = screen(d.stage);
				// the usual case: drawn for this scale, and nothing has changed since the last frame
				if (rests && m.a == last.a && m.d == last.d && m.b == last.b && m.c == last.c && k == lastK) return;
				last = m;
				lastK = k;
				rests = check(item, by(m, k), first);
			});
		}

		// at once: without waiting until the scale stands still (an element that has just come onto the stage). Returns
		// whether it stands still
		private static function check(item:Object, px:Pixel, at_once:Boolean):Boolean
		{
			var still:Boolean = at_once || (same(px.kx, item.lastX) && same(px.ky, item.lastY));
			item.lastX = px.kx;
			item.lastY = px.ky;
			if (!still && !far(px.kx, item.kx) && !far(px.ky, item.ky)) return false;
			if (same(px.kx, item.kx) && same(px.ky, item.ky)) return still;
			item.kx = px.kx;
			item.ky = px.ky;
			try { item.draw.length == 0 ? item.draw() : item.draw(px); }
			catch (e:*) { Log.report("Pixel.keep: the draw function failed: " + String(e), item.d); }
			return still;
		}

		// more than a quarter larger or smaller: the whole pixels of the old drawing are visibly wrong
		private static function far(a:Number, b:Number):Boolean { return a > b * 1.25 || b > a * 1.25; }

		private static function same(a:Number, b:Number):Boolean
		{
			return Math.abs(a - b) <= 0.0005 * Math.abs(a);
		}

		private static const ASK_MS:int = 2000;     // the resolution can change while the HUD stays
		private static const RETRY_MS:int = 100;    // the movie is not connected to its script yet
		private static var scale:Number = 1;
		private static var askAgain:int = 0;
		private static var stageW:int = -1;
		private static var stageH:int = -1;

		// screen pixels per unit of the stage; 1 as long as the script has not answered (outside the game)
		private static function screen(stage:Object):Number
		{
			var now:int = getTimer();
			if (now < askAgain && stage.stageWidth == stageW && stage.stageHeight == stageH) return scale;
			stageW = stage.stageWidth;
			stageH = stage.stageHeight;
			askAgain = now + RETRY_MS;
			if (stageW <= 0 || stageH <= 0 || stage.numChildren == 0) return scale;
			// The movie's root sends OnUixlScreen to its script, which finds the child "uixlScreen" and puts it at
			// (width, height) of the screen before the event returns: the only way to an answer within the same call
			var root:DisplayObjectContainer = stage.getChildAt(0) as DisplayObjectContainer;
			if (!root || !Input.def("red.core.events.GameEvent")) return scale;
			var probe:Sprite = new Sprite();
			probe.name = "uixlScreen";
			probe.visible = false;
			root.addChild(probe);
			Data.call(root, "OnUixlScreen");
			if (probe.parent == root) root.removeChild(probe);
			if (probe.x > 0 && probe.y > 0)
			{
				scale = Math.min(probe.x / stageW, probe.y / stageH);
				askAgain = now + ASK_MS;
			}
			return scale;
		}

		/** moves d (by its x and y) so that its origin lies on a whole screen pixel */
		public static function snap(d:DisplayObject):void
		{
			if (!d || !d.stage || !d.parent) return;
			var m:Matrix = d.parent.transform.concatenatedMatrix;
			if (!m) return;
			var det:Number = m.a * m.d - m.b * m.c;
			if (Math.abs(det) < 0.0001) return;
			var k:Number = screen(d.stage);
			var x:Number = Math.round((m.tx + m.a * d.x + m.c * d.y) * k) / k - m.tx;   // on the stage, from the parent's origin
			var y:Number = Math.round((m.ty + m.b * d.x + m.d * d.y) * k) / k - m.ty;
			d.x = (m.d * x - m.c * y) / det;
			d.y = (m.a * y - m.b * x) / det;
		}

		/** units to whole screen pixels */
		public function w(units:Number):int
		{
			return Math.round(units * kx);
		}

		public function h(units:Number):int
		{
			return Math.round(units * ky);
		}

		/** screen pixels to units */
		public function ux(pixels:Number):Number
		{
			return pixels / kx;
		}

		public function uy(pixels:Number):Number
		{
			return pixels / ky;
		}

		/** a line width in units as whole pixels, at least one */
		public function lineX(units:Number):int
		{
			return Math.max(1, Math.round(units * kx));
		}

		public function lineY(units:Number):int
		{
			return Math.max(1, Math.round(units * ky));
		}

		/** adds a rectangle to the current fill (between beginFill and endFill of the caller) */
		public function rect(g:Graphics, x:int, y:int, width:int, height:int):void
		{
			if (width > 0 && height > 0) g.drawRect(x / kx, y / ky, width / kx, height / ky);
		}

		/** a filled rectangle */
		public function fill(g:Graphics, x:int, y:int, width:int, height:int, color:uint, alpha:Number = 1):void
		{
			if (width <= 0 || height <= 0) return;
			g.lineStyle();
			g.beginFill(color, alpha);
			rect(g, x, y, width, height);
			g.endFill();
		}

		/** a frame of the given thickness inside the rectangle, the same on every side; one shape without seams */
		public function frame(g:Graphics, x:int, y:int, width:int, height:int, thickness:int, color:uint, alpha:Number = 1):void
		{
			frameXY(g, x, y, width, height, thickness, thickness, color, alpha);
		}

		/**
		 * a frame with its own thickness for the left and right side (tx) and for top and bottom (ty), e.g. a line of
		 * 0.9 units as lineX(0.9) and lineY(0.9) when the object is scaled differently in x and y
		 */
		public function frameXY(g:Graphics, x:int, y:int, width:int, height:int, tx:int, ty:int, color:uint, alpha:Number = 1):void
		{
			var sx:int = Math.max(1, tx);
			var sy:int = Math.max(1, ty);
			if (width <= 0 || height <= 0) return;
			if (2 * sx >= width || 2 * sy >= height)
			{
				fill(g, x, y, width, height, color, alpha);
				return;
			}
			// one shape with a hole: four pieces would show seams where the object is not on whole screen pixels
			g.lineStyle();
			g.beginFill(color, alpha);
			path(g, [x, y, x + width, y, x + width, y + height, x, y + height]);
			path(g, [x + sx, y + sy, x + sx, y + height - sy, x + width - sx, y + height - sy, x + width - sx, y + sy]);
			g.endFill();
		}

		// a closed outline through the points (x, y, x, y, ...); a hole runs the other way round than what it is in
		private function path(g:Graphics, p:Array):void
		{
			g.moveTo(p[0] / kx, p[1] / ky);
			for (var i:int = 2; i < p.length; i += 2) g.lineTo(p[i] / kx, p[i + 1] / ky);
			g.lineTo(p[0] / kx, p[1] / ky);
		}
	}
}
