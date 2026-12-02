// UIXL game test: UIXL's log messages reach WitcherScript (runtime: Log.report -> GameEvent OnUixlLog).
// Shown as notifications, the first three only (a failing hook can report many times).
@addField(CR4ScriptedHud)
var uixlTestLogCount : int;

@addMethod(CR4ScriptedHud)
event OnUixlLog(text : string)
{
	uixlTestLogCount += 1;
	LogChannel('UIXL', text);
	if (uixlTestLogCount <= 3)
	{
		theGame.GetGuiManager().ShowNotification("UIXL log " + uixlTestLogCount + ": " + text);
	}
}
