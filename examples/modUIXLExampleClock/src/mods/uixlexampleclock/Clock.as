package mods.uixlexampleclock
{
	import flash.display.DisplayObject;
	import flash.display.DisplayObjectContainer;
	import flash.geom.Rectangle;
	import flash.text.TextField;
	import flash.text.TextFieldAutoSize;

	import uixl.Frame;
	import uixl.Place;
	import uixl.State;
	import uixl.style.Game;

	/**
	 * A clock under the minimap: "14:05   (real 21:37)", the game time and, in brackets, the time of the PC.
	 *
	 * How the parts work together:
	 *   clock.yaml      !after on configUI builds the clock once; !add puts the method uixlClockSet into the
	 *                   minimap's class, so that WitcherScript can call it
	 *   uixlClock.ws    a wrap on the minimap's OnTick calls uixlClockSet whenever the game minute changes
	 *   this class      afterConfigUI makes the text and its plate, set writes the time
	 *
	 * Behind the text lies ClockPlate, a symbol of the mod's own .swf: "new ClockPlate()" makes one, UIXL copies the
	 * symbol into the UI file. Both fade in over 30 frames (uixl.Frame). What the mod keeps per minimap (the text and
	 * the plate) lives in uixl.State, not in static fields: the HUD can be built more than once.
	 */
	public class Clock
	{
		// !after HudModuleMinimap2.configUI: self is the minimap module
		public static function afterConfigUI(self:Object):void
		{
			var module:DisplayObjectContainer = self as DisplayObjectContainer;
			if (!module) return;
			var field:TextField = new TextField();
			field.autoSize = TextFieldAutoSize.LEFT;
			field.selectable = false;
			field.mouseEnabled = false;
			// colour of the minimap's distance text; the game's font by its name ($NormalFont), so the text does not
			// show as blocks even where the model field is missing (another minimap mod)
			var model:Object = self.mcDistanceQuest ? self.mcDistanceQuest.tfDistance : null;
			Game.textLike(field, model, {font: "$NormalFont", size: 20});
			field.text = "--:--";           // until the script sends the first time
			var plate:ClockPlate = new ClockPlate();
			module.addChild(plate);
			module.addChild(field);
			var s:Object = State.of(self);
			s.uixlClock = field;
			s.uixlClockPlate = plate;
			place(field, plate, module);
			plate.alpha = field.alpha = 0;
			// called on 30 frames in a row (n = 0 .. 29); returning true would stop early
			Frame.repeat(field, 30, function(n:int):Boolean {
				plate.alpha = field.alpha = (n + 1) / 30;
				return false;
			});
		}

		// !add HudModuleMinimap2.uixlClockSet(hours, minutes): called by WitcherScript; self is the module, then the
		// arguments as the script sends them
		public static function set(self:Object, hours:int, minutes:int):void
		{
			var s:Object = State.of(self);
			var field:TextField = s.uixlClock as TextField;
			if (!field) return;
			var now:Date = new Date();
			field.text = two(hours) + ":" + two(minutes) + "   (real " + two(now.hours) + ":" + two(now.minutes) + ")";
			// the text got wider or narrower: centre it again
			place(field, s.uixlClockPlate as DisplayObject, self as DisplayObjectContainer);
		}

		// centred under the round map. Its mask is the map's outline, but hidden (configUI sets visible = false), so
		// Place.below (which counts only what is shown) does not see it: its bounds are read directly. Without the mask
		// (another minimap mod) the clock goes under the player marker, the map's centre.
		private static function place(field:TextField, plate:DisplayObject, module:DisplayObjectContainer):void
		{
			var map:DisplayObject = null;   // declared fields: read them directly (hasOwnProperty does not see them in the game)
			var marker:DisplayObject = null;
			try { map = module["mcCommonMapMask"] as DisplayObject; } catch (e:*) {}
			try { marker = module["mcPlayerMarker"] as DisplayObject; } catch (e:*) {}
			var r:Rectangle = map ? map.getBounds(module) : null;
			if (r && r.width > 0) Place.at(field, r.x + (r.width - field.width) / 2, r.bottom + 12);
			else if (marker) Place.at(field, marker.x - field.width / 2, marker.y + 120);
			else return;
			if (!plate) return;
			// the plate: 12 units more than the text on the left and right, 4 above and below
			plate.width = field.width + 24;
			plate.height = field.height + 8;
			plate.x = field.x - 12;
			plate.y = field.y - 4;
		}

		private static function two(n:int):String
		{
			return n < 10 ? "0" + n : String(n);
		}
	}
}
