package mods.uixlexamplekeys
{
	import flash.utils.getDefinitionByName;

	import uixl.Access;
	import uixl.Log;

	/**
	 * One function per kind of hook (see keys.yaml). Each writes one line to the TW3SE log the first time it runs:
	 * "[UIXL] [runtime] keys: <what>". The HUD works as before; only toString changes (it gets " (UIXL)" appended).
	 *
	 * The HUD reads hudName, calls toString and strTrim and makes a FiniteStateMachine rarely or not at the start, so
	 * beforeConfigUI does each once itself; the hooks on them then run as on any call of the game.
	 * Log.report needs a sender on the display list (the message goes to WitcherScript as an event of that object):
	 * a static method's self is a class and a FiniteStateMachine is no display object, so every line is sent by the
	 * HUD.
	 */
	public class Keys
	{
		private static var said:Object = {};
		private static var hud:Object;

		private static function once(what:String, text:String):void
		{
			if (said["k:" + what] || !hud) return;   // prefixed: said["constructor"] would be Object's own constructor
			said["k:" + what] = true;
			Log.report("keys: " + what + ": " + text, hud);
		}

		// !before Hud.configUI; also uixl.Access on HudModuleManager (access: in the YAML), a private field
		public static function beforeConfigUI(self:Object):void
		{
			hud = self;
			var entries:* = Access.get(self.moduleManager, "entriesDic");
			once("before", "Hud.configUI starts; HudModuleManager.entriesDic (private) is " +
				(entries === undefined ? "not reachable" : "reachable"));
			// calls that make the other hooks run once
			var name:String = self.hudName;          // get hudName
			var text:String = self.toString();       // override toString
			var utils:Object = getDefinitionByName("red.game.witcher3.utils.CommonUtils");
			utils.strTrim("  keys  ");               // static strTrim
			var fsmClass:Class = getDefinitionByName("red.game.witcher3.utils.FiniteStateMachine") as Class;
			var fsm:Object = new fsmClass();         // constructor
			fsm.pauseOnStateChangeIfFunc = null;     // set pauseOnStateChangeIfFunc
		}

		// !after get Hud.hudName: the getter's arguments (none) after self
		public static function afterHudName(self:Object):void
		{
			once("getter", "Hud.hudName was read");
		}

		// !replace override Hud.toString: instead of the inherited method; the result is the method's result
		public static function replaceToString(self:Object):String
		{
			var text:String = "[Hud " + self.name + "] (UIXL)";
			once("replace", "toString gives '" + text + "'");
			return text;
		}

		// !before "configUI call dispatchEvent": self, then the object the call goes to, then its arguments
		public static function beforeDispatch(self:Object, target:Object, event:Object):void
		{
			once("call", "configUI dispatches " + event.type);
		}

		// !filter "configUI write enableHoldEmulation": gets the value and returns the one to write
		public static function filterHold(self:Object, target:Object, value:*):*
		{
			once("filter", "configUI writes enableHoldEmulation = " + value + " (kept)");
			return value;
		}

		// !after FiniteStateMachine constructor, in every UI file ("*"): self and the constructor's arguments (none)
		public static function afterFsmNew(self:Object, ... args):void
		{
			once("constructor", "a FiniteStateMachine was made");
		}

		// !before set FiniteStateMachine.pauseOnStateChangeIfFunc: the value being set
		public static function beforeSetPause(self:Object, value:Object):void
		{
			once("setter", "pauseOnStateChangeIfFunc is set to " + value);
		}

		// !after static CommonUtils.strTrim: self is the class
		public static function afterTrim(self:Object, text:String):void
		{
			once("static", "CommonUtils.strTrim('" + text + "')");
		}

		// the second document ($requires, $if): the pause menu
		public static function afterMenuConfig(self:Object):void
		{
			hud = self;                              // the pause menu is another UI file with its own copy of this class: it sends this line
			once("document 2", "the second document's hook ran ($requires and $if hold)");
		}
	}
}
