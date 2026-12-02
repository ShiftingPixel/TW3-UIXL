package mods.uixlexamplegwentrows
{
	import flash.display.DisplayObjectContainer;
	import flash.text.TextField;
	import flash.text.TextFieldAutoSize;
	import flash.utils.getDefinitionByName;

	import uixl.State;
	import uixl.style.Game;

	/**
	 * Under each row's score a small number in brackets: the sum of the printed strength of the row's cards, without
	 * weather, horns, bonds or morale. Where those change the row, the two numbers differ and show what the effects are
	 * worth (bright); where they are equal, the number is dimmed. Rows without cards show nothing.
	 *
	 * The game calls GwintBoardRenderer.updateRowScores whenever a score changes; the hook runs after it (!after) and
	 * gets the same six scores. The cards come from the game's CardManager, one object for the whole match:
	 * getDefinitionByName finds the class in the UI file at run time, so the mod needs no copy of the game's classes
	 * to compile.
	 */
	public class GwentRows
	{
		// per score, in the order of updateRowScores' arguments: the board's score clip, the player
		// (CardManager.PLAYER_1 = 0, PLAYER_2 = 1) and the card list of the row (CARD_LIST_LOC_SEIGE = 3,
		// CARD_LIST_LOC_RANGED = 4, CARD_LIST_LOC_MELEE = 5). "Seige" is the game's spelling.
		private static const ROWS:Array = [
			["rowScoreP1Seige", 0, 3], ["rowScoreP1Ranged", 0, 4], ["rowScoreP1Melee", 0, 5],
			["rowScoreP2Melee", 1, 5], ["rowScoreP2Ranged", 1, 4], ["rowScoreP2Seige", 1, 3]];

		// !after updateRowScores(p1Seige, p1Ranged, p1Melee, p2Melee, p2Ranged, p2Seige)
		public static function afterRowScores(self:Object, ... scores):void
		{
			var cm:Object = getDefinitionByName("red.game.witcher3.menus.gwint.CardManager").getInstance();
			if (!cm) return;
			for (var i:int = 0; i < ROWS.length; i++)
			{
				var clip:DisplayObjectContainer = self[ROWS[i][0]] as DisplayObjectContainer;
				if (!clip) continue;
				var base:int = 0;
				var cards:Object = cm.getCardInstanceList(ROWS[i][2], ROWS[i][1]);
				for (var k:int = 0; cards && k < cards.length; k++)
					if (cards[k] && cards[k].templateRef) base += int(cards[k].templateRef.power);
				var field:TextField = label(clip);
				field.visible = cards != null && cards.length > 0;
				field.alpha = base != int(scores[i]) ? 1 : 0.45;
				field.text = "(" + base + ")";
				var b:Object = State.of(clip).uixlBaseBounds;   // the clip as it was without the field: centred under it
				field.x = b.x + (b.width - field.width) / 2;
				field.y = b.y + b.height;
			}
		}

		// one small text field per score clip, in the score's font, made the first time
		private static function label(clip:DisplayObjectContainer):TextField
		{
			var s:Object = State.of(clip);
			if (s.uixlBase) return s.uixlBase as TextField;
			var field:TextField = new TextField();
			field.autoSize = TextFieldAutoSize.LEFT;
			field.selectable = false;
			field.mouseEnabled = false;
			// the score is a W3TextArea (a component around a TextField): the font comes from the inner field
			var score:Object = clip.getChildByName("txtScore");
			var model:Object = score && score.hasOwnProperty("textField") ? score.textField : score;
			Game.textLike(field, model, {size: 14, color: 0xC8B496});
			s.uixlBaseBounds = clip.getBounds(clip);            // measured once, before the field is in it
			clip.addChild(field);
			s.uixlBase = field;
			return field;
		}
	}
}
