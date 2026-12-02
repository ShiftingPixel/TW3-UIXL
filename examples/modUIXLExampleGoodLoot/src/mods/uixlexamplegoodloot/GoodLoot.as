package mods.uixlexamplegoodloot
{
	/**
	 * An item worth at least WORTH crowns per point of its main stat gets a green "(good value)" after LootValue's line
	 * (the name keeps the game's colour, which shows the rarity).
	 *
	 * Two mods wrap the same method. LootValue's YAML says "$after: [modUIXLExampleGoodLoot]": it comes later in the
	 * load order, so its wrap is the outer one and runs first. It works out the value per point and leaves it in the
	 * tooltip's data (uixlValuePerPoint); when it calls original(), this wrap runs and reads it. Without LootValue the
	 * value is missing and this mod does nothing.
	 */
	public class GoodLoot
	{
		private static const WORTH:Number = 5;

		// !wrap TooltipInventory.populateItemData(statUpdateOnly): self, the next function in the chain (the game's
		// method or another mod's wrap), then the method's arguments
		public static function wrapPopulate(self:Object, original:Function, statUpdateOnly:Boolean = false):void
		{
			var data:Object = self.data;
			if (data && data.uixlValuePerPoint >= WORTH && !data.uixlGoodLoot && data.Description)
			{
				data.uixlGoodLoot = true;   // the game may draw the same data again (statUpdateOnly): add it once
				data.Description += "<font color='#7FC060'>  (good value)</font>";
			}
			original(statUpdateOnly);
		}
	}
}
