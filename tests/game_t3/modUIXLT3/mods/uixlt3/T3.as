package mods.uixlt3
{
	import flash.display.DisplayObjectContainer;
	import flash.display.MovieClip;
	import flash.display.Shape;
	import flash.display.Sprite;
	import flash.text.TextField;
	import flash.text.TextFormat;
	import flash.utils.getDefinitionByName;

	/**
	 * Game test T3 (phases 14, 15): the mod's symbols in the HUD (made by code, with their own timelines and a text
	 * in the game's font), and the HUD's texture atlas replaced by a negative of it (uixl\hud_negative.dds).
	 */
	public class T3
	{
		private static var field:TextField;
		private static var lines:Array = [];

		public static function afterHudConfig(self:Object):void
		{
			var box:Sprite = new Sprite();
			box.graphics.lineStyle(3, 0xFFA030);
			box.graphics.beginFill(0x301800, 0.85);
			box.graphics.drawRect(0, 0, 620, 330);
			box.graphics.endFill();
			box.x = 820;
			box.y = 140;
			field = new TextField();
			field.defaultTextFormat = new TextFormat("$NormalFont", 14, 0xFFFFFF);
			field.embedFonts = true;
			field.multiline = true;
			field.wordWrap = true;
			field.width = 600;
			field.height = 150;
			field.x = 10;
			field.y = 8;
			box.addChild(field);
			(self as DisplayObjectContainer).addChild(box);
			line("UIXL GAME TEST T3 (phases 14, 15)");

			var icon:MovieClip;
			try
			{
				var cls:Class = getDefinitionByName("mods.uixlt3.T3Icon") as Class;
				icon = new cls();
			}
			catch (e:*)
			{
				line("1  new T3Icon(): FAILED " + e);
				return;
			}
			var first:String = icon.totalFrames + " frames, " + icon.numChildren + " child, " +
				Math.round(icon.width) + " x " + Math.round(icon.height);
			icon.gotoAndStop(2);
			var text:TextField = null;
			for (var i:int = 0; i < icon.numChildren; i++)
				if (icon.getChildAt(i) is TextField) text = icon.getChildAt(i) as TextField;
			line("1  new T3Icon(): " + first + "; frame 2: " + icon.numChildren + " children, text '" +
				(text ? text.text : "none") + "' (expected: 2 frames, 1 child, 100 x 50; frame 2: 3 children, text 'hi')");
			line("2  below left: red bar (a bitmap fill), green square and 'hi' in the game's font, at the right");
			line("3  below right: a square blinking red and green once a second (a symbol's own timeline)");
			line("4  textures replaced by their negatives: health and stamina bars (top left) and the minimap frame look inverted");
			icon.x = 20;
			icon.y = 170;
			box.addChild(icon);
			try
			{
				var blink:MovieClip = new (getDefinitionByName("mods.uixlt3.T3Blink") as Class)();
				blink.x = 400;
				blink.y = 170;
				blink.play();
				box.addChild(blink);
			}
			catch (e2:*)
			{
				line("3  new T3Blink(): FAILED " + e2);
			}
		}

		private static function line(text:String):void
		{
			lines.push(text);
			field.text = lines.join("\n");
		}
	}
}
