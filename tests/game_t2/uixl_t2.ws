// UIXL game test T2: WitcherScript calls a method that a mod added to the HUD with !add, (UIXL's own uixl.ws takes the runtime's log, phase 17).

// T2A.afterHudConfig sends this when the HUD is ready; the answer goes to Hud.uixlT2Ping (!add)
@addMethod(CR4ScriptedHud)
event OnUixlT2Ready(text : string)
{
	var fn : CScriptedFlashFunction;
	fn = GetHudFlash().GetMemberFlashFunction("uixlT2Ping");
	fn.InvokeSelfOneArg(FlashArgString("hello from WitcherScript"));
}
