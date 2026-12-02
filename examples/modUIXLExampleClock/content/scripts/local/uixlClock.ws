// UIXL example (modUIXLExampleClock): the game time for the clock under the minimap.
// Every tick of the minimap's script, once the game minute has changed, the time goes to Flash through the method
// uixlClockSet that the mod's YAML adds to the minimap's class with !add.
@addField(CR4HudModuleMinimap2)
var uixlClockLast : int;                                     // the last minute sent, + 1: a new field is 0, and 00:00 must still be sent

@wrapMethod(CR4HudModuleMinimap2)
function OnTick(timeDelta : float)
{
	var t : GameTime;
	var minute : int;
	var flash : CScriptedFlashSprite;
	var fn : CScriptedFlashFunction;

	wrappedMethod(timeDelta);
	t = theGame.GetGameTime();
	minute = GameTimeHours(t) * 60 + GameTimeMinutes(t) + 1;
	if (minute != uixlClockLast)                             // only when the minute changed: a call into Flash every tick would be waste
	{
		uixlClockLast = minute;
		flash = GetModuleFlash();
		fn = flash.GetMemberFlashFunction("uixlClockSet");   // the method the YAML adds with !add
		fn.InvokeSelfTwoArgs(FlashArgInt(GameTimeHours(t)), FlashArgInt(GameTimeMinutes(t)));
	}
}
