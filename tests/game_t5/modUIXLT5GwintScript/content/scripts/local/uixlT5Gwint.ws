// Game test T5, Gwent: the way for effects of mods. Every card with an effect gets the number 1000 after its own
// effects in the data that goes to Flash (so its first effect, which some rules read, stays the game's).
// A private function wrapped; if the game's scripts do not compile with this, disable this mod.
@wrapMethod(CR4GwintBaseMenu) function AddCardEffectsToFlashObject(flashObject : CScriptedFlashObject, card : SCardDefinition)
{
	var effects : CScriptedFlashArray;
	wrappedMethod(flashObject, card);
	if (card.effectFlags.Size() > 0)
	{
		effects = flashObject.GetMemberFlashArray("effectFlags");
		effects.PushBackFlashInt(1000);
	}
}
