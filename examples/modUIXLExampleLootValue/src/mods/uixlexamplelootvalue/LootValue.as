package mods.uixlexamplelootvalue
{
	/**
	 * Item tooltips with a main stat (damage, armour) get a line under the description: what the item is worth per
	 * point of it ("Value: 6.4 crowns per point"). The tooltip's data has the price in PropertiesList ({type: "price",
	 * value}) and the main stat in PrimaryStatValue. The value per point also goes into the data (uixlValuePerPoint)
	 * for other mods (modUIXLExampleGoodLoot).
	 */
	public class LootValue
	{
		// !wrap TooltipInventory.populateItemData(statUpdateOnly): change the data, then let the game draw it.
		// original is the next function in the chain: GoodLoot's wrap, then the game's method.
		public static function wrapPopulate(self:Object, original:Function, statUpdateOnly:Boolean = false):void
		{
			var data:Object = self.data;
			if (data && data.uixlValuePerPoint == undefined)   // once per data: the game may draw the same data again
			{
				var price:Number = number(data, "price");
				var stat:Number = parseFloat(String(data.PrimaryStatValue));
				data.uixlValuePerPoint = price > 0 && stat > 0 ? price / stat : 0;
				if (data.uixlValuePerPoint > 0)
					data.Description = (data.Description ? data.Description + "<br/>" : "") +
						"<font color='#C8B496'>Value: " + round1(data.uixlValuePerPoint) + " crowns per point</font>";
			}
			original(statUpdateOnly);
		}

		// the whole number in a property's value (a price), without HTML and a thousands separator
		private static function number(data:Object, type:String):Number
		{
			var list:Array = data.PropertiesList as Array;
			for each (var p:Object in list)
			{
				if (!p || p.type != type) continue;
				return parseFloat(String(p.value).replace(/<[^>]*>/g, "").replace(/[^0-9]/g, ""));
			}
			return NaN;
		}

		private static function round1(n:Number):String
		{
			return n >= 10 ? String(Math.round(n)) : String(Math.round(n * 10) / 10);
		}
	}
}
