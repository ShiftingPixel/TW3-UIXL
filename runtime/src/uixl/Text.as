package uixl
{
	import flash.text.TextField;
	import flash.text.TextFormat;

	/**
	 * A label inside a mod's element: shrink it until it fits, centre it on whole pixels. The look (font, colour) is
	 * the mod's; set it first (e.g. uixl.style.Game.textLike).
	 *
	 *   label.text = name;
	 *   Text.fit(label, 20, 12);                        // size 20, smaller down to 12 until it fits the field's width
	 *   Text.centre(label, Pixel.of(btn), px.w(155), px.h(42), 4);
	 */
	public class Text
	{
		/**
		 * The text of a key (a .w3strings file or Mods\<mod>\tw3se\strings) in the game's language; the key itself when
		 * there is none. Use it for labels that are measured: the game replaces [[key]] in a field's text only when it
		 * draws, so textWidth, fit and centre would go by the key's own length.
		 *
		 *   label.text = Text.loc("mymod_save");
		 *   Text.fit(label, 20, 12);
		 */
		public static function loc(key:String):String
		{
			var f:TextField = new TextField();
			f.text = "[[" + key + "]]";
			var s:String = f.text;
			return s == "" || s == "[[" + key + "]]" ? key : s;
		}

		/**
		 * Sets the size of the whole text to max, then one smaller at a time down to min while the text is wider than
		 * the field (less margin units on both sides together).
		 */
		public static function fit(field:TextField, max:int, min:int, margin:Number = 6):void
		{
			var fmt:TextFormat = field.getTextFormat();
			var size:int = max;
			fmt.size = size;
			field.setTextFormat(fmt);
			while (field.textWidth > field.width - margin && size > min)
			{
				size--;
				fmt.size = size;
				field.setTextFormat(fmt);
			}
		}

		/**
		 * The field spans W x H screen pixels of its parent's origin, less side units left and right (its own alignment
		 * centres horizontally); vertically it is placed by the text's height (Flash keeps a 2-unit gutter on top), on a
		 * whole pixel. W and H as drawn (px.w, px.h), so text and frame agree at any resolution.
		 */
		public static function centre(field:TextField, px:Pixel, W:int, H:int, side:Number = 4):void
		{
			field.x = side;
			field.width = px.ux(W) - 2 * side;
			field.y = Math.round((px.uy(H) - field.textHeight) / 2 * px.ky - 2 * px.ky) / px.ky;
		}
	}
}
