package rtest
{
	import flash.display.Sprite;
	import flash.display.Stage;
	import flash.text.TextField;
	import red.game.witcher3.managers.InputManager;
	import red.game.witcher3.menus.common_menu.ModuleInputFeedback;
	import scaleform.clik.constants.InputValue;
	import scaleform.clik.constants.NavigationCode;
	import uixl.Input;
	import uixl.KeyHints;

	/** uixl.Input and KeyHints */
	public class Keys
	{
		private static const DOWN:String = InputValue.KEY_DOWN;
		private static const UP:String = InputValue.KEY_UP;
		private static var stage:Stage;

		public static function run(root:Sprite):void
		{
			stage = root.stage;
			read();
			capture();
			devices();
			frame();
			hints(root);
			popupHints();
		}

		private static function read():void
		{
			var of:Function = function(code:int, nav:String = null, shift:Boolean = false):Object {
				return Input.read({details: {code: code, navEquivalent: nav, value: DOWN, shiftKey: shift, fromJoystick: false}});
			};
			var pad:Object = of(136, NavigationCode.GAMEPAD_A);
			Fixture.check("Input.read: a gamepad button", pad.pad && pad.nav == Input.PRESS && Input.char(pad) == null, pad.pad + " " + pad.nav);
			var chars:Array = [Input.char(of(65, null, true)), Input.char(of(98)), Input.char(of(32))];
			Fixture.check("Input.char", chars.join() == "A,2, " && Input.isBackspace(of(8)), chars.join());
		}

		// the game does not see the keys of a capture, but has to know the device they come from
		private static function devices():void
		{
			var pad:Boolean = InputManager.pad;
			InputManager.pad = true;
			var stop:Function = Input.capture(function(e:Object):void { Input.consume(e); });
			var got:Array = [];
			for each (var key:Array in [["dpad_down", 143], ["down", 40], [null, 65], ["down", 40], ["gamepad_X", 138], [null, 66]])
			{
				Fixture.tap(key[0], key[1]);
				got.push(InputManager.pad ? "pad" : "keys");
			}
			stop(true);
			Fixture.check("Input.capture: gamepad or keyboard", got.join() == "pad,pad,keys,keys,pad,keys", got.join());
			InputManager.pad = pad;
		}

		// a capture has the keys before the game, and after stop() until those held are let go
		private static function capture():void
		{
			var told:Array = [];
			var endCalls:Function = Fixture.scriptCalls(stage, function(event:String, args:Array):void { if (event == "OnUixlCapture") told.push(args[0]); });
			var got:Array = [];
			var endKeys:Function = Fixture.gameKeys(got);
			var seen:Array = [];
			var resets:int = InputManager.resets;
			var caps:Boolean = Input.capsLock;
			var stop:Function = Input.capture(function(e:Object):void { seen.push(Input.read(e)); Input.consume(e); });
			Fixture.tap(null, 32);
			Fixture.check("Input.capture has the keys before the game", got.length == 0 && seen.length == 2 && told.join() == "true" && InputManager.resets == resets + 1,
				got.join() + " / " + seen.length + " / " + told.join() + " / " + (InputManager.resets - resets));
			Fixture.tap(null, 20);
			Fixture.tap(null, 65);
			Fixture.check("Input.capsLock counts Caps Lock while capturing", Input.capsLock == !caps && Input.char(seen[4]) == (caps ? "a" : "A"),
				Input.capsLock + " " + Input.char(seen[4]));
			Fixture.tap(null, 20);
			Fixture.send(null, 27, DOWN);
			seen.length = 0;
			stop();
			Fixture.send(null, 27, InputValue.KEY_HOLD);
			var waits:Boolean = got.length == 0 && seen.length == 0 && told.join() == "true";
			Fixture.send(null, 27, UP);
			Fixture.send(null, 66, DOWN);
			Fixture.check("Input.capture: stop() waits for the release", waits && got.join() == "66 " + DOWN && seen.length == 0 && told.join() == "true,false",
				waits + " " + got.join() + " / " + told.join());
			stop = Input.capture(function(e:Object):void { Input.consume(e); });
			Fixture.send(null, 13, DOWN);
			stop(true);
			got.length = 0;
			Fixture.send(null, 13, UP);
			Fixture.check("Input.capture: stop(true) ends at once", got.length == 1 && told.join() == "true,false,true,false", got.join() + " / " + told.join());
			endKeys();
			endCalls();
		}

		// the glossary's frame: the script writes into its field which keys a mod has in the menu inside
		private static function frame():void
		{
			var s:Sprite = new Sprite();
			Input.frame(s);
			var flag:TextField = s.getChildByName("uixlCapture") as TextField;
			var got:Array = [];
			var endKeys:Function = Fixture.gameKeys(got);
			Fixture.tap(null, 137);
			var free:int = got.length;
			flag.text = "1";
			Fixture.send(null, 137, DOWN);
			flag.text = "";
			Fixture.send(null, 137, UP);
			var kept:Boolean = got.length == free;
			Fixture.send(null, 137, DOWN);
			Fixture.check("Input.frame keeps the keys of a capture, with their release", free == 2 && kept && got.length == 3, got.join());
			var resets:int = InputManager.resets;
			flag.text = "1";
			Fixture.send(null, 137, UP);        // pressed before the capture
			Fixture.check("Input.frame: the game forgets a key held before", got.length == 3 && InputManager.resets == resets + 1, String(InputManager.resets - resets));
			got.length = 0;
			flag.text = " escape-gamepad_B 27  gamepad_X 0 ";   // the keys of a mod's hints
			Fixture.tap(null, 27);
			Fixture.send(null, 66, DOWN);
			flag.text = "";
			Fixture.check("Input.frame keeps the keys of hints", got.join() == "66 " + DOWN, got.join());
			endKeys();
		}

		private static function hints(root:Sprite):void
		{
			var said:Array = [];
			var endCalls:Function = Fixture.scriptCalls(stage, function(event:String, args:Array):void {
				if (event == "OnUixlKeyHint") said.push(args.join("/"));
				if (event == "OnUixlKeyHints") said.push(args[0] ? "with the menu's" : "alone");
			});
			var next:Function = function():String {
				Fixture.frame(stage);
				var out:String = said.join();
				said.length = 0;
				return out;
			};
			var a:Sprite = new Sprite();
			var b:Sprite = new Sprite();
			root.addChild(a);
			root.addChild(b);
			var hide:Function = KeyHints.show(a, [{nav: Input.PRESS, text: "load"}, {pad: "gamepad_X", key: 8, text: "delete", holdMs: 1000}], true);
			var got:String = next();
			Fixture.check("KeyHints.show, replace", got == "enter-gamepad_A/13/load/0,/32//0,gamepad_X/8/delete/1000,alone", got);
			hide();
			KeyHints.show(a, [{pad: "gamepad_Y", text: "first"}], true);
			KeyHints.show(b, [{key: 9, text: "second"}], true);
			var sets:Array = [next()];
			root.removeChild(b);
			sets.push(next());
			root.removeChild(a);
			sets.push(next());
			Fixture.check("KeyHints: the last set, then the one before, then the menu's", sets.join(" | ") == "/9/second/0,alone | gamepad_Y/0/first/0,alone | with the menu's", sets.join(" | "));
			sets = [];
			var stops:Array = [];
			for (var i:int = 1; i < 4; i++)
			{
				stops.push(KeyHints.show(root, [{key: i, text: "h"}], i == 2));   // the second one replaces
				sets.push(next());
			}
			stops[1]();
			sets.push(next());
			Fixture.check("KeyHints.show: with the menu's and other sets", sets.join(" | ")
				== "/1/h/0,with the menu's | /2/h/0,alone | /2/h/0,/3/h/0,alone | /1/h/0,/3/h/0,with the menu's", sets.join(" | "));
			for each (var end:Function in stops) end();
			next();
			endCalls();
		}

		// a popup has a bar of its own in its file, beside smaller ones
		private static function popupHints():void
		{
			var popup:Popup = new Popup();
			var said:int = 0;
			var endCalls:Function = Fixture.scriptCalls(stage, function(event:String, args:Array):void { said++; });
			stage.addChildAt(popup, 0);
			var end:Function = KeyHints.show(popup, [{nav: Input.PRESS, text: "x"}]);
			Fixture.frame(stage);
			end();
			Fixture.frame(stage);
			Fixture.check("KeyHints in a popup without a bar", said == 0, String(said));

			var side:ModuleInputFeedback = new ModuleInputFeedback();
			var holder:Sprite = new Sprite();
			var bar:ModuleInputFeedback = new ModuleInputFeedback();
			popup.addChild(side);
			popup.addChild(holder);
			holder.addChild(bar);
			bar.name = "mcInputFeedback";
			side.handleSetupButtons([ModuleInputFeedback.hint(2, "gamepad_L1", 49, "left")]);
			bar.handleSetupButtons([ModuleInputFeedback.hint(0, "enter-gamepad_A", 69, "select"), ModuleInputFeedback.hint(1, "escape-gamepad_B", 27, "close")]);
			var now:Function = function(b:ModuleInputFeedback):String {
				Fixture.frame(stage);
				var out:Array = [];
				for each (var h:Object in b.buttons) out.push(h.label + (h.hasHoldPrefix ? " " + h.holdDuration : ""));
				return out.join();
			};
			var pad:Boolean = InputManager.pad;
			InputManager.pad = false;
			var got:Array = [now(bar)];
			var add:Function = KeyHints.show(holder, [{nav: Input.PRESS, text: "load"}, {pad: "gamepad_X", key: 8, text: "delete", holdMs: 1500}, {pad: "gamepad_Y", text: "pad"}]);
			got.push(now(bar));
			bar.release("", 13);                                   // the mod's key
			bar.release("", 27);                                   // the popup's
			InputManager.pad = true;
			bar.refreshButtonList();                               // the game does so when the device changes
			got.push(now(bar));
			InputManager.pad = false;
			bar.appendButton(3, "gamepad_R1", 51, "new");          // the popup changes its hints meanwhile
			got.push(now(bar));
			var alone:Function = KeyHints.show(holder, [{nav: Input.PRESS, text: "done"}], true);
			got.push(now(bar), now(side));
			bar.release("", 27);                                   // no hint for it: the popup must not act either
			alone();
			add();
			bar.release("", 27);                                   // the key that ended them: not before the next frame
			got.push(now(bar));
			bar.release("", 27);
			Fixture.check("KeyHints in a popup: the hints", got.join(" | ") == "select,close | close,load,delete 1.5 | close,load,delete 1.5,pad"
				+ " | close,new,load,delete 1.5 | done | left | select,close,new", got.join(" | "));
			Fixture.check("KeyHints in a popup: the keys", bar.actions.join() == "1,1", bar.actions.join());

			holder.removeChild(bar);
			popup.removeChild(side);
			bar = new ModuleInputFeedback();                       // another name, and nothing in it
			bar.name = "mcInpuFeedback";
			popup.addChild(bar);
			KeyHints.show(holder, [{nav: Input.BACK, text: "back"}]);
			got = [now(bar)];
			popup.removeChild(holder);
			got.push(now(bar));
			Fixture.check("KeyHints in a popup with an empty bar", got.join(" | ") == "back | " && said == 0, got.join(" | ") + " " + said);
			stage.removeChild(popup);
			InputManager.pad = pad;
			endCalls();
		}
	}
}
