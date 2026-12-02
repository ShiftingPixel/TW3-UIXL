package mods.uixlt2a
{
	import flash.display.DisplayObjectContainer;
	import flash.display.Sprite;
	import flash.text.TextField;
	import flash.text.TextFormat;

	import uixl.Log;

	/**
	 * The result box of the UIXL game test, top left on the HUD. Each test owns a line (set); UIXL's log follows.
	 * modUIXLT2B writes its lines through getDefinitionByName("mods.uixlt2a.Box").set(...).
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
			sprite.graphics.drawRect(0, 0, 760, 420);
			sprite.graphics.endFill();
			sprite.x = 40;
			sprite.y = 140;
			field = new TextField();
			field.defaultTextFormat = new TextFormat("$NormalFont", 14, 0xFFFFFF);
			field.embedFonts = true;
			field.multiline = true;
			field.wordWrap = true;
			field.width = 740;
			field.height = 400;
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
			var out:Array = ["UIXL GAME TEST T2 (phases 9-12, built by UIXL.dll)"];
			keys.sort();
			for (var i:int = 0; i < keys.length; i++) out.push(keys[i] + "  " + texts[keys[i]]);
			out.push("");
			out.push("UIXL log (" + Log.lines.length + "):");
			for (var j:int = Math.max(0, Log.lines.length - 8); j < Log.lines.length; j++) out.push("  " + Log.lines[j]);
			field.text = out.join("\n");
		}
	}
}
