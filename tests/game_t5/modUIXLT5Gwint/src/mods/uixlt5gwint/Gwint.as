package mods.uixlt5gwint
{
	import flash.utils.getDefinitionByName;

	import uixl.Log;

	/**
	 * Game test T5, Gwent: CardInstance.onFinishedMovingIntoHolder runs when a card lands in a list. For the rows, the
	 * row modifiers and the weather slot (lists 3 to 9) one log line: the card, its effect numbers, the row and the
	 * player. With modUIXLT5GwintScript every card that has an effect also carries the number 1000 at the end.
	 */
	public class Gwint
	{
		private static const ROWS:Array = ["deck", "hand", "graveyard", "siege", "ranged", "melee", "siege horn",
			"ranged horn", "melee horn", "weather", "leader"];
		private static var lines:int = 0;

		// Log.report needs a sender on the display list; CardInstance is a plain object, the board is shown
		private static function sender():Object
		{
			var cm:Object = getDefinitionByName("red.game.witcher3.menus.gwint.CardManager").getInstance();
			return cm && cm.boardRenderer ? cm.boardRenderer : cm;
		}

		public static function afterIntoHolder(self:Object, listID:int, playerID:int):void
		{
			if (listID < 3 || listID > 9 || lines >= 60) return;
			lines++;
			var t:Object = self.templateRef;
			var effects:String = t && t.effectFlags ? t.effectFlags.join(",") : "?";
			Log.report("gwint: " + (t ? t.title + " (index " + t.index + ")" : "?") + " effects [" + effects + "] in " +
				ROWS[listID] + ", player " + playerID + (t && t.hasEffect(1000) ? ", has 1000" : ""), sender());
		}
	}
}
