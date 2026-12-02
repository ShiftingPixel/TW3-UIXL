// UIXL example (modUIXLExampleQuickSave): the script side of the pause menu's quick save and quick load.
// QuickSave.as sends the events with Data.call; the answers go back as data (SetFlashString, read with Data.bind)
// and as a call of uixlQuickSaveEnable, which the mod's YAML adds to the menu's class with !add.
@addMethod(CR4IngameMenu)
event OnUixlQuickSaveReady()
{
	var fn : CScriptedFlashFunction;
	fn = m_flashModule.GetMemberFlashFunction("uixlQuickSaveEnable");
	fn.InvokeSelfOneArg(FlashArgBool(!theGame.AreSavesLocked()));
	return true;
}

@addMethod(CR4IngameMenu)
event OnUixlQuickSave(what : string)
{
	if (what == "load")
	{
		LoadLastSave(true);
		return true;
	}
	if (theGame.AreSavesLocked())
	{
		m_flashValueStorage.SetFlashString("uixlquicksave.status", "Saving is not possible right now");
		return true;
	}
	theGame.SaveGame(SGT_QuickSave, -1);
	m_flashValueStorage.SetFlashString("uixlquicksave.status", "Saved");
	return true;   // an event returns a bool on every path (an empty "return;" does not compile)
}
