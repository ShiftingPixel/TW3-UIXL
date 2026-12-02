package mods.uixltesta
{
	import flash.display.DisplayObjectContainer;
	import flash.display.Sprite;
	import flash.text.TextField;
	import flash.text.TextFormat;

	import uixl.Log;

	/**
	 * The result box of the UIXL game test, top left on the HUD. Each test owns a line (set); UIXL's log follows.
	 * modUIXLTestB writes its lines through getDefinitionByName("mods.uixltesta.Box").set(...).
	 */
	public class Box
	{
		private static var sprite:Sprite;
		private static var field:TextField;
		private static var keys:Array = [];
		private static var texts:Object = {};

		public static function create(parent:DisplayObjectContainer):void
		{
			sprite = new Sprite();
			sprite.graphics.lineStyle(3, 0x30A0FF);
			sprite.graphics.beginFill(0x001830, 0.85);
			sprite.graphics.drawRect(0, 0, 760, 640);
			sprite.graphics.endFill();
			sprite.x = 40;
			sprite.y = 140;
			field = new TextField();
			field.defaultTextFormat = new TextFormat("$NormalFont", 14, 0xFFFFFF);
			field.embedFonts = true;
			field.multiline = true;
			field.wordWrap = true;
			field.width = 740;
			field.height = 620;
			field.x = 10;
			field.y = 8;
			sprite.addChild(field);
			parent.addChild(sprite);
			show();
		}

		public static function set(key:String, text:String):void
		{
			if (texts[key] == null) keys.push(key);
			texts[key] = text;
			show();
		}

		public static function show():void
		{
			if (field == null) return;
			var out:Array = ["UIXL GAME TEST (phase 8)"];
			keys.sort();
			for (var i:int = 0; i < keys.length; i++) out.push(keys[i] + "  " + texts[keys[i]]);
			out.push("");
			out.push("UIXL log (" + Log.lines.length + "):");
			for (var j:int = Math.max(0, Log.lines.length - 8); j < Log.lines.length; j++) out.push("  " + Log.lines[j]);
			field.text = out.join("\n");
		}
	}
}
