package uixl.style
{
	import flash.display.Graphics;
	import flash.text.TextField;
	import flash.text.TextFormat;
	import flash.utils.getDefinitionByName;
	import uixl.Control;
	import uixl.Pixel;
	import uixl.State;
	import uixl.Text;

	/**
	 * The game's look, rebuilt in whole screen pixels: a choice for mods that want it, nothing the rest of UIXL needs.
	 * The values are measured from the game's UI files; every one can be changed per call (opts), so a mod can start
	 * from the game's look and make it its own.
	 *
	 *   var c:Control = new Control(sprite, Game.slotDraw(155, 42));      // a button that looks like a skill slot
	 *   Game.band(g, Pixel.of(panel), 0, 0, px.w(400), px.h(60));          // the frame of the map's region name
	 *   Game.textLike(myField, self.mcTooltip.tfTitle);                   // the font of one of the game's text fields
	 *   new Control(sprite, function(c:Control):void { Game.button(c, 155, 42, {label: field, text: "Load"}); });
	 *
	 * button draws a whole control as the map's region name band for every state (hover, focused, active, pressed with
	 * the hold growing, disabled, editing, lit or not) with its label in gold capitals. Frame and text colour come from
	 * the game; the colours of hover, active and hold are not measured (the band has no such states in the game).
	 */
	public class Game
	{
		// skill slot (panel_character): thin outer line, inner line with stepped corners, dark fill
		public static const SLOT_FILL:uint = 0x0B0B0B;
		public static const SLOT_FILL_ALPHA:Number = 0.75;
		public static const SLOT_FILL_HOVER:uint = 0x1A1917;
		public static const SLOT_FILL_HOVER_ALPHA:Number = 0.9;
		public static const SLOT_OUTER:uint = 0x4A4741;
		public static const SLOT_OUTER_HOVER:uint = 0x8C8576;
		public static const SLOT_OUTER_ACTIVE:uint = 0xB9AE92;
		public static const SLOT_INNER:uint = 0x6E685C;
		public static const SLOT_INNER_LIT:uint = 0xCFC3A3;
		public static const SLOT_INSET:Number = 3;
		public static const SLOT_STEP:Number = 4;

		// button (button(): the band below with the region name's text; the text colour is measured from a screenshot of
		// the map, the hover, active and hold colours are not measured: the band has no such states in the game)
		public static const BUTTON_TEXT:uint = 0xF5D2A0;
		public static const BUTTON_TEXT_DIM:uint = 0x8A7A62;
		public static const BUTTON_LINE_HOVER:uint = 0x7A604C;
		public static const BUTTON_LINE_ACTIVE:uint = 0xB8956A;
		public static const BUTTON_HOLD_FILL:uint = 0xF5D2A0;
		public static const BUTTON_HOLD_FILL_ALPHA:Number = 0.15;
		public static const DISABLED_ALPHA:Number = 0.45;
		public static const FONT_MAX:int = 20;
		public static const FONT_MIN:int = 12;

		// band (panel_worldmap, shape 812: region name, "[F] change tracked quest")
		public static const BAND_FILL:uint = 0x0E0D0C;
		public static const BAND_FILL_ALPHA:Number = 0.8980392;
		public static const BAND_LINE:uint = 0x45362D;
		public static const BAND_LINE_W:Number = 0.9;
		public static const BAND_INNER:Number = 2.0;
		public static const BAND_STEP:Number = 6.1;

		/**
		 * The skill slot's frame, W x H screen pixels at (0, 0). state: hover, active (thicker, brighter outer line),
		 * lit (bright inner line; default: hover or active), outer (a colour that overrides the outer line, e.g. white
		 * while editing). opts may change any SLOT_ value by its name in lower case: fill, fillAlpha, fillHover,
		 * fillHoverAlpha, outer, outerHover, outerActive, inner, innerLit, inset, step.
		 */
		public static function slot(g:Graphics, px:Pixel, W:int, H:int, state:Object = null, opts:Object = null):void
		{
			var st:Object = state ? state : {};
			var o:Object = opts ? opts : {};
			var hover:Boolean = st.hover == true;
			var active:Boolean = st.active == true;
			var lit:Boolean = "lit" in st ? st.lit == true : (hover || active);
			var b:int = active ? 2 : 1;
			var outer:uint = "outer" in st ? uint(st.outer) : (active ? val(o, "outerActive", SLOT_OUTER_ACTIVE) : (hover ? val(o, "outerHover", SLOT_OUTER_HOVER) : val(o, "outer", SLOT_OUTER)));
			px.fill(g, b, b, W - 2 * b, H - 2 * b, hover ? val(o, "fillHover", SLOT_FILL_HOVER) : val(o, "fill", SLOT_FILL),
				hover ? val(o, "fillHoverAlpha", SLOT_FILL_HOVER_ALPHA) : val(o, "fillAlpha", SLOT_FILL_ALPHA));
			px.frame(g, 0, 0, W, H, b, outer, 1);
			// inner line with its corners stepped inwards; the same distance to every edge
			var k:Number = Math.min(px.kx, px.ky);
			var i:int = Math.round(val(o, "inset", SLOT_INSET) * k) + 1;
			var c:int = Math.round(val(o, "step", SLOT_STEP) * k);
			var x0:int = i;
			var y0:int = i;
			var x1:int = W - i - 1;
			var y1:int = H - i - 1;
			if (x1 - x0 < 2 * c + 2 || y1 - y0 < 2 * c + 2) return;
			var col:uint = lit ? val(o, "innerLit", SLOT_INNER_LIT) : val(o, "inner", SLOT_INNER);
			g.lineStyle();
			g.beginFill(col, 1);
			px.rect(g, x0 + c, y0, x1 - x0 - 2 * c + 1, 1);
			px.rect(g, x0 + c, y1, x1 - x0 - 2 * c + 1, 1);
			px.rect(g, x0, y0 + c, 1, y1 - y0 - 2 * c + 1);
			px.rect(g, x1, y0 + c, 1, y1 - y0 - 2 * c + 1);
			px.rect(g, x0 + c, y0 + 1, 1, c);
			px.rect(g, x0 + 1, y0 + c, c - 1, 1);
			px.rect(g, x1 - c, y0 + 1, 1, c);
			px.rect(g, x1 - c + 1, y0 + c, c - 1, 1);
			px.rect(g, x0 + c, y1 - c, 1, c);
			px.rect(g, x0 + 1, y1 - c, c - 1, 1);
			px.rect(g, x1 - c, y1 - c, 1, c);
			px.rect(g, x1 - c + 1, y1 - c, c - 1, 1);
			g.endFill();
		}

		/**
		 * A draw function for uixl.Control: the skill slot at width x height units of the control's sprite. The state
		 * comes from the control (hover or focused: hover; active; pressed: lit). opts as for slot.
		 */
		public static function slotDraw(width:Number, height:Number, opts:Object = null):Function
		{
			return function(c:Control):void {
				var px:Pixel = Pixel.of(c.sprite);
				var g:Graphics = c.sprite.graphics;
				g.clear();
				var st:Object = {hover: c.hover || c.focused, active: c.active, lit: c.hover || c.focused || c.active || c.pressed};
				slot(g, px, px.w(width), px.h(height), st, opts);
				if (c.disabled) c.sprite.alpha = 0.5;
				else c.sprite.alpha = 1;
			};
		}

		/**
		 * A control drawn as the band of the map's region name (as "SKELLIGE"), width x height units, in every state:
		 *   normal: band frame, gold capitals; not lit: dimmed text
		 *   hover or focused: brighter lines (not when disabled); c.active: gold lines; c.disabled: dimmed
		 *   c.pressed with c.onHold: a fill that grows from holdFrom (ms, default c.clickMs) to c.holdMs
		 *   editing: gold lines, text with a cursor
		 * opts: lit (default true), editing, label (a TextField in the control: text, colour, size to fit, centred), text,
		 * upper (capitals as the region name; default false: the text as given), fontMax, fontMin, any value of band's opts and of the
		 * BUTTON_ values by name (line, lineHover, lineActive, textColor, textDim, holdFill, holdFillAlpha, disabledAlpha).
		 */
		public static function button(c:Control, width:Number, height:Number, opts:Object = null):void
		{
			var o:Object = opts ? opts : {};
			var lit:Boolean = "lit" in o ? o.lit == true : true;
			var editing:Boolean = o.editing == true;
			var px:Pixel = Pixel.of(c.sprite);
			var g:Graphics = c.sprite.graphics;
			var W:int = px.w(width);
			var H:int = px.h(height);
			g.clear();
			var line:uint = val(o, "line", BAND_LINE);
			if ((c.hover || c.focused) && !c.disabled) line = val(o, "lineHover", BUTTON_LINE_HOVER);
			if (c.active || editing) line = val(o, "lineActive", BUTTON_LINE_ACTIVE);
			var bo:Object = {};
			for (var k:String in o) bo[k] = o[k];
			bo.line = line;
			band(g, px, 0, 0, W, H, bo);
			if (c.pressed && c.onHold != null)
			{
				var from:Number = val(o, "holdFrom", c.clickMs);
				var p:Number = (c.holdProgress() * c.holdMs - from) / Math.max(1, c.holdMs - from);
				if (p > 0 && p < 1)
				{
					var ix:int = Math.round(val(o, "inner", BAND_INNER) * px.kx) + px.lineX(BAND_LINE_W) + 1;
					var iy:int = Math.round(val(o, "inner", BAND_INNER) * px.ky) + px.lineY(BAND_LINE_W) + 1;
					px.fill(g, ix, iy, Math.round((W - 2 * ix) * p), H - 2 * iy, val(o, "holdFill", BUTTON_HOLD_FILL), val(o, "holdFillAlpha", BUTTON_HOLD_FILL_ALPHA));
				}
			}
			c.sprite.alpha = c.disabled ? val(o, "disabledAlpha", DISABLED_ALPHA) : 1;
			var label:TextField = o.label as TextField;
			if (!label) return;
			var text:String = "text" in o ? String(o.text) : label.text;
			if (val(o, "upper", false)) text = upper(text);
			text = editing ? text + "_" : text;
			var color:uint = lit || editing ? val(o, "textColor", BUTTON_TEXT) : val(o, "textDim", BUTTON_TEXT_DIM);
			if (label.textColor != color) label.textColor = color;
			// the label only when its text or size changed (hover, focus and the hold leave it as it is)
			var key:String = text + "|" + W + "x" + H;
			var st:Object = State.of(label);
			if (st["uixl$button"] == key) return;
			st["uixl$button"] = key;
			label.text = text;
			label.textColor = color;
			Text.centre(label, px, W, H);   // the width first, so the size fits it
			Text.fit(label, val(o, "fontMax", FONT_MAX), val(o, "fontMin", FONT_MIN));
			Text.centre(label, px, W, H);
		}

		// capitals as the game makes them (CommonUtils.toUpperCaseSafe keeps special letters), else toUpperCase
		private static function upper(s:String):String
		{
			try
			{
				var cu:Object = getDefinitionByName("red.game.witcher3.utils.CommonUtils");
				return String(cu.toUpperCaseSafe(s));
			}
			catch (e:*) {}
			return s.toUpperCase();
		}

		/**
		 * The band of the map's region name at (X, Y), W x H screen pixels: fill, outer line, inner line with stepped
		 * corners. opts: fill, fillAlpha, line, lineW, inner, step (units, as the BAND_ values).
		 */
		public static function band(g:Graphics, px:Pixel, X:int, Y:int, W:int, H:int, opts:Object = null):void
		{
			var o:Object = opts ? opts : {};
			var color:uint = val(o, "line", BAND_LINE);
			var lx:int = px.lineX(val(o, "lineW", BAND_LINE_W));
			var ly:int = px.lineY(val(o, "lineW", BAND_LINE_W));
			var ix:int = Math.round(val(o, "inner", BAND_INNER) * px.kx);
			var iy:int = Math.round(val(o, "inner", BAND_INNER) * px.ky);
			var cx:int = Math.round(val(o, "step", BAND_STEP) * px.kx);
			var cy:int = Math.round(val(o, "step", BAND_STEP) * px.ky);
			px.fill(g, X, Y, W, H, val(o, "fill", BAND_FILL), val(o, "fillAlpha", BAND_FILL_ALPHA));
			px.frameXY(g, X, Y, W, H, lx, ly, color, 1);
			if (W < 2 * cx + 2 || H < 2 * cy + 2) return;
			// inner line between the steps, then the steps: in from the line to the corner point, out to the side
			px.fill(g, X + cx, Y + iy, W - 2 * cx, ly, color);
			px.fill(g, X + cx, Y + H - iy - ly, W - 2 * cx, ly, color);
			px.fill(g, X + ix, Y + cy, lx, H - 2 * cy, color);
			px.fill(g, X + W - ix - lx, Y + cy, lx, H - 2 * cy, color);
			px.fill(g, X + cx, Y + iy + ly, lx, cy - iy, color);
			px.fill(g, X + ix, Y + cy, cx - ix, ly, color);
			px.fill(g, X + W - cx - lx, Y + iy + ly, lx, cy - iy, color);
			px.fill(g, X + W - cx, Y + cy, cx - ix, ly, color);
			px.fill(g, X + cx, Y + H - cy - ly, lx, cy - iy, color);
			px.fill(g, X + ix, Y + H - cy - ly, cx - ix, ly, color);
			px.fill(g, X + W - cx - lx, Y + H - cy - ly, lx, cy - iy, color);
			px.fill(g, X + W - cx, Y + H - cy - ly, cx - ix, ly, color);
		}

		/**
		 * Gives field the font, size and colour of one of the game's text fields (read at run time, so font and
		 * language mods are followed). Changes in opts: font, align, size, color, bold, italic, leading, letterSpacing.
		 * Returns the format.
		 */
		public static function textLike(field:TextField, model:Object, opts:Object = null):TextFormat
		{
			var fmt:TextFormat = null;
			var m:TextField = model as TextField;
			if (m)
			{
				// an empty field (the pause menu's version text in the game) answers getTextFormat without its font
				try { fmt = m.length > 0 ? m.getTextFormat() : m.defaultTextFormat; } catch (e:*) {}
				if (fmt) field.embedFonts = m.embedFonts;
			}
			if (!fmt) fmt = new TextFormat();
			if (opts)
			{
				if ("font" in opts) fmt.font = opts.font;
				if ("align" in opts) fmt.align = opts.align;
				if ("size" in opts) fmt.size = opts.size;
				if ("color" in opts) fmt.color = opts.color;
				if ("bold" in opts) fmt.bold = opts.bold;
				if ("italic" in opts) fmt.italic = opts.italic;
				if ("leading" in opts) fmt.leading = opts.leading;
				if ("letterSpacing" in opts) fmt.letterSpacing = opts.letterSpacing;
			}
			field.defaultTextFormat = fmt;
			if (field.length > 0) field.setTextFormat(fmt);
			return fmt;
		}

		private static function val(o:Object, name:String, fallback:*):*
		{
			return name in o ? o[name] : fallback;
		}
	}
}
