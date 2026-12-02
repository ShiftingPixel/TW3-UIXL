package uixl
{
	import flash.display.DisplayObject;
	import flash.display.Graphics;

	/**
	 * Drawing in whole screen pixels. The game's menus are scaled to the resolution, so a 1-unit line lands on the
	 * screen unevenly (blurred, thicker on one side). Pixel works out how many screen pixels one unit of an object is
	 * (x and y apart) and draws rectangles whose edges fall on whole pixels. What is drawn is up to the mod:
	 *
	 *   var px:Pixel = Pixel.of(button);           // after the button is on the stage
	 *   px.fill(g, 0, 0, px.w(155), px.h(42), 0x1A1A1A, 0.9);
	 *   px.frame(g, 0, 0, px.w(155), px.h(42), 1, 0x8C7A5B);
	 *   Pixel.snap(bar);                           // the bar's own position on whole pixels
	 *
	 * Coordinates of fill, frame and rect are screen pixels from the object's origin (ints); w and h turn units into
	 * pixels, ux and uy pixels back into units. Every call is its own fill, so pieces never cancel out (even-odd).
	 *
	 * Limits: only scale and position count. A rotated or skewed object (none in the game's menus) is measured by its
	 * a and d alone, so its edges are not on whole pixels.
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
			if (!d || !d.stage) return new Pixel(1, 1);
			var m:Object = d.transform.concatenatedMatrix;
			return new Pixel(Math.abs(m.a), Math.abs(m.d));
		}

		/** moves d (by its x and y) so that its origin lies on a whole screen pixel */
		public static function snap(d:DisplayObject):void
		{
			if (!d || !d.stage || !d.parent) return;
			var m:Object = d.parent.transform.concatenatedMatrix;
			var kx:Number = Math.abs(m.a) > 0.01 ? m.a : 1;
			var ky:Number = Math.abs(m.d) > 0.01 ? m.d : 1;
			d.x = (Math.round(m.tx + d.x * kx) - m.tx) / kx;
			d.y = (Math.round(m.ty + d.y * ky) - m.ty) / ky;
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

		/** a frame of the given thickness inside the rectangle, the same on every side; four pieces that do not overlap */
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
			fill(g, x, y, width, sy, color, alpha);
			fill(g, x, y + height - sy, width, sy, color, alpha);
			fill(g, x, y + sy, sx, height - 2 * sy, color, alpha);
			fill(g, x + width - sx, y + sy, sx, height - 2 * sy, color, alpha);
		}
	}
}
