package uixl
{
	import flash.utils.Dictionary;

	/**
	 * Fields of a mod on the game's objects, without adding slots to the game's classes (WitcherScript's @addField):
	 *   State.of(self).myButtons = ...
	 * One plain object per instance; the instance is a weak key, so the state goes when the instance goes.
	 * Mods share the object: use names of your own (a prefix such as the mod's).
	 */
	public class State
	{
		private static var states:Dictionary = new Dictionary(true);

		public static function of(self:Object):Object
		{
			var s:Object = states[self];
			if (s == null)
			{
				s = {};
				states[self] = s;
			}
			return s;
		}
	}
}
