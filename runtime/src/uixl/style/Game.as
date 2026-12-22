package uixl.style
{
	import flash.display.Graphics;
	import flash.display.Shape;
	import flash.text.TextField;
	import flash.text.TextFormat;
	import flash.utils.getDefinitionByName;
	import flash.utils.getTimer;
	import uixl.Control;
	import uixl.Pixel;
	import uixl.State;
	import uixl.Text;
	import uixl.TextEntry;
	import uixl.Ticker;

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
	 * the game; so does the marker of a hovered or focused one (the map's pin category);
	 * the colours of active and hold are UIXL's (the band has no such states in the game).
	 */
	public class Game
	{
		// skill slot (panel_character_dupe, shape 614): a brown line, a dark one further in and no fill; the frame is the same in every state
		public static const SLOT_FILL:uint = 0x0E0D0C;
		public static const SLOT_FILL_ALPHA:Number = 0;
		public static const SLOT_FILL_HOVER:uint = 0x0E0D0C;
		public static const SLOT_FILL_HOVER_ALPHA:Number = 0;
		public static const SLOT_OUTER:uint = 0x45362D;
		public static const SLOT_OUTER_HOVER:uint = 0x45362D;
		public static const SLOT_OUTER_ACTIVE:uint = 0x45362D;
		public static const SLOT_INNER:uint = 0x212121;
		public static const SLOT_INNER_LIT:uint = 0x212121;
		public static const SLOT_LINE_W:Number = 1.1;
		public static const SLOT_INSET:Number = 1.34;    // between the two lines
		public static const SLOT_STEP:Number = 3.78;

		// The marker of the selected slot (shape 511): two such lines around the frame, white, fading in and out. The band's
		// (the map's pin category, shape 609) lies over its frame. In the game the white lines miss the brown ones by a
		// fraction of a unit; here they cover them exactly: the band's marker has the band's lines, and the corners of the
		// slot's marker end on the corners of the slot.
		public static const MARKER_LINE:uint = 0xFFFFFF;
		public static const MARKER_OUT:Number = 6;      // how far outside the frame
		public static const MARKER_INNER:Number = 2.85;   // 2.7, 3, 3.15 and 2.55 on the four sides; 9 slices, so never scaled
		private static const MARKER_FADE_MS:int = 1500;
		private static const MARKER_FRAME_MS:int = 25;  // 40 frames a second, 35 of them down to half and up again

		// button (button(): the band below with the region name's text; the text colour is that of
		// the name's field; the dimmed, active and hold colours are UIXL's: the band has no such states in the game)
		public static const BUTTON_TEXT:uint = 0xA08968;
		public static const BUTTON_TEXT_DIM:uint = 0x8A7A62;
		public static const BUTTON_LINE_HOVER:uint = 0x45362D;    // the band's: the marker shows the hover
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
		 * The skill slot's frame, W x H screen pixels at (0, 0). With hover or active in state also the marker of the
		 * selected slot around it, MARKER_OUT units outside. outer in state overrides the outer line's colour, lit takes
		 * innerLit for the inner line. opts may change any SLOT_ value by its name in lower case: fill, fillAlpha,
		 * fillHover, fillHoverAlpha, outer, outerHover, outerActive, inner, innerLit, inset, step, lineW.
		 */
		public static function slot(g:Graphics, px:Pixel, W:int, H:int, state:Object = null, opts:Object = null):void
		{
			slotFrame(g, px, W, H, state ? state : {}, opts ? opts : {});
			if (state && (state.hover == true || state.active == true)) marker(g, px, W, H, opts ? opts : {});
		}

		private static function slotFrame(g:Graphics, px:Pixel, W:int, H:int, st:Object, o:Object):void
		{
			var hover:Boolean = st.hover == true;
			var active:Boolean = st.active == true;
			var lit:Boolean = "lit" in st ? st.lit == true : (hover || active);
			var outer:uint = "outer" in st ? uint(st.outer) : (active ? val(o, "outerActive", SLOT_OUTER_ACTIVE) : (hover ? val(o, "outerHover", SLOT_OUTER_HOVER) : val(o, "outer", SLOT_OUTER)));
			// also without a visible fill: it makes the whole slot react to the mouse, as in the game
			px.fill(g, 0, 0, W, H, hover ? val(o, "fillHover", SLOT_FILL_HOVER) : val(o, "fill", SLOT_FILL),
				hover ? val(o, "fillHoverAlpha", SLOT_FILL_HOVER_ALPHA) : val(o, "fillAlpha", SLOT_FILL_ALPHA));
			var line:Number = val(o, "lineW", SLOT_LINE_W);
			var inner:Number = line + val(o, "inset", SLOT_INSET);
			lines(g, px, 0, 0, W, H, line, inner, inner + val(o, "step", SLOT_STEP), outer,
				lit ? val(o, "innerLit", SLOT_INNER_LIT) : val(o, "inner", SLOT_INNER));
		}

		private static function marker(g:Graphics, px:Pixel, W:int, H:int, o:Object, onBand:Boolean = false):void
		{
			if (onBand)
			{
				lines(g, px, 0, 0, W, H, val(o, "lineW", BAND_LINE_W), val(o, "inner", BAND_INNER), val(o, "step", BAND_STEP), MARKER_LINE, MARKER_LINE);
				return;
			}
			var x:int = px.w(MARKER_OUT);
			var y:int = px.h(MARKER_OUT);
			lines(g, px, -x, -y, W + 2 * x, H + 2 * y, val(o, "lineW", SLOT_LINE_W), MARKER_INNER, MARKER_OUT, MARKER_LINE, MARKER_LINE);
		}

		/**
		 * A draw function for uixl.Control: the skill slot at width x height units of the control's sprite. A hovered,
		 * focused or active control has the marker of the game's selected slot, which fades in and out as there; a
		 * disabled one is half transparent. opts as for slot.
		 */
		public static function slotDraw(width:Number, height:Number, opts:Object = null):Function
		{
			return function(c:Control):void {
				var px:Pixel = Pixel.of(c.sprite);
				var g:Graphics = c.sprite.graphics;
				var W:int = px.w(width);
				var H:int = px.h(height);
				g.clear();
				var hover:Boolean = c.hover || c.focused;
				slotFrame(g, px, W, H, {hover: hover, active: c.active, lit: hover || c.active || c.pressed}, opts ? opts : {});
				select(c, px, W, H, (hover || c.active) && !c.disabled, opts ? opts : {});
				c.sprite.alpha = c.disabled ? 0.5 : 1;
			};
		}

		// the marker of a control: a shape of its own, since its alpha changes on every frame
		private static function select(c:Control, px:Pixel, W:int, H:int, on:Boolean, o:Object, onBand:Boolean = false):void
		{
			var st:Object = State.of(c.sprite);
			var m:Object = st["uixl$marker"];
			if (!m)
			{
				if (!on) return;
				m = st["uixl$marker"] = {shape: new Shape(), band: false, on: false, from: 0, now: 0, at: 0, stop: null};
				m.shape.alpha = 0;
				c.sprite.addChild(m.shape);
			}
			m.band = onBand;
			m.shape.graphics.clear();
			if (on || m.stop != null) marker(m.shape.graphics, px, W, H, o, onBand);
			if (m.on == on) return;
			m.on = on;
			m.from = m.now;
			m.at = getTimer();
			if (m.stop == null) m.stop = Ticker.on(m.shape, function(first:Boolean):void { fade(m); });
		}

		// as the game does it: the slot's marker comes and goes within 1.5 seconds (Strong.easeOut), meanwhile down to half
		// and up again; the band's is there at once and goes down to 0.4
		private static function fade(m:Object):void
		{
			var time:int = getTimer() - m.at;
			var left:Number = m.band ? 0 : Math.max(0, 1 - time / MARKER_FADE_MS);
			m.now = m.from + ((m.on ? 1 : 0) - m.from) * (1 - Math.pow(left, 5));
			var f:Number = (time / MARKER_FRAME_MS) % (m.band ? 30 : 35);
			if (m.band) m.shape.alpha = m.now * (f < 14 ? 1 - 0.6 * f / 14 : Math.min(1, 0.4 + 0.6 * (f - 14) / 15));
			else m.shape.alpha = m.now * (f < 16 ? 1 - f / 32 : 0.5 + (f - 16) / 38);
			if (m.on || left > 0 || m.stop == null) return;
			m.stop();
			m.stop = null;
			m.shape.graphics.clear();
		}

		/**
		 * A control drawn as the band of the map's region name (as "SKELLIGE"), width x height units, in every state:
		 *   normal: band frame, gold capitals; not lit: dimmed text
		 *   hover or focused: the white marker of the game's selected band, fading in and out (not when disabled)
		 *   c.active: gold lines; c.disabled: dimmed
		 *   c.pressed with c.onHold: a fill that grows from holdFrom (ms, default c.clickMs) to c.holdMs
		 *   editing: gold lines, text with a cursor ("_"). A uixl.TextEntry in label is recognized: gold lines, and the
		 *   label is left to it until it ends
		 * opts: lit (default true), editing, label (a TextField in the control: text, colour, size to fit, centred), text,
		 * upper (capitals as the region name; default false: the text as given), fontMax, fontMin, any value of band's opts and of the
		 * BUTTON_ values by name (line, lineHover, lineActive, textColor, textDim, holdFill, holdFillAlpha, disabledAlpha).
		 */
		public static function button(c:Control, width:Number, height:Number, opts:Object = null):void
		{
			var o:Object = opts ? opts : {};
			var lit:Boolean = "lit" in o ? o.lit == true : true;
			var label:TextField = o.label as TextField;
			var typing:Boolean = label != null && TextEntry.current != null && TextEntry.current.field == label;
			var editing:Boolean = o.editing == true || typing;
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
			select(c, px, W, H, (c.hover || c.focused) && !c.disabled, o, true);
			if (c.pressed && c.onHold != null)
			{
				var from:Number = val(o, "holdFrom", c.clickMs);
				var p:Number = (c.holdProgress() * c.holdMs - from) / Math.max(1, c.holdMs - from);
				if (p > 0 && p < 1)
				{
					var ix:int = Math.round(val(o, "inner", BAND_INNER) * px.kx) + px.lineX(val(o, "lineW", BAND_LINE_W)) + px.lineX(1);
					var iy:int = Math.round(val(o, "inner", BAND_INNER) * px.ky) + px.lineY(val(o, "lineW", BAND_LINE_W)) + px.lineY(1);
					px.fill(g, ix, iy, Math.round((W - 2 * ix) * p), H - 2 * iy, val(o, "holdFill", BUTTON_HOLD_FILL), val(o, "holdFillAlpha", BUTTON_HOLD_FILL_ALPHA));
				}
			}
			c.sprite.alpha = c.disabled ? val(o, "disabledAlpha", DISABLED_ALPHA) : 1;
			if (!label || typing) return;
			var text:String = "text" in o ? String(o.text) : label.text;
			if (val(o, "upper", false)) text = upper(text);
			text = editing ? text + "_" : text;
			var color:uint = lit || editing ? val(o, "textColor", BUTTON_TEXT) : val(o, "textDim", BUTTON_TEXT_DIM);
			if (label.textColor != color) label.textColor = color;
			// the label only when its text or size changed (hover, focus and the hold leave it as it is)
			var key:String = text + "|" + W + "x" + H;
			var st:Object = State.of(label);
			if (st["uixl$button"] == key && st["uixl$label"] == label.text) return;   // a TextEntry changes the text too
			st["uixl$button"] = key;
			label.text = text;
			st["uixl$label"] = label.text;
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
			px.fill(g, X, Y, W, H, val(o, "fill", BAND_FILL), val(o, "fillAlpha", BAND_FILL_ALPHA));
			lines(g, px, X, Y, W, H, val(o, "lineW", BAND_LINE_W), val(o, "inner", BAND_INNER), val(o, "step", BAND_STEP), color, color);
		}

		// The two lines of the game's frames: one along the edge, one further in whose corners are stepped. line, inner and
		// step in units: the thickness, and how far the inner line and its steps are from the edge
		private static function lines(g:Graphics, px:Pixel, X:int, Y:int, W:int, H:int, line:Number, inner:Number, step:Number,
			outerColor:uint, color:uint):void
		{
			var lx:int = px.lineX(line);
			var ly:int = px.lineY(line);
			var ix:int = px.w(inner);
			var iy:int = px.h(inner);
			var cx:int = px.w(step);
			var cy:int = px.h(step);
			px.frameXY(g, X, Y, W, H, lx, ly, outerColor, 1);
			if (W < 2 * (cx + lx) || H < 2 * (cy + ly)) return;
			// one shape with a hole: single pieces would show at the corners, as seams or as brighter spots
			g.lineStyle();
			g.beginFill(color, 1);
			stepped(g, px, X, Y, W, H, ix, iy, cx, cy, false);
			stepped(g, px, X, Y, W, H, ix + lx, iy + ly, cx + lx, cy + ly, true);
			g.endFill();
		}

		// the outline of a rectangle with stepped corners: its sides ix and iy from the edge, the steps cx and cy from it;
		// back: the other way round (a hole)
		private static function stepped(g:Graphics, px:Pixel, X:int, Y:int, W:int, H:int, ix:int, iy:int, cx:int, cy:int, back:Boolean):void
		{
			var p:Array = [cx, iy, W - cx, iy, W - cx, cy, W - ix, cy, W - ix, H - cy, W - cx, H - cy,
				W - cx, H - iy, cx, H - iy, cx, H - cy, ix, H - cy, ix, cy, cx, cy];
			var n:int = p.length / 2;
			g.moveTo(px.ux(X + p[0]), px.uy(Y + p[1]));
			for (var i:int = 1; i <= n; i++)
			{
				var k:int = (back ? n - i : i % n) * 2;
				g.lineTo(px.ux(X + p[k]), px.uy(Y + p[k + 1]));
			}
		}

		/**
		 * Gives field the font, size and colour of one of the game's text fields (read at run time, so font and
		 * language mods are followed). Changes in opts: font (a game font, "$...", is embedded), align,
		 * size, color, bold, italic, leading, letterSpacing.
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
				if ("font" in opts)
				{
					fmt.font = opts.font;
					if (String(opts.font).charAt(0) == "$") field.embedFonts = true;
				}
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
