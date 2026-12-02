package mods.uixlt4
{
	import flash.display.DisplayObjectContainer;
	import flash.display.Sprite;
	import flash.text.TextField;
	import flash.text.TextFormat;
	import flash.utils.getDefinitionByName;

	/**
	 * Game test T4 (phases 16, 17): hooks on a getter, a setter, a static method and two constructors of game classes
	 * (after/before only, so the game's values stay as they are), and a hook that fails on purpose (its message goes
	 * through uixl.ws to the TW3SE log and as a notification).
	 */
	public class T4
	{
		private static var field:TextField;
		private static var lines:Object = {};
		private static var getterRuns:int = 0;
		private static var setterValue:String = "not run";
		private static var trimRuns:int = 0;
		private static var fsmMade:int = 0;
		private static var modulesMade:int = 0;
		private static var coreInits:int = 0;
		private static var dispatches:Array = [];
		private static var holdWrites:Array = [];

		public static function afterHudConfig(self:Object):void
		{
			var box:Sprite = new Sprite();
			box.graphics.lineStyle(3, 0x40D060);
			box.graphics.beginFill(0x002810, 0.85);
			box.graphics.drawRect(0, 0, 620, 380);
			box.graphics.endFill();
			box.x = 820;
			box.y = 500;
			field = new TextField();
			field.defaultTextFormat = new TextFormat("$NormalFont", 14, 0xFFFFFF);
			field.embedFonts = true;
			field.multiline = true;
			field.wordWrap = true;
			field.width = 600;
			field.height = 365;
			field.x = 10;
			field.y = 8;
			box.addChild(field);
			(self as DisplayObjectContainer).addChild(box);

			var name:String = String(self.hudName);
			set("1", "getter Hud.hudName (!after): value '" + name + "', hook ran " + getterRuns + " time(s) (expected >= 1)");
			try
			{
				var fsmClass:Class = getDefinitionByName("red.game.witcher3.utils.FiniteStateMachine") as Class;
				var before:int = fsmMade;
				var fsm:Object = new fsmClass();
				fsm.pauseOnStateChangeIfFunc = null;
				set("2", "constructor FiniteStateMachine (!after): " + (fsmMade - before) + " for one new (expected 1)");
				set("3", "setter pauseOnStateChangeIfFunc (!before): got " + setterValue + " (expected null)");
			}
			catch (e:*)
			{
				set("2", "FiniteStateMachine: FAILED " + e);
			}
			try
			{
				var utils:Object = getDefinitionByName("red.game.witcher3.utils.CommonUtils");
				var runs:int = trimRuns;
				var trimmed:String = utils.strTrim("  t4  ");
				set("4", "static CommonUtils.strTrim (!after): '" + trimmed + "', hook ran " + (trimRuns - runs) + " time(s) for one call (expected 't4', 1)");
			}
			catch (e2:*)
			{
				set("4", "CommonUtils.strTrim: FAILED " + e2);
			}
			showModules();
			set("6", "a hook failing on purpose: notification 'UIXL ... T4 fails on purpose', and in the TW3SE log");
			set("7", "after loading: notification of the errors of the last build (modUIXLT4Bad)");
			set("8", "TW3SE console: '/uixl report' lists the error of modUIXLT4Bad; '/uixl version' says runtime 5");
			set("9", "override toString (public, inherited): '" + String(self) + "' (expected to end in ' +T4')");
			set("10", "override onCoreInit (protected, inherited): ran " + coreInits + " time(s) (expected 1)");
			set("11", "configUI call dispatchEvent (!before): " + dispatches.join(", ") + " (expected an event, e.g. OnConfigUI)");
			set("12", "configUI write enableHoldEmulation (!filter): " + holdWrites.join(", ") + " (expected a value, unchanged)");
		}

		public static function wrapToString(self:Object, original:Function):String
		{
			return original() + " +T4";
		}

		public static function afterCoreInit(self:Object):void
		{
			coreInits++;
		}

		public static function beforeDispatch(self:Object, target:Object, event:Object):void
		{
			dispatches.push(event ? String(event.type) : "null");
		}

		public static function filterHold(self:Object, target:Object, value:*):*
		{
			holdWrites.push(String(value));
			return value;
		}

		public static function failOnPurpose(self:Object):void
		{
			throw new Error("T4 fails on purpose");
		}

		public static function afterHudName(self:Object):void
		{
			getterRuns++;
		}

		public static function afterFsmNew(self:Object):void
		{
			fsmMade++;
		}

		public static function beforeSetPause(self:Object, value:Function):void
		{
			setterValue = String(value);
		}

		public static function afterTrim(self:Object, text:String):void
		{
			trimRuns++;
		}

		public static function afterModuleNew(self:Object):void
		{
			modulesMade++;
			showModules();
		}

		private static function showModules():void
		{
			set("5", "constructor HudModuleBase (!after): " + modulesMade + " HUD modules made so far (expected > 0, may grow)");
		}

		private static function set(key:String, text:String):void
		{
			lines[key] = text;
			if (field == null) return;
			var out:Array = ["UIXL GAME TEST T4 (phases 16, 17, 19b)"];
			for (var k:int = 1; k <= 12; k++)
				if (lines[String(k)] != null) out.push(k + "  " + lines[String(k)]);
			field.text = out.join("\n");
		}
	}
}
