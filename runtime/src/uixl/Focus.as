package uixl
{
	import flash.display.DisplayObject;
	import flash.events.Event;
	import flash.geom.Rectangle;

	/**
	 * Keyboard and gamepad for a group of controls (uixl.Control). While the group has the focus it takes the
	 * arrows, A/Enter and B/Escape before the game (uixl.Input.listen), also at an edge it does not leave (leaveAt
	 * false: the arrow is used up, the game does not see it); everything else passes on to the game.
	 *
	 *   var f:Focus = new Focus([c1, c2, c3], 0);       // 0: one row; n: n columns, rows below each other
	 *   f.onLeave = function(f:Focus, how:String):void { ... give the game its selection back ... };
	 *   f.enter();                                       // e.g. when "down" leaves the game's lowest slot
	 *
	 * Arrows move between visible, enabled controls; past the edge the group is left with that direction (how: Input.UP,
	 * DOWN, LEFT, RIGHT), B or Escape leave with Input.BACK. A and Enter press the focused control (click or hold, as the
	 * mouse). When the controls leave the stage (the menu closes), the group leaves with "closed". How the group is entered from the game's own elements is the mod's: each menu tells its selection
	 * differently. atBottom/atTop help with the game's slot lists (CLIK lists with getRendererAt).
	 */
	public class Focus
	{
		public var items:Array;
		/** 0: one row; n > 0: n per row */
		public var columns:int;
		/** onLeave(focus, how) */
		public var onLeave:Function;
		/** onMove(focus, control) after the focus moved inside the group (a sound, say) */
		public var onMove:Function;
		/** how the group leaves at an edge; false keeps the focus at the edge in that direction */
		public var leaveAt:Object = {up: true, down: true, left: false, right: false};

		private var _index:int = -1;
		private var stop:Function;
		private var watched:DisplayObject;

		public function Focus(items:Array, columns:int = 0)
		{
			this.items = items;
			this.columns = columns;
		}

		public function get active():Boolean { return stop != null; }

		public function get index():int { return _index; }

		public function get current():Control { return _index >= 0 && _index < items.length ? items[_index] as Control : null; }

		/** takes the focus, on the given control (index) or the first usable one */
		public function enter(at:int = -1):Boolean
		{
			if (stop != null) return true;
			if (at < 0 || !usable(at)) at = first();
			if (at < 0) return false;
			var stage:Object = stageOf();
			if (!stage) return false;
			stop = Input.listen(stage, onInput);
			watched = (items[at] as Control).sprite;
			watched.addEventListener(Event.REMOVED_FROM_STAGE, onRemoved, false, 0, false);
			set(at);
			return true;
		}

		/** gives the focus up (how: why, for onLeave; null: no onLeave) */
		public function leave(how:String = null):void
		{
			if (stop == null) return;
			stop();
			stop = null;
			if (watched) watched.removeEventListener(Event.REMOVED_FROM_STAGE, onRemoved);
			watched = null;
			var c:Control = current;
			if (c)
			{
				if (c.pressed) c.pressEnd(false);
				c.focused = false;
				c.redraw();
			}
			_index = -1;
			if (how != null && onLeave != null)
			{
				try { onLeave(this, how); } catch (e:*) { Log.report("Focus: onLeave failed: " + String(e), c ? c.sprite : null); }
			}
		}

		/** moves the focus to a control of the group while it is active */
		public function set(at:int):void
		{
			if (!usable(at)) return;
			var old:Control = current;
			if (old && at != _index)
			{
				if (old.pressed) old.pressEnd(false);
				old.focused = false;
				old.redraw();
			}
			_index = at;
			var c:Control = current;
			c.focused = true;
			c.redraw();
		}

		/** handles one input event as the group's listener does (public for mods that route input themselves) */
		public function onInput(event:Object):void
		{
			if (stop == null) return;
			var i:Object = Input.read(event);
			if (!i.nav) return;
			Input.consume(event);
			var c:Control = current;
			if (!c || !usable(_index))
			{
				leave(Input.BACK);
				return;
			}
			if (i.nav == Input.PRESS)
			{
				if (i.down) c.pressStart();
				else if (i.up) c.pressEnd(true);
				return;
			}
			if (c.pressed && (i.down || i.nav == Input.BACK)) c.pressEnd(false);
			if (i.nav == Input.BACK)
			{
				if (i.up) leave(Input.BACK);
				return;
			}
			if (!i.down && !i.repeat) return;
			var to:int = step(_index, i.nav);
			if (to >= 0)
			{
				set(to);
				if (onMove != null) try { onMove(this, current); } catch (e:*) { Log.report("Focus: onMove failed: " + String(e), c.sprite); }
			}
			else if (leaveAt[i.nav]) leave(i.nav);
		}

		/** the next usable control in a direction, or -1 at the edge */
		public function step(from:int, nav:String):int
		{
			var per:int = columns > 0 ? columns : items.length;
			var dx:int = nav == Input.LEFT ? -1 : (nav == Input.RIGHT ? 1 : 0);
			var dy:int = nav == Input.UP ? -1 : (nav == Input.DOWN ? 1 : 0);
			var col:int = from % per;
			var row:int = int(from / per);
			while (true)
			{
				col += dx;
				row += dy;
				if (col < 0 || col >= per || row < 0) return -1;
				var at:int = row * per + col;
				if (at >= items.length) return -1;
				if (usable(at)) return at;
			}
			return -1;
		}

		/** true when no shown renderer of a CLIK list lies below the selected one (overlapping it horizontally) */
		public static function atBottom(list:Object):Boolean
		{
			return edge(list, true);
		}

		public static function atTop(list:Object):Boolean
		{
			return edge(list, false);
		}

		private static function edge(list:Object, bottom:Boolean):Boolean
		{
			if (!list || !("getSelectedRenderer" in list)) return false;
			var sel:DisplayObject = list.getSelectedRenderer() as DisplayObject;
			if (!sel || !sel.stage) return false;
			var sb:Rectangle = sel.getBounds(sel.stage);
			for (var i:int = 0; i < 1000; i++)
			{
				var r:DisplayObject = list.getRendererAt(i) as DisplayObject;
				if (!r) break;
				if (r == sel || !Place.shown(r)) continue;
				var ro:Object = r;
				if ("selectable" in ro && !ro.selectable) continue;
				var rb:Rectangle = r.getBounds(sel.stage);
				if (rb.x >= sb.x + sb.width || rb.x + rb.width <= sb.x) continue;
				if (bottom ? rb.y > sb.y + sb.height / 2 : rb.y + rb.height < sb.y + sb.height / 2) return false;
			}
			return true;
		}

		// the menu closed: the group gives the focus up by itself
		private function onRemoved(e:Event):void
		{
			leave("closed");
		}

		private function usable(at:int):Boolean
		{
			if (at < 0 || at >= items.length) return false;
			var c:Control = items[at] as Control;
			return c != null && !c.disabled && c.sprite.visible;
		}

		private function first():int
		{
			for (var i:int = 0; i < items.length; i++) if (usable(i)) return i;
			return -1;
		}

		private function stageOf():Object
		{
			for (var i:int = 0; i < items.length; i++)
			{
				var c:Control = items[i] as Control;
				if (c && c.sprite.stage) return c.sprite.stage;
			}
			return null;
		}
	}
}
