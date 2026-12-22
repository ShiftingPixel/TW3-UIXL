package uixl
{
	import flash.display.DisplayObject;
	import flash.display.DisplayObjectContainer;
	import flash.geom.Matrix;
	import flash.geom.Point;
	import flash.geom.Rectangle;
	import flash.text.TextField;
	import flash.utils.getTimer;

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
	 * while it is still at alpha 0 (a panel of the game that fades in), masked: only what masks let through, as in bounds.
	 *
	 * ref may also be an Array of elements (the tabs of a menu): what counts is the box around all that is visible of them.
	 *
	 * follow does the same for one element and keeps d there while the game moves, resizes, shows or hides ref.
	 *
	 * Limits: what a mask hides still counts unless masked is given (a list that scrolls behind a mask), and a rotated
	 * object counts with the box around it. bounds counts the drawing of the leaves of ref; a container's own graphics
	 * next to its children are not counted (in the game's UI files, drawings are shapes, so they are leaves).
	 */
	public class Place
	{
		/** keep d's position on the other axis */
		public static const KEEP:String = "keep";
		/** line up with ref's start (left or top), centre or end */
		public static const START:String = "start";
		public static const CENTRE:String = "centre";
		public static const END:String = "end";
		/** the sides of ref, for follow */
		public static const BELOW:String = "below";
		public static const ABOVE:String = "above";
		public static const RIGHT:String = "right";
		public static const LEFT:String = "left";

		private static const MEASURE_MS:int = 250;
		private static const FAR:Number = 100000;

		/**
		 * The bounds of what is visible of d, in space's coordinates, or null. getBounds alone also counts hidden
		 * children and the whole box of text fields; this adds up only visible children with something drawn.
		 * d may be an Array of elements: the box around all of them.
		 * Text fields count only with includeText (their box is often wider than the text and its frame).
		 * fading: alpha 0 counts as shown (a panel of the game fades in from alpha 0 and is laid out before that).
		 * masked: only the part inside masks (the mask property; a mask's box, whatever its shape) and scrollRects counts,
		 * and the masks themselves do not. Masks of layers in the game's timelines cannot be read.
		 */
		public static function bounds(d:Object, space:DisplayObject, includeText:Boolean = false, fading:Boolean = false,
			masked:Boolean = false):Rectangle
		{
			var r:Rectangle = null;
			if (d is Array)
			{
				for each (var one:Object in d)
				{
					var b:Rectangle = bounds(one, space, includeText, fading, masked);
					if (b) r = r ? r.union(b) : b;
				}
				return r;
			}
			r = whole(d, space, includeText, fading, masked);
			if (!r || !masked) return r;
			var o:DisplayObject = d as DisplayObject;
			if (o.mask) r = r.intersection(o.mask.getBounds(space));
			if (o.scrollRect) r = r.intersection(o.getBounds(space));   // the game gives the rectangle's bounds here
			return r.width > 0 && r.height > 0 ? r : null;
		}

		private static function whole(d:Object, space:DisplayObject, includeText:Boolean, fading:Boolean, masked:Boolean):Rectangle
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
			var i:int;
			var masks:Array = null;    // children that are masks, of c itself or of another child
			if (masked)
			{
				if (c.mask) masks = [c.mask];
				for (i = 0; i < c.numChildren; i++)
				{
					var m:DisplayObject = c.getChildAt(i).mask;
					if (!m) continue;
					if (!masks) masks = [];
					masks.push(m);
				}
			}
			for (i = 0; i < c.numChildren; i++)
			{
				var ch:DisplayObject = c.getChildAt(i);
				if (masks && masks.indexOf(ch) >= 0) continue;
				var b:Rectangle = bounds(ch, space, includeText, fading, masked);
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

		public static function below(d:DisplayObject, ref:Object, gap:Number = 0, align:String = "keep", fading:Boolean = false, masked:Boolean = false):Boolean
		{
			return next(d, ref, gap, align, BELOW, fading, masked);
		}

		public static function above(d:DisplayObject, ref:Object, gap:Number = 0, align:String = "keep", fading:Boolean = false, masked:Boolean = false):Boolean
		{
			return next(d, ref, gap, align, ABOVE, fading, masked);
		}

		public static function rightOf(d:DisplayObject, ref:Object, gap:Number = 0, align:String = "keep", fading:Boolean = false, masked:Boolean = false):Boolean
		{
			return next(d, ref, gap, align, RIGHT, fading, masked);
		}

		public static function leftOf(d:DisplayObject, ref:Object, gap:Number = 0, align:String = "keep", fading:Boolean = false, masked:Boolean = false):Boolean
		{
			return next(d, ref, gap, align, LEFT, fading, masked);
		}

		/** d at a position of its parent, snapped */
		public static function at(d:DisplayObject, x:Number, y:Number):void
		{
			d.x = x;
			d.y = y;
			Pixel.snap(d);
		}

		/**
		 * Puts d next to ref like below and the others, and keeps it there while d is on the stage:
		 *
		 *   Place.follow(badge, self.mcHubMapPinPanel, Place.BELOW, 12);
		 *   Place.follow(badge, list, Place.RIGHT, 8, {align: Place.START, masked: true,
		 *       onShown: function(shown:Boolean):void { badge.visible = shown; }});
		 *
		 * options: align, fading and masked as in the other functions; onShown(shown) at once and whenever ref starts or
		 * stops showing something (without it d stays where it was); onScreen: when d does not fit on that side of ref but on
		 * the opposite one, it goes there, and it never leaves the screen (since runtime 3). Returns a function that ends it.
		 *
		 * ref may be an Array of elements here too, as in the other functions (since runtime 3).
		 *
		 * Cost: while ref rests, a comparison of two matrices per frame. When it moves or is scaled, d moves along at
		 * most a frame later; ref is measured again (all its children) four times a second, so a change of its content is
		 * followed within a quarter of a second. Elements of one parent that follow the same ref share all of this.
		 */
		public static function follow(d:DisplayObject, ref:Object, side:String, gap:Number = 0, options:Object = null):Function
		{
			var refs:Array = ref is Array ? ref as Array : [ref];
			var align:String = options && options.align ? options.align : KEEP;
			var fading:Boolean = options && options.fading;
			var masked:Boolean = options && options.masked;
			var onShown:Function = options ? options.onShown : null;
			var onScreen:Boolean = options && options.onScreen;
			var from:Array = null;             // one source for each of refs
			var count:int = refs.length;
			var space:DisplayObject = null;
			var own:Rectangle = null;
			var ownAt:int = 0;
			var seen:int = -1;
			var told:int = -1;
			return Ticker.on(d, function(first:Boolean):void {
				var i:int;
				if (first || space != d.parent)
				{
					space = d.parent;
					from = [];
					for (i = 0; i < count; i++) from.push(sourceOf(refs[i] as DisplayObject, space, fading, masked));
					seen = -1;
				}
				var version:int = 0;
				for (i = 0; i < count; i++)
				{
					var s:Object = from[i];
					if (s.frame != Ticker.frame) look(s);
					version += s.version;
				}
				var time:int = getTimer();
				if (seen == version && time < ownAt) return;
				seen = version;
				if (!own || time >= ownAt) { own = ownBounds(d); ownAt = time + MEASURE_MS; }
				var r:Rectangle = null;
				for (i = 0; i < count; i++) if (from[i].now) r = r ? r.union(from[i].now) : from[i].now;
				if (r) put(d, r, own, gap, align, side, onScreen);
				if (told == int(r != null)) return;
				told = int(r != null);
				if (onShown == null) return;
				try { onShown(r != null); } catch (e:*) { Log.report("Place.follow: onShown failed: " + String(e), d); }
			});
		}

		// What follow knows of a ref in the units of space, shared by all that follow it there: measuring a panel of the
		// game takes 1 to 2 ms, so it must not be done once per follower
		private static var sources:Array = [];

		private static function sourceOf(ref:DisplayObject, space:DisplayObject, fading:Boolean, masked:Boolean):Object
		{
			for (var i:int = sources.length - 1; i >= 0; i--)
			{
				var s:Object = sources[i];
				if (s.ref == ref && s.space == space && s.fading == fading && s.masked == masked) return s;
				if (s.frame >= 0 && s.frame < Ticker.frame - 1) sources.splice(i, 1);   // nobody asks for it any more
			}
			// now: the bounds now (null: shows nothing); r: as measured, when back led from space to ref; was: from ref to
			// space on the last frame; version: counts the changes of now
			s = {ref: ref, space: space, fading: fading, masked: masked, now: null, r: null, back: null, was: null,
				visible: false, measureAt: -1, frame: -1, version: 0};
			sources.push(s);
			return s;
		}

		private static function look(s:Object):void
		{
			s.frame = Ticker.frame;
			var o:DisplayObject = s.ref;
			var vis:Boolean = o != null && o.stage != null;
			for (var p:DisplayObject = o; vis && p != o.stage; p = p.parent) vis = p.visible;     // a hidden parent hides it too
			var m:Matrix = vis ? between(o, s.space) : null;
			var time:int = getTimer();
			var begun:Boolean = s.measureAt >= 0;
			if (begun && time < s.measureAt && vis == s.visible && equal(m, s.was)) return;
			s.was = m;
			s.visible = vis;
			var now:Rectangle = null;
			if (begun && time < s.measureAt && s.r && s.back && m)
			{
				var change:Matrix = s.back.clone();
				change.concat(m);
				now = box(s.r, change);
			}
			if (!now)
			{
				s.measureAt = time + MEASURE_MS;
				now = s.r = vis ? bounds(o, s.space, false, s.fading, s.masked) : null;
				s.back = null;
				if (m && Math.abs(m.a * m.d - m.b * m.c) > 0.0001)
				{
					s.back = m.clone();
					s.back.invert();
				}
			}
			if (begun && (now && s.now ? now.equals(s.now) : now == s.now)) return;
			s.now = now;
			s.version++;
		}

		// from d's units to those of space; null when there is none (an object turned in 3D, a scale of 0)
		private static function between(d:DisplayObject, space:DisplayObject):Matrix
		{
			var m:Matrix = d.transform.concatenatedMatrix;
			var s:Matrix = space.transform.concatenatedMatrix;
			if (!m || !s || Math.abs(s.a * s.d - s.b * s.c) < 0.0001) return null;
			s.invert();
			m.concat(s);
			return m;
		}

		private static function equal(a:Matrix, b:Matrix):Boolean
		{
			if (!a || !b) return a == b;
			return Math.abs(a.tx - b.tx) < 0.01 && Math.abs(a.ty - b.ty) < 0.01 && Math.abs(a.a - b.a) < 0.00001
				&& Math.abs(a.b - b.b) < 0.00001 && Math.abs(a.c - b.c) < 0.00001 && Math.abs(a.d - b.d) < 0.00001;
		}

		// the box around r after m; null when nothing is left of it
		private static function box(r:Rectangle, m:Matrix):Rectangle
		{
			var a:Point = m.transformPoint(new Point(r.left, r.top));
			var b:Point = m.transformPoint(new Point(r.right, r.top));
			var c:Point = m.transformPoint(new Point(r.left, r.bottom));
			var d:Point = m.transformPoint(new Point(r.right, r.bottom));
			var x:Number = Math.min(a.x, b.x, c.x, d.x);
			var y:Number = Math.min(a.y, b.y, c.y, d.y);
			var w:Number = Math.max(a.x, b.x, c.x, d.x) - x;
			var h:Number = Math.max(a.y, b.y, c.y, d.y) - y;
			return w > 0 && h > 0 ? new Rectangle(x, y, w, h) : null;
		}

		private static function next(d:DisplayObject, ref:Object, gap:Number, align:String, side:String, fading:Boolean, masked:Boolean):Boolean
		{
			if (!d || !d.parent) return false;
			var r:Rectangle = bounds(ref, d.parent, false, fading, masked);
			if (!r) return false;
			put(d, r, ownBounds(d), gap, align, side);
			return true;
		}

		private static function put(d:DisplayObject, r:Rectangle, own:Rectangle, gap:Number, align:String, side:String, onScreen:Boolean = false):void
		{
			var screen:Rectangle = onScreen ? Screen.bounds(d.parent) : null;
			if (screen) side = roomy(side, r, own, gap, screen);
			var x:Number = d.x;
			var y:Number = d.y;
			if (side == BELOW) y = r.bottom + gap - own.top;
			else if (side == ABOVE) y = r.top - gap - own.bottom;
			else if (side == RIGHT) x = r.right + gap - own.left;
			else x = r.left - gap - own.right;
			if (side == BELOW || side == ABOVE) x = line(align, x, r.left, r.width, own.left, own.width);
			else y = line(align, y, r.top, r.height, own.top, own.height);
			if (screen)
			{
				x = Math.max(screen.left - own.left, Math.min(x, screen.right - own.right));
				y = Math.max(screen.top - own.top, Math.min(y, screen.bottom - own.bottom));
			}
			at(d, x, y);
		}

		// side, or the opposite one when there is room only there
		private static function roomy(side:String, r:Rectangle, own:Rectangle, gap:Number, screen:Rectangle):String
		{
			var down:Boolean = r.bottom + gap + own.height <= screen.bottom;
			var up:Boolean = r.top - gap - own.height >= screen.top;
			var right:Boolean = r.right + gap + own.width <= screen.right;
			var left:Boolean = r.left - gap - own.width >= screen.left;
			if (side == BELOW) return up && !down ? ABOVE : BELOW;
			if (side == ABOVE) return down && !up ? BELOW : ABOVE;
			if (side == RIGHT) return left && !right ? LEFT : RIGHT;
			return right && !left ? RIGHT : LEFT;
		}

		/**
		 * d's size and how far its drawing starts from its origin, in its parent's units (so with its scale and rotation),
		 * whether d is shown or not (it is often placed before it is made visible), with d's own drawing (graphics),
		 * without hidden children.
		 */
		private static function ownBounds(d:DisplayObject):Rectangle
		{
			var c:DisplayObjectContainer = d as DisplayObjectContainer;
			var hidden:Array = [];
			if (c) for (var i:int = 0; i < c.numChildren; i++) if (!c.getChildAt(i).visible) hidden.push(c.getChildAt(i));
			var r:Rectangle = hidden.length > 0 ? without(c, hidden) : d.getBounds(d.parent);
			if (!r || (r.width == 0 && r.height == 0)) return new Rectangle(0, 0, 0, 0);   // nothing drawn: its place is no bounds
			r.offset(-d.x, -d.y);
			return r;
		}

		// getBounds counts hidden children, and what d itself has drawn cannot be asked for alone. So the hidden children are
		// moved far to one side, where they do not reach the left and top edge, and then to the other for right and bottom
		private static function without(c:DisplayObjectContainer, hidden:Array):Rectangle
		{
			var back:Matrix = c.transform.matrix;
			if (!back || Math.abs(back.a * back.d - back.b * back.c) < 0.0001) return null;
			back.invert();
			var far:Point = back.deltaTransformPoint(new Point(FAR, FAR));
			var a:Rectangle = moved(c, hidden, far.x, far.y);
			var b:Rectangle = moved(c, hidden, -far.x, -far.y);
			if (b.right < a.left || b.bottom < a.top) return null;   // nothing but hidden children
			return new Rectangle(a.left, a.top, b.right - a.left, b.bottom - a.top);
		}

		private static function moved(c:DisplayObjectContainer, children:Array, x:Number, y:Number):Rectangle
		{
			var at:Array = [];
			var ch:DisplayObject;
			for each (ch in children)
			{
				at.push(ch.x, ch.y);
				ch.x += x;
				ch.y += y;
			}
			var r:Rectangle = c.getBounds(c.parent);
			for (var i:int = 0; i < children.length; i++)
			{
				ch = children[i];
				ch.x = at[2 * i];
				ch.y = at[2 * i + 1];
			}
			return r;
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
