package uixl
{
	import flash.display.DisplayObject;
	import flash.display.DisplayObjectContainer;
	import flash.geom.Rectangle;
	import flash.text.TextField;

	/**
	 * Places a mod's element next to an element of the game, read at run time instead of fixed numbers, so it stays
	 * in place with other resolutions, aspect ratios and mods that move or widen the game's panels:
	 *
	 *   if (!Place.below(panel, self.mcHubMapPinPanel, 12)) Place.at(panel, 100, 200);
	 *
	 * below, above, leftOf and rightOf put d's top left corner next to the visible part of ref (gap in units of d's
	 * parent), keep the other axis as it is unless align is given, and snap d to whole pixels. They return false
	 * (and leave d alone) when ref shows nothing. What to do then is the mod's choice. d itself may still be hidden;
	 * it counts with its own drawing and its text fields, but without hidden children (ownBounds). fading: ref counts
	 * while it is still at alpha 0 (a panel of the game that fades in), as in bounds.
	 *
	 * Limits: masks and scrollRect are not taken into account (bounds is what is drawn, also the part a mask hides),
	 * nor rotation (the bounds are the box around a rotated object). bounds counts the drawing of the leaves of ref;
	 * a container's own graphics next to its children are not counted (in the game's UI files, drawings are shapes,
	 * so they are leaves).
	 */
	public class Place
	{
		/** keep d's position on the other axis */
		public static const KEEP:String = "keep";
		/** line up with ref's start (left or top), centre or end */
		public static const START:String = "start";
		public static const CENTRE:String = "centre";
		public static const END:String = "end";

		/**
		 * The bounds of what is visible of d, in space's coordinates, or null. getBounds alone also counts hidden
		 * children and the whole box of text fields; this adds up only visible children with something drawn.
		 * Text fields count only with includeText (their box is often wider than the text and its frame).
		 * fading: alpha 0 counts as shown (a panel of the game fades in from alpha 0 and is laid out before that).
		 */
		public static function bounds(d:Object, space:DisplayObject, includeText:Boolean = false, fading:Boolean = false):Rectangle
		{
			var o:DisplayObject = d as DisplayObject;
			if (!o || !space || !o.visible || (o.alpha <= 0 && !fading) || !o.stage) return null;
			var c:DisplayObjectContainer = o as DisplayObjectContainer;
			if (!c || c.numChildren == 0)
			{
				if (o is TextField && !includeText) return null;
				var r:Rectangle = o.getBounds(space);
				return r.width > 0 && r.height > 0 ? r : null;
			}
			var u:Rectangle = null;
			for (var i:int = 0; i < c.numChildren; i++)
			{
				var b:Rectangle = bounds(c.getChildAt(i), space, includeText, fading);
				if (b) u = u ? u.union(b) : b;
			}
			return u;
		}

		/** true when d and its parents up to top are visible (alpha does not count: a panel that is fading in) */
		public static function visibleIn(d:DisplayObject, top:DisplayObject):Boolean
		{
			for (; d != null && d != top; d = d.parent) if (!d.visible) return false;
			return d != null && d == top;
		}

		/** true when d is on the stage and it and all its parents are visible (alpha counts too: a hidden fade) */
		public static function shown(d:DisplayObject):Boolean
		{
			if (!d || !d.stage) return false;
			for (; d != null && d != d.stage; d = d.parent) if (!d.visible || d.alpha <= 0) return false;
			return true;
		}

		public static function below(d:DisplayObject, ref:Object, gap:Number = 0, align:String = "keep", fading:Boolean = false):Boolean
		{
			return next(d, ref, gap, align, "below", fading);
		}

		public static function above(d:DisplayObject, ref:Object, gap:Number = 0, align:String = "keep", fading:Boolean = false):Boolean
		{
			return next(d, ref, gap, align, "above", fading);
		}

		public static function rightOf(d:DisplayObject, ref:Object, gap:Number = 0, align:String = "keep", fading:Boolean = false):Boolean
		{
			return next(d, ref, gap, align, "right", fading);
		}

		public static function leftOf(d:DisplayObject, ref:Object, gap:Number = 0, align:String = "keep", fading:Boolean = false):Boolean
		{
			return next(d, ref, gap, align, "left", fading);
		}

		/** d at a position of its parent, snapped */
		public static function at(d:DisplayObject, x:Number, y:Number):void
		{
			d.x = x;
			d.y = y;
			Pixel.snap(d);
		}

		private static function next(d:DisplayObject, ref:Object, gap:Number, align:String, side:String, fading:Boolean):Boolean
		{
			if (!d || !d.parent) return false;
			var r:Rectangle = bounds(ref, d.parent, false, fading);
			if (!r) return false;
			var own:Rectangle = ownBounds(d);
			var x:Number = d.x;
			var y:Number = d.y;
			if (side == "below") y = r.bottom + gap - own.top;
			else if (side == "above") y = r.top - gap - own.bottom;
			else if (side == "right") x = r.right + gap - own.left;
			else x = r.left - gap - own.right;
			if (side == "below" || side == "above") x = line(align, x, r.left, r.width, own.left, own.width);
			else y = line(align, y, r.top, r.height, own.top, own.height);
			at(d, x, y);
			return true;
		}

		/**
		 * d's size and how far its drawing starts from its origin, in d's own units, whether d is shown or not (it is
		 * often placed before it is made visible). Hidden children are left out like in bounds; with every child shown
		 * getBounds is exact and also counts d's own drawing (graphics), which children do not show.
		 */
		private static function ownBounds(d:DisplayObject):Rectangle
		{
			var c:DisplayObjectContainer = d as DisplayObjectContainer;
			var hidden:Boolean = false;
			if (c) for (var i:int = 0; i < c.numChildren; i++) if (!c.getChildAt(i).visible) hidden = true;
			var r:Rectangle = null;
			if (hidden)
			{
				for (i = 0; i < c.numChildren; i++)
				{
					var ch:DisplayObject = c.getChildAt(i);
					if (!ch.visible) continue;
					var b:Rectangle = ch.getBounds(d);
					if (b.width > 0 || b.height > 0) r = r ? r.union(b) : b;
				}
			}
			else r = d.getBounds(d);
			return r ? r : new Rectangle(0, 0, 0, 0);
		}

		private static function line(align:String, keep:Number, start:Number, size:Number, ownStart:Number, ownSize:Number):Number
		{
			if (align == START) return start - ownStart;
			if (align == CENTRE) return start + (size - ownSize) / 2 - ownStart;
			if (align == END) return start + size - ownSize - ownStart;
			return keep;
		}
	}
}
