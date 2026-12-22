package uixl
{
	import flash.display.DisplayObject;
	import flash.display.Sprite;
	import flash.events.Event;
	import flash.events.MouseEvent;
	import flash.utils.Dictionary;
	import flash.utils.getTimer;

	/**
	 * A mod's own button-like element: UIXL keeps its state and handles mouse, keyboard and gamepad; the mod draws it.
	 * There is no look of UIXL's own: draw(c) is called whenever the state or the scale on the screen changes and
	 * draws c.sprite as the mod likes (vector, bitmap, the game's look from uixl.style, anything).
	 *
	 *   var c:Control = new Control(sprite, function(c:Control):void {
	 *       var px:Pixel = Pixel.of(c.sprite);
	 *       c.sprite.graphics.clear();
	 *       px.fill(c.sprite.graphics, 0, 0, px.w(150), px.h(40), c.hover || c.focused ? 0x333333 : 0x111111);
	 *   });
	 *   c.onClick = load;                 // short press: mouse, A, Enter
	 *   c.onHold = save; c.holdMs = 1000; // held: fires once while still held
	 *
	 * States: hover (mouse over), focused (chosen by keyboard or pad, see uixl.Focus), pressed, disabled, active (the
	 * mod's own "selected" or "on"). holdProgress() is 0..1 while pressed, for a fill or a bar. A press let go after
	 * clickMs counts as a hold that was given up when onHold is set (no click).
	 *
	 * A mouse that is not moving does not hover: while the player uses the gamepad, and after uixl.Focus has moved,
	 * the control is hovered again once the mouse moves over it.
	 */
	public class Control
	{
		/** the clock (ms); tests replace it */
		public static var clock:Function = getTimer;

		public var sprite:Sprite;
		public var draw:Function;
		public var onClick:Function;
		public var onHold:Function;
		/** onRightClick(control): right mouse button (Scaleform's MouseEventEx.buttonIdx 1); no press, no click */
		public var onRightClick:Function;
		/** onHover(control, over): the mouse came onto the control (true) or left it (false), e.g. to give up a pad focus */
		public var onHover:Function;
		/** takes no input for a while (a modal edit elsewhere) without looking disabled */
		public var blocked:Boolean;
		public var holdMs:int = 1000;
		public var clickMs:int = 200;
		/** whatever the mod wants to keep with the control */
		public var data:Object;

		public var hover:Boolean;
		public var focused:Boolean;
		public var pressed:Boolean;
		private var _disabled:Boolean;
		private var _active:Boolean;

		private var pressStartedAt:int;
		private var held:Boolean;
		private var mouseStage:Object;
		private var rests:Boolean;         // the mouse is over the control, but does not count as hovering
		private var arrives:Boolean;       // onHover runs, and may move the focus here
		private var stopDevice:Function;   // while it is hovered: ends the listening for the gamepad
		private var restX:Number;
		private var restY:Number;

		private static var sprites:Dictionary = new Dictionary(true);

		public function Control(sprite:Sprite, draw:Function = null)
		{
			this.sprite = sprite;
			this.draw = draw;
			sprites[sprite] = true;
			sprite.mouseChildren = false;
			sprite.addEventListener(MouseEvent.ROLL_OVER, onOver, false, 0, false);
			sprite.addEventListener(MouseEvent.ROLL_OUT, onOut, false, 0, false);
			sprite.addEventListener(MouseEvent.MOUSE_DOWN, onMouseDown, false, 0, false);
			sprite.addEventListener(Event.REMOVED_FROM_STAGE, onRemoved, false, 0, false);
			redraw();
			Pixel.watch(sprite, redraw, Pixel.of(sprite));
		}

		/** the sprite of the control that d is or lies in, or null */
		public static function around(d:DisplayObject):DisplayObject
		{
			while (d && !sprites[d]) d = d.parent;
			return d;
		}

		public function get disabled():Boolean { return _disabled; }

		public function set disabled(v:Boolean):void
		{
			_disabled = v;
			if (v && pressed) pressEnd(false);
			redraw();
		}

		public function get active():Boolean { return _active; }

		public function set active(v:Boolean):void
		{
			_active = v;
			redraw();
		}

		/** 0 when not pressed, else how far the hold is (1 when onHold has fired) */
		public function holdProgress():Number
		{
			if (!pressed) return 0;
			if (held) return 1;
			return Math.min(1, (clock() - pressStartedAt) / Math.max(1, holdMs));
		}

		/** draws again (call it when something the drawing depends on changed) */
		public function redraw():void
		{
			if (draw == null) return;
			try { draw(this); } catch (e:*) { Log.repeated("Control: the draw function failed: " + String(e), sprite); }
		}

		/** a press begins (mouse down, A or Enter down); false when disabled or already pressed */
		public function pressStart():Boolean
		{
			if (_disabled || blocked || pressed) return false;
			pressed = true;
			held = false;
			pressStartedAt = clock();
			// frames only while a hold is running: a control without onHold has nothing that changes while pressed
			if (onHold != null) sprite.addEventListener(Event.ENTER_FRAME, onFrame, false, 0, false);
			redraw();
			return true;
		}

		/** the press ends; inside: let go on the control (a click if short enough), else given up */
		public function pressEnd(inside:Boolean = true):void
		{
			if (!pressed) return;
			tick();
			sprite.removeEventListener(Event.ENTER_FRAME, onFrame);
			pressed = false;
			var time:int = clock() - pressStartedAt;
			var wasHeld:Boolean = held;
			held = false;
			if (inside && !wasHeld && !_disabled && (onHold == null || time < clickMs)) fire(onClick);
			redraw();
		}

		/** checks the hold (also called every frame while pressed) */
		public function tick():void
		{
			if (!pressed || held || onHold == null) return;
			if (clock() - pressStartedAt >= holdMs)
			{
				held = true;
				sprite.removeEventListener(Event.ENTER_FRAME, onFrame);   // the hold is done: nothing moves until the release
				fire(onHold);
			}
		}

		private function fire(fn:Function, ... args):void
		{
			if (fn == null) return;
			try { fn.apply(null, [this].concat(args)); } catch (e:*) { Log.report("Control: the function failed: " + String(e), sprite); }
		}

		private function onFrame(e:Event):void
		{
			tick();
			if (pressed) redraw();
		}

		private function onOver(e:MouseEvent):void
		{
			if (Input.isPad) wait();   // the control came to the mouse, not the mouse to the control
			else over();
		}

		private function over():void
		{
			wake();
			if (stopDevice != null) stopDevice();
			hover = true;
			arrives = true;
			stopDevice = Input.onDevice(sprite, function(pad:Boolean):void { if (pad) rest(); });
			fire(onHover, true);
			arrives = false;
			redraw();
		}

		/** the player uses keys now: no longer hovered until the mouse moves */
		internal function rest():void
		{
			if (!hover || arrives || pressed || !sprite.stage) return;
			wait();
			unhover();
		}

		private function unhover():void
		{
			endHover();
			fire(onHover, false);
			redraw();
		}

		private function endHover():void
		{
			hover = false;
			if (stopDevice != null) stopDevice();
			stopDevice = null;
		}

		private function wait():void
		{
			rests = true;
			restX = sprite.stage ? sprite.stage.mouseX : 0;
			restY = sprite.stage ? sprite.stage.mouseY : 0;
			sprite.addEventListener(MouseEvent.MOUSE_MOVE, onMove, false, 0, false);
		}

		private function wake():void
		{
			rests = false;
			sprite.removeEventListener(MouseEvent.MOUSE_MOVE, onMove);
		}

		// Scaleform also sends this when something moves under a mouse that is not moving
		private function onMove(e:MouseEvent):void
		{
			if (e.stageX != restX || e.stageY != restY) over();
		}

		private function onOut(e:MouseEvent):void
		{
			wake();
			if (hover) unhover();
		}

		private function onMouseDown(e:MouseEvent):void
		{
			if (rests) over();
			var o:Object = e;
			if (o.hasOwnProperty("buttonIdx") && o.buttonIdx == 1)
			{
				if (!_disabled && !blocked) fire(onRightClick);
				return;
			}
			if (!pressStart() || !sprite.stage) return;
			mouseStage = sprite.stage;
			mouseStage.addEventListener(MouseEvent.MOUSE_UP, onMouseUp, false, 0, false);
		}

		private function onMouseUp(e:MouseEvent):void
		{
			if (mouseStage) mouseStage.removeEventListener(MouseEvent.MOUSE_UP, onMouseUp);
			mouseStage = null;
			pressEnd(hover);
		}

		private function onRemoved(e:Event):void
		{
			if (mouseStage) mouseStage.removeEventListener(MouseEvent.MOUSE_UP, onMouseUp);
			mouseStage = null;
			wake();
			endHover();
			if (pressed) pressEnd(false);
		}
	}
}
