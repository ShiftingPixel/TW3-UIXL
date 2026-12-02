package rmodg
{
	import flash.display.DisplayObject;
	import flash.display.DisplayObjectContainer;
	import flash.display.Shape;
	import flash.text.TextField;
	import flash.utils.getDefinitionByName;

	/** The mod of the graphics test: its symbol, made by code and put on the game's display list. */
	public class GfxMod
	{
		public static function afterShow(self:Object):void
		{
			var icon:MyIcon;
			try
			{
				icon = new MyIcon();
			}
			catch (e:*)
			{
				check("new MyIcon()", "threw " + e, "made");
				return;
			}
			check("new MyIcon()", icon != null ? "made" : "null", "made");
			check("timeline frames", icon.totalFrames, 2);
			check("frame 1: one child, a shape", icon.numChildren == 1 && icon.getChildAt(0) is Shape, true,
				"children " + icon.numChildren);
			check("frame 1: bitmap-filled shape 100 x 50", Math.round(icon.width) + " x " + Math.round(icon.height), "100 x 50");
			icon.gotoAndStop(2);
			var text:TextField = null;
			for (var i:int = 0; i < icon.numChildren; i++)
				if (icon.getChildAt(i) is TextField) text = icon.getChildAt(i) as TextField;
			check("frame 2: three children", icon.numChildren, 3);
			check("frame 2: text field", text != null ? text.text : "none", "hi");
			(self as DisplayObjectContainer).addChild(icon);
			check("on the game's display list", icon.parent == self, true);
			// phase 16: a hook on a frame script of a game symbol
			try
			{
				var clip:Object = new (getDefinitionByName("ggame.GameClip") as Class)();
				clip.gotoAndStop(2);
				check("!after on a frame script", clip.seen, "frame2+after");
			}
			catch (e2:*)
			{
				check("!after on a frame script", "threw " + e2, "frame2+after");
			}
		}

		public static function afterFrame2(self:Object):void
		{
			self.seen += "+after";
		}

		private static function check(name:String, got:*, want:*, details:String = null):void
		{
			trace("UIXLTEST " + (got === want ? "ok " : "FAIL ") + name + " | " + (details != null ? details : "got " + got + ", want " + want));
		}
	}
}
