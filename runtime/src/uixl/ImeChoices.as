package uixl
{
	import flash.display.DisplayObject;
	import flash.display.DisplayObjectContainer;
	import flash.display.Graphics;
	import flash.display.Shape;
	import flash.display.Sprite;
	import flash.geom.Point;
	import flash.geom.Rectangle;
	import flash.text.TextField;
	import flash.text.TextFormat;

	import uixl.style.Game;

	/**
	 * The words an input method (Chinese, Japanese, Korean) offers while uixl.TextEntry runs: a list at the unfinished
	 * word, below the field, or above it where the screen ends. The player chooses with the keys of the input method or
	 * clicks a word. It is drawn over the whole menu, so masks and panels of the field do not cut it, and goes along when the
	 * field moves or its scale changes.
	 *
	 * Every size follows from the field's font, but ten rows never need more than half the screen, and a word wider than
	 * half of it is cut ("…"). look: the option "list" of TextEntry.
	 */
	internal class ImeChoices
	{
		private static const LOOK:Object = {text: 0xFFFFFF, digit: 0x8C7A5B, line: 0x45362D, fillAlpha: 0.96, mark: 0x4A6A8A};
		private static const LINE_ALPHA:Number = 0.6;       // between the words
		private static const MARK_ALPHA:Number = 0.8;
		private static const HOVER_ALPHA:Number = 0.35;

		private var panel:Sprite = new Sprite();
		private var rows:Array = [];           // {field, hit, control, ...}, kept for the next list
		private var root:DisplayObjectContainer;
		private var field:TextField;
		private var font:TextFormat;           // the field's, for its size
		private var look:Object = {};
		private var onChoose:Function;
		private var words:Array = [];
		private var chosen:int = -1;
		private var size:int = 0;              // of the font, and what follows from it: the height of a row, the space around
		private var high:int;
		private var pad:int;
		private var wide:int;
		private var anchor:Shape = new Shape();        // at the word, as high as the field: what the list is placed at
		private var stopKeep:Function;
		private var stopFollow:Function;
		private var followPad:int;

		public function ImeChoices(root:DisplayObjectContainer, marks:Sprite, field:TextField, font:TextFormat, look:Object, onChoose:Function)
		{
			this.root = root;
			this.field = field;
			this.font = font;
			this.onChoose = onChoose;
			for (var k:String in LOOK) this.look[k] = LOOK[k];
			for (k in look) this.look[k] = look[k];
			anchor.graphics.beginFill(0, 0);
			anchor.graphics.drawRect(0, 0, 1, 1);
			anchor.graphics.endFill();
			marks.addChild(anchor);
			panel.name = "uixlImeChoices";      // for tests and for looking at the display list
			panel.visible = false;
		}

		/** chosen: the marked one; -1: none yet, then they have no digits. x: where the word begins, in the field's units */
		public function show(words:Array, chosen:int, x:Number):void
		{
			this.words = words;
			this.chosen = chosen;
			anchor.x = x;
			anchor.scaleY = field.height / field.scaleY;      // as high as the field is now: it may grow
			if (panel.visible) { redraw(); return; }
			root.addChild(panel);              // on top
			panel.visible = true;
			stopKeep = Pixel.keep(anchor, redraw);
		}

		// for new words, and by Pixel.keep when the field's scale or the resolution has changed
		private function redraw():void
		{
			var a:Point = root.globalToLocal(anchor.parent.localToGlobal(new Point(0, 0)));    // not anchor: its scale is the field's height
			var b:Point = root.globalToLocal(anchor.parent.localToGlobal(new Point(0, 100)));
			var screen:Rectangle = Screen.bounds(root);
			layout(Math.round(Math.max(12, Math.min((font.size ? Number(font.size) : 20) * Point.distance(a, b) / 100, screen.height / 33))), screen.width / 2);
			draw();
			if (stopFollow != null && pad == followPad) return;        // follows already, at the same gap
			if (stopFollow != null) stopFollow();
			followPad = pad;
			stopFollow = Place.follow(panel, anchor, Place.BELOW, pad / 2, {align: Place.START, onScreen: true,
				onShown: function(shown:Boolean):void { panel.alpha = shown ? 1 : 0; panel.mouseChildren = shown; }});   // hidden with the field
		}

		private function layout(size:int, most:Number):void
		{
			var resized:Boolean = size != this.size;
			this.size = size;
			high = Math.round(size * 1.5);
			pad = Math.round(size * 0.35);
			wide = 0;
			for (var i:int = 0; i < Math.max(words.length, rows.length); i++)
			{
				if (i == rows.length) rows.push(add());
				var row:Object = rows[i];
				var f:TextField = row.field;
				row.hit.visible = i < words.length;
				if (!row.hit.visible) { row.hit.y = 0; row.hit.graphics.clear(); f.width = 1; continue; }    // else it would still count for the size of the panel
				var digit:String = chosen < 0 ? "" : (i + 1) % 10 + "  ";
				if (resized || row.word != words[i] || row.digit != digit || row.most != most) write(row, words[i], digit, most);
				wide = Math.max(wide, Math.ceil(f.textWidth) + 6);
			}
			wide += 4 * pad;
			for (i = 0; i < words.length; i++)
			{
				var hit:Sprite = rows[i].hit;
				var px:Pixel = Pixel.of(hit);
				hit.x = pad;
				hit.y = pad + i * high;
				var g:Graphics = hit.graphics;
				g.clear();
				g.beginFill(0, 0);
				g.drawRect(0, 0, wide - 2 * pad, high);
				g.endFill();
				Text.centre(rows[i].field, px, px.w(wide - 2 * pad), px.h(high), pad);
			}
		}

		private function add():Object
		{
			var f:TextField = new TextField();
			f.selectable = false;
			f.mouseEnabled = false;
			var hit:Sprite = new Sprite();         // a row to click, with the game's mouse handling of uixl.Control
			hit.addChild(f);
			panel.addChild(hit);
			var row:Object = {field: f, hit: hit, word: null, digit: null, most: 0};
			var c:Control = new Control(hit, function(c:Control):void { if (panel.visible) draw(); });
			c.onClick = function(c:Control):void { onChoose(rows.indexOf(row)); };
			row.control = c;
			return row;
		}

		private function write(row:Object, word:String, digit:String, most:Number):void
		{
			var f:TextField = row.field;
			row.word = word;
			row.digit = digit;
			row.most = most;
			f.width = 2 * most;
			f.height = high;
			Game.textLike(f, field, {size: size, color: look.text});
			f.text = digit + word;
			for (var n:int = word.length; n > 1 && f.textWidth > most; )
			{
				n = Math.max(1, Math.min(n - 1, int(n * most / f.textWidth)));
				f.text = digit + word.substr(0, n) + "\u2026";      // in all the game's fonts
			}
			if (digit != "") f.setTextFormat(new TextFormat(null, null, look.digit), 0, 1);
		}

		private function draw():void
		{
			var px:Pixel = Pixel.of(panel);
			var g:Graphics = panel.graphics;
			g.clear();
			Game.band(g, px, 0, 0, px.w(wide), px.h(words.length * high + 2 * pad), look);
			var hover:int = -1;
			for (var h:int = 0; h < words.length && h < rows.length; h++) if (h != chosen && rows[h].control && rows[h].control.hover) hover = h;
			// a line between two words, but not at a marked one: the mark stands alone
			for (var i:int = 1; i < words.length; i++)
				if (i != chosen && i != chosen + 1 && i != hover && i != hover + 1)
					px.fill(g, px.w(2 * pad), px.h(pad + i * high), px.w(wide - 4 * pad), px.lineY(1), look.line, LINE_ALPHA);
			if (hover >= 0) mark(g, px, hover, HOVER_ALPHA);
			if (chosen >= 0 && chosen < words.length) mark(g, px, chosen, MARK_ALPHA);
		}

		private function mark(g:Graphics, px:Pixel, i:int, alpha:Number):void
		{
			var y:int = px.h(pad + i * high);
			px.fill(g, px.w(pad), y, px.w(wide - 2 * pad), px.h(pad + (i + 1) * high) - y, look.mark, alpha);
		}

		// over the list: what the game does with the mouse there, and the field's click outside, are for uixl.Control to keep away
		public function has(d:DisplayObject):Boolean { return d != null && panel.contains(d); }

		public function hide():void
		{
			panel.visible = false;
			if (stopKeep != null) stopKeep();
			if (stopFollow != null) stopFollow();
			stopKeep = stopFollow = null;
		}

		public function remove():void
		{
			hide();
			if (panel.parent) panel.parent.removeChild(panel);
		}
	}
}
