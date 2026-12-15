package uixl
{
	import flash.display.DisplayObject;
	import flash.events.Event;
	import flash.geom.Rectangle;

	/**
	 * Keyboard and gamepad for a group of controls (uixl.Control). While the group has the focus it takes the
	 * arrows (or W, A, S, D, the left stick, the D-pad), A/Enter and B/Escape before the game (uixl.Input.listen), also at an edge it does not leave (leaveAt
	 * false: the arrow is used up, the game does not see it); everything else passes on to the game.
	 *
	 *   var f:Focus = new Focus([c1, c2, c3], 0);       // 0: one row; n: n columns, rows below each other
	 *   f.onLeave = function(f:Focus, how:String):void { ... give the game its selection back ... };
	 *   f.enter();                                       // e.g. when "down" leaves the game's lowest slot
	 *
	 * Arrows move between visible, enabled controls; past the edge the group is left with that direction (how: Input.UP,
	 * DOWN, LEFT, RIGHT), B or Escape leave with Input.BACK. A and Enter press the focused control (click or hold, as the
	 * mouse). When the controls leave the stage (the menu closes), the group leaves with "closed".
	 *
	 * Focus.join connects the group with a list of the game (inventory, skills). Where the game has no list with a
	 * selectedIndex (the map), the mod calls enter and leave itself.
	 */
	public class Focus
	{
		public var items:Array;
		/** 0: one row; n > 0: n per row */
		public var columns:int;
		/** onEnter(focus) after the group got the focus: a sound, or focus.set(i) to begin with another control */
		public var onEnter:Function;
		/** onLeave(focus, how) */
		public var onLeave:Function;
		/** onMove(focus, control) after the focus moved inside the group (a sound, say) */
		public var onMove:Function;
		/** how the group leaves at an edge; false keeps the focus at the edge in that direction */
		public var leaveAt:Object = {up: true, down: true, left: false, right: false};


		private static const LEFT_STICK_AXIS:int = 1000;

		private var _index:int = -1;
		private var stop:Function;
		private var watched:DisplayObject;
		private var cameBy:String;      // join: the direction that led into the group, and what leads back
		private var goBack:Function;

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
			if (!begin(at)) return false;
			entered();
			return true;
		}

		private function entered():void
		{
			if (onEnter == null) return;
			try { onEnter(this); } catch (e:*) { Log.report("Focus: onEnter failed: " + String(e), current ? current.sprite : null); }
		}

		private function begin(at:int):Boolean
		{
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
			var back:Function = goBack;
			goBack = null;
			cameBy = null;
			if (back != null && how != "closed") back();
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
			// The D-pad comes twice: as dpad_... and then as the arrow key, which is the one that counts
			if (i.navCode && i.navCode.indexOf("dpad_") == 0)
			{
				Input.consume(event);
				return;
			}
			// the left stick comes as an axis too, which the skill tree moves with; its return to the middle passes
			if (i.code == LEFT_STICK_AXIS && event.details.value && (event.details.value.xvalue != 0 || event.details.value.yvalue != 0))
			{
				Input.consume(event);
				return;
			}
			i.nav = arrow(i);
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
			else if (leaveAt[i.nav] && i.nav != cameBy)
			{
				untilRelease(c.sprite.stage, i);
				leave(i.nav);
			}
		}

		// The arrow that left the group is still held: its repeats would move on in the game's list
		private static function untilRelease(stage:Object, key:Object):void
		{
			var stop:Function = Input.listen(stage, function(e:Object):void {
				var i:Object = Input.read(e);
				if (i.navCode != key.navCode || i.code != key.code) return;
				if (!i.down) Input.consume(e);
				if (i.down || i.up) stop();
			});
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

		/**
		 * Connects one of the game's lists with a group of the mod: a press in the direction dir (Input.DOWN, UP, LEFT,
		 * RIGHT) that finds nothing more in the list goes into the group; when the group is left, the list gets its
		 * selection back.
		 *
		 *   Focus.join(self.mcPlayerInventory.mcListContainer.mcPlayerGrid, Input.DOWN, group);
		 *
		 * For lists with selectedIndex. A group entered this way is not left in the direction dir. A key that is held
		 * down stops at the edge of the list. options, all optional:
		 *   at     the control to begin with (default: the first usable one)
		 *   park   false: the list keeps its selection meanwhile (default: none, selectedIndex -1, also when the game
		 *          fills the list again and selects something; the mouse may select)
		 *   when   function():Boolean, whether the group may be entered now
		 *   edge   function(list):Boolean, for lists that go on at their other end and so never stop by themselves (the
		 *          skill slots): whether the selection is at the edge now, asked before the list gets the key.
		 *          Focus.atTop and Focus.atBottom fit
		 * Returns a function that ends the connection. Several lists may lead to the same group.
		 */
		public static function join(list:Object, dir:String, group:Focus, options:Object = null):Function
		{
			var d:DisplayObject = list as DisplayObject;
			var type:String = Input.eventType();
			if (!d || !group || !type) return function():void {};
			var stage:Object = null;
			var stopEarly:Function = null;
			var before:int = -1;
			var pending:Boolean = false;
			var hold:Function = null;
			var when:Function = options ? options.when : null;
			var edge:Function = options ? options.edge : null;
			var at:int = options && options.at != null ? int(options.at) : -1;
			var parks:Boolean = !(options && options.park === false);
			// before the list gets the key
			var early:Function = function(e:Event):void {
				pending = false;
				if (group.active) return;
				var i:Object = Input.read(e);
				if (!i.down || arrow(i) != dir) return;
				before = list.selectedIndex;
				if (edge == null)
				{
					pending = true;
					return;
				}
				var there:Boolean = false;
				try { there = before >= 0 && edge(list) == true; } catch (err:*) { Log.report("Focus.join: edge failed: " + String(err), d); }
				if (there) go(e);
			};
			// After the list had the key and before the menu has it (CoreMenu.handleInputNavigate, priority -10), which
			// goes to the next module or closes with it: nothing took the key, nothing moved, so this is the edge.
			// A selection that is gone (-1) was taken by another mod, which has the focus now
			var late:Function = function(e:Event):void {
				if (!pending) return;
				pending = false;
				go(e);
			};
			var go:Function = function(e:Event):void {
				if (Object(e).handled == true || list.selectedIndex != before || !Place.shown(d)) return;
				var has:int = moduleFocus(d);
				if (has == 0 || (has < 0 && before < 0)) return;
				if (when != null)
				{
					var may:Boolean = false;
					try { may = when() == true; } catch (err:*) { Log.report("Focus.join: when failed: " + String(err), d); }
					if (!may) return;
				}
				if (!group.begin(at)) return;
				Input.consume(e);
				group.cameBy = dir;
				if (before < 0 || !parks)
				{
					group.entered();
					return;
				}
				var was:int = before;
				if (hold != null) hold();
				group.goBack = function():void {
					if (hold != null) hold();
					hold = null;
					giveBack(list, was);
				};
				list.selectedIndex = -1;
				hold = park(list, group);
				group.entered();
			};
			var on:Function = function(e:Event = null):void {
				if (stage || !d.stage) return;
				stage = d.stage;
				stopEarly = Input.listen(stage, early);
				stage.addEventListener(type, late, false, -9, false);
			};
			var off:Function = function(e:Event = null):void {
				if (!stage) return;
				stopEarly();
				stage.removeEventListener(type, late, false);
				stage = null;
				pending = false;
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

		// The game selects something when it fills a list again. Two things would look selected, and the way back would lead
		// to the wrong one: takes it off again while the group has the focus, unless the mouse has selected it
		private static function park(list:Object, group:Focus):Function
		{
			var d:DisplayObject = list as DisplayObject;
			var x:Number = d.stage.mouseX;
			var y:Number = d.stage.mouseY;
			var stop:Function = Ticker.on(d, function(first:Boolean):void {
				if (first) return;
				if (!group.active)
				{
					stop();
					return;
				}
				var moved:Boolean = d.stage.mouseX != x || d.stage.mouseY != y;
				x = d.stage.mouseX;
				y = d.stage.mouseY;
				if (list.selectedIndex < 0) return;
				var at:DisplayObject = "getSelectedRenderer" in list ? list.getSelectedRenderer() as DisplayObject : d;
				if (moved && at && at.hitTestPoint(x, y)) stop();
				else list.selectedIndex = -1;
			});
			return stop;
		}

		// nav, with W, A, S and D as the arrows, as the game's menus take them
		private static function arrow(i:Object):String
		{
			if (i.nav || i.pad) return i.nav;
			if (i.code == 87) return Input.UP;
			if (i.code == 65) return Input.LEFT;
			if (i.code == 83) return Input.DOWN;
			if (i.code == 68) return Input.RIGHT;
			return null;
		}

		// A menu is made of modules, one of which has the focus; the lists of the others keep their selectedIndex.
		// 1: the module of d has it, 0: it has not, -1: d is in no module
		private static function moduleFocus(d:DisplayObject):int
		{
			for (var p:Object = d.parent; p; p = p.parent)
				if ("dataBindingKey" in p && "focused" in p) return p.focused > 0 ? 1 : 0;
			return -1;
		}

		// unless something has selected since (the mouse), or the list got shorter
		private static function giveBack(list:Object, was:int):void
		{
			if (!list.stage || list.selectedIndex >= 0) return;
			try
			{
				if ("getRenderersLength" in list) was = Math.min(was, list.getRenderersLength() - 1);
				list.selectedIndex = was;
				if (list.selectedIndex < 0 && "findSelection" in list) list.findSelection();
			}
			catch (e:*) { Log.report("Focus.join: the list does not take its selection back: " + String(e), list); }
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
