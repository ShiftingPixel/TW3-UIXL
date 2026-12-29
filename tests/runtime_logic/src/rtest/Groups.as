package rtest
{
	import flash.display.MovieClip;
	import flash.display.Sprite;
	import flash.display.Stage;
	import flash.events.Event;
	import flash.events.MouseEvent;
	import flash.geom.Point;
	import red.game.witcher3.managers.InputManager;
	import scaleform.clik.constants.InputValue;
	import scaleform.clik.constants.NavigationCode;
	import scaleform.clik.events.InputEvent;
	import scaleform.clik.managers.InputDelegate;
	import uixl.Control;
	import uixl.Focus;
	import uixl.Input;

	/** uixl.Control and Focus */
	public class Groups
	{
		private static const DOWN:String = InputValue.KEY_DOWN;
		private static const UP:String = InputValue.KEY_UP;
		private static var stage:Stage;
		private static var area:Sprite;     // what a test adds, new for each

		public static function run(root:Sprite):void
		{
			stage = root.stage;
			var clock:Function = Control.clock;
			for each (var test:Function in [press, mouse, group, join, edge, keys, lostRelease, sections, mouseTakesOver])
			{
				area = new Sprite();
				root.addChild(area);
				test();
				root.removeChild(area);
				Control.clock = clock;
				Fixture.frame(stage, 220);  // by then a group has given its keys back
			}
		}

		private static function controls(n:int):Array
		{
			var out:Array = [];
			for (var i:int = 0; i < n; i++)
			{
				var c:Control = new Control(Fixture.box(area, 50, 50));
				c.data = i;
				out.push(c);
			}
			return out;
		}

		// a key as the menu gets it, after the delegate
		private static function menuKey(nav:String, value:String = "keyDown"):void
		{
			stage.dispatchEvent(new InputEvent(InputEvent.INPUT, {navEquivalent: nav, value: value, code: 0, fromJoystick: true}));
		}

		private static function move(over:Sprite, type:String, by:Number = 0):void
		{
			var at:Point = over.globalToLocal(new Point(stage.mouseX + by, stage.mouseY));
			over.dispatchEvent(new MouseEvent(type, true, false, at.x, at.y));
		}

		// ----- Control -----

		private static function press():void
		{
			var now:int = 0;
			Control.clock = function():int { return now; };
			var log:Array = [];
			var c:Control = controls(1)[0];
			c.onClick = function(c:Control):void { log.push("click"); };
			var hold:Function = function(ms:int, inside:Boolean = true):void {
				c.pressStart();
				now += ms / 2;
				c.tick();
				log.push(c.holdProgress());
				now += ms / 2;
				c.tick();
				c.pressEnd(inside);
			};
			hold(5000);                     // without onHold a long press clicks too
			c.onHold = function(c:Control):void { log.push("hold"); };
			c.holdMs = 1000;
			hold(100);
			hold(1000);
			hold(500);                      // given up: too long for a click, too short for the hold
			hold(100, false);               // let go outside
			c.disabled = true;
			Fixture.check("Control: click, hold, given up, disabled", log.join() == "1,click,0.05,click,0.5,hold,0.25,0.05" && !c.pressStart(), log.join());
		}

		// a mouse that lies still over a control does not hover while the player uses keys
		private static function mouse():void
		{
			var said:Array = [];
			var c:Control = controls(1)[0];
			var say:Function = function(c:Control, on:Boolean):void { said.push(on); };
			c.onHover = say;
			var f:Focus = new Focus([c]);
			move(c.sprite, MouseEvent.ROLL_OVER);
			f.enter();
			move(c.sprite, MouseEvent.MOUSE_MOVE);
			var still:Boolean = c.hover;
			move(c.sprite, MouseEvent.MOUSE_MOVE, 5);
			Fixture.check("Control: a resting mouse does not hover after Focus moved", !still && c.hover && said.join() == "true,false,true", still + " " + said.join());
			f.leave();
			move(c.sprite, MouseEvent.ROLL_OUT);
			said.length = 0;
			c.onHover = function(c:Control, on:Boolean):void { said.push(on); if (on) f.enter(); };
			move(c.sprite, MouseEvent.ROLL_OVER);
			Fixture.check("Control: onHover may give its group the focus", c.hover && f.active && said.join() == "true", said.join());
			f.leave();
			c.onHover = say;
			said.length = 0;
			InputManager.pad = true;
			InputManager.getInstance().dispatchEvent(new Event("controller_change"));
			move(c.sprite, MouseEvent.ROLL_OUT);
			move(c.sprite, MouseEvent.ROLL_OVER);
			var came:Boolean = c.hover;
			var clicks:int = 0;
			c.onClick = function(c:Control):void { clicks++; };
			move(c.sprite, MouseEvent.MOUSE_DOWN);
			move(c.sprite, MouseEvent.MOUSE_UP);
			InputManager.pad = false;
			Fixture.check("Control: a resting mouse with the gamepad, and a click", !came && c.hover && clicks == 1 && said.join() == "false,true", came + " " + clicks + " " + said.join());
		}

		// ----- Focus -----

		private static function group():void
		{
			var log:Array = [];
			var items:Array = controls(4);
			for each (var c:Control in items) c.onClick = function(c:Control):void { log.push("click " + c.data); };
			items[2].disabled = true;
			var f:Focus = new Focus(items, 0);
			f.onLeave = function(f:Focus, how:String):void { log.push(how); };
			var passed:Array = [];
			var game:Function = function(e:Object):void { passed.push(e.details.navEquivalent); };
			stage.addEventListener(InputEvent.INPUT, game, false, 0, false);
			f.enter();
			menuKey(NavigationCode.RIGHT);
			menuKey(NavigationCode.RIGHT);          // skips the disabled one
			menuKey(NavigationCode.RIGHT);          // the end: right does not leave
			log.push(f.index);
			menuKey(NavigationCode.GAMEPAD_A);
			menuKey(NavigationCode.GAMEPAD_A, UP);
			menuKey("tab");                         // not the group's
			menuKey(NavigationCode.UP);             // leaves
			menuKey(NavigationCode.LEFT);
			stage.removeEventListener(InputEvent.INPUT, game);
			Fixture.check("Focus: a row, skip, press, leave", log.join() == "3,click 3,up" && !f.active && !items[3].focused
				&& passed.join() == ["tab", NavigationCode.LEFT].join(), log.join() + " passed " + passed.join());
			var g:Focus = new Focus(items, 2);
			var steps:Array = [g.step(0, Input.DOWN), g.step(1, Input.DOWN), g.step(3, Input.UP), g.step(1, Input.LEFT)];
			Fixture.check("Focus: a grid", steps.join() == "-1,3,1,0", steps.join());
			// the arrow that left the group, still held: nothing for the menu before it is pressed again
			f.enter(0);
			menuKey("up");
			passed.length = 0;
			game = function(e:Object):void { if (!e.handled) passed.push(e.details.value); };
			stage.addEventListener(InputEvent.INPUT, game, false, -10, false);
			menuKey("up", InputValue.KEY_HOLD);
			menuKey("up", UP);
			var kept:Boolean = passed.length == 0;
			menuKey("up");
			stage.removeEventListener(InputEvent.INPUT, game);
			Fixture.check("Focus: the arrow that left is used up until its release", kept && passed.length > 0, kept + " " + passed.join());
		}

		// a list of the game in a module that has the focus
		private static function gameList():MovieClip
		{
			var module:MovieClip = new MovieClip();
			module.dataBindingKey = "test";
			module.focused = 1;
			var list:MovieClip = new MovieClip();
			module.addChild(list);
			area.addChild(module);
			return list;
		}

		// between a list of three that moves on "down" and a group; the menu counts what is left over for it
		private static function join():void
		{
			var f:Focus = new Focus(controls(2), 0);
			var list:MovieClip = gameList();
			var menu:int = 0;
			var lists:Function = function(e:Object):void {
				if (e.details.navEquivalent == NavigationCode.DOWN && list.selectedIndex < 2) { list.selectedIndex++; e.handled = true; }
			};
			var menus:Function = function(e:Object):void { if (!e.handled) menu++; };
			stage.addEventListener(InputEvent.INPUT, lists, false, 0, false);
			stage.addEventListener(InputEvent.INPUT, menus, false, -10, false);
			var said:Array = [];
			var step:Function = function(nav:String):void {
				menuKey(nav);
				said.push(list.selectedIndex + "/" + f.index + "/" + menu);
			};
			list.selectedIndex = 1;
			var part:Function = Focus.join(list, Input.DOWN, f, {at: 1});
			step(NavigationCode.DOWN);             // moves in the list
			step(NavigationCode.UP);               // not the direction: the menu's
			step(NavigationCode.DOWN);             // the edge: the group, the list without a selection
			step(NavigationCode.DOWN);             // not left in that direction
			step(NavigationCode.UP);               // back to the list
			list.parent["focused"] = 0;
			step(NavigationCode.DOWN);             // the module has not the focus: the menu's
			list.parent["focused"] = 1;
			part();
			step(NavigationCode.DOWN);
			Fixture.check("Focus.join", said.join(" ") == "2/-1/0 2/-1/1 -1/1/1 -1/1/1 2/-1/1 2/-1/2 2/-1/3", said.join(" "));
			// the D-pad, as the game sends it: dpad_... and then the arrow key. One press is one step
			said.length = 0;
			part = Focus.join(list, Input.DOWN, f);
			for each (var nav:String in ["dpad_down", "down", "dpad_right", "right", "dpad_up", "up"]) step(nav);
			part();
			Fixture.check("Focus.join: the D-pad", said.join(" ") == "2/-1/4 -1/0/4 -1/0/4 -1/1/4 -1/1/4 2/-1/4", said.join(" "));
			stage.removeEventListener(InputEvent.INPUT, lists);
			stage.removeEventListener(InputEvent.INPUT, menus);
		}

		// a list that goes on at its other end: edge is asked before the list moves
		private static function edge():void
		{
			var f:Focus = new Focus(controls(4), 0);
			var list:MovieClip = gameList();
			var part:Function = Focus.join(list, Input.UP, f, {edge: function(l:Object):Boolean { return l.selectedIndex == 0; }});
			var entered:Array = [];
			f.onEnter = function(f:Focus):void { entered.push(f.index + "/" + list.selectedIndex); f.set(3); };
			list.selectedIndex = 1;
			menuKey("up");
			var stays:Boolean = !f.active;
			list.selectedIndex = 0;
			menuKey("up");
			Fixture.check("Focus.join: edge, onEnter", stays && entered.join() == "0/-1" && f.index == 3, stays + " " + entered.join() + " " + f.index);
			list.selectedIndex = 2;                 // the game fills the list again
			Fixture.frame(stage);
			var parked:int = list.selectedIndex;
			f.leave();
			Fixture.check("Focus.join: the list has no selection until the group is left", parked == -1 && list.selectedIndex == 0, parked + " " + list.selectedIndex);
			part();
		}

		// the group's keys reach nothing else up to their release, all others do, and the menu's hints for them go
		private static function keys():void
		{
			var said:Array = [];
			var endCalls:Function = Fixture.scriptCalls(stage, function(event:String, args:Array):void { if (event.indexOf("OnUixlKeyHint") == 0) said.push(args.join("/")); });
			var got:Array = [];
			var endKeys:Function = Fixture.gameKeys(got);
			var log:Array = [];
			var c:Control = controls(1)[0];
			c.onClick = function(c:Control):void { log.push("click"); };
			var f:Focus = new Focus([c]);
			f.keys = ["gamepad_X"];
			f.onKey = function(f:Focus, i:Object):void { log.push(i.navCode + (i.down ? " down" : " up")); };
			f.enter();
			Fixture.frame(stage);
			Fixture.frame(stage);
			Fixture.check("Focus takes the menu's hints for its keys", said.join() == "enter-gamepad_A/13//0,/32//0,escape-gamepad_B/27//0,gamepad_X/0//0,true", said.join());
			said.length = 0;
			Fixture.tap(NavigationCode.GAMEPAD_A, 136);
			Fixture.tap("gamepad_X", 138);
			var none:Boolean = got.length == 0;
			Fixture.tap("gamepad_Y", 139);
			Fixture.check("Focus keeps its keys and no others", none && log.join() == "click,gamepad_X down,gamepad_X up" && got.length == 2, log.join() + " / " + got.join());
			got.length = 0;
			log.length = 0;
			var release:Function = Input.capture(function(e:Object):void { log.push("captured"); Input.consume(e); });
			Fixture.tap(NavigationCode.GAMEPAD_A, 136);
			release(true);
			Fixture.check("Focus leaves its keys to a capture", log.join() == "captured,captured", log.join());
			Fixture.tap(NavigationCode.GAMEPAD_B, 137);
			Fixture.frame(stage);
			Fixture.frame(stage);
			var kept:Boolean = !f.active && got.length == 0 && said.length == 0;    // the hints a little longer
			Fixture.frame(stage, 220);
			Fixture.frame(stage);
			Fixture.frame(stage);
			Fixture.tap("gamepad_X", 138);
			Fixture.check("Focus keeps B up to its release, then gives its keys back", kept && got.length == 2 && said.join() == "true", kept + " " + got.join() + " " + said.join());
			endKeys();
			endCalls();
		}

		private static function lostRelease():void
		{
			var got:Array = [];
			var endKeys:Function = Fixture.gameKeys(got);
			var c:Control = controls(1)[0];
			var f:Focus = new Focus([c]);
			f.enter();
			Fixture.send(NavigationCode.GAMEPAD_A, 136, DOWN);
			area.removeChild(c.sprite);
			Fixture.send(NavigationCode.GAMEPAD_A, 136, UP);
			Fixture.check("Focus gives its keys back at once with its element", !f.active && got.length == 1, f.active + " " + got.join());
			area.addChild(c.sprite);
			f.enter();
			Fixture.send(NavigationCode.GAMEPAD_A, 136, DOWN);      // its release goes to a popup
			f.leave();
			Fixture.frame(stage, 220);
			Fixture.send("gamepad_Y", 139, DOWN);
			Fixture.frame(stage, 220);
			got.length = 0;
			Fixture.tap(NavigationCode.GAMEPAD_A, 136);
			Fixture.check("Focus gives up a key whose release it never got", got.length == 2, got.join());
			endKeys();
		}

		// the right stick between the group, the list and the menu's modules
		private static function sections():void
		{
			var menu:MovieClip = new MovieClip();
			menu.currentModuleIdx = 3;
			stage.addChildAt(menu, 0);              // where the game's menu is
			var list:MovieClip = gameList();
			menu.addChild(list.parent);
			list.selectedIndex = 1;
			var items:Array = controls(2);
			for each (var c:Control in items) menu.addChild(c.sprite);
			var f:Focus = new Focus(items);
			var how:Array = [];
			f.onLeave = function(f:Focus, h:String):void { how.push(h); };
			var stop:Function = Focus.join(list, Input.DOWN, f);
			var taken:Boolean = true;               // a section of the game takes the stick
			var section:Function = function(e:Object):void { if (taken) e.handled = true; };
			stage.addEventListener(InputEvent.INPUT, section, false, 0, false);
			var push:Function = function(way:String):String
			{
				for each (var v:String in [DOWN, UP])
				{
					var details:Object = {navEquivalent: "rightStick" + way, value: v, code: 201, fromJoystick: false};
					var e:InputEvent = new InputEvent(InputEvent.INPUT, details);
					InputDelegate.getInstance().dispatchEvent(e);
					if (!e.handled) stage.dispatchEvent(new InputEvent(InputEvent.INPUT, details));   // as the game goes on
				}
				return (f.active ? "group" : "menu") + list.selectedIndex + "/" + menu.currentModuleIdx;
			};
			var got:Array = [push("Down")];
			taken = false;
			got.push(push("Down"), push("Down"), push("Up"), push("Down"), push("Right"));
			Fixture.check("Focus.join: the right stick to the group, back, and on to the module beside",
				got.join() == "menu1/3,group-1/3,group-1/3,menu1/3,group-1/3,menu1/4" && how.join() == "up,right", got.join() + " " + how.join());
			f.sections = {left: true};
			got = [push("Down")];
			f.enter();
			got.push(push("Right"), push("Left"));
			f.sections = null;
			f.enter();
			got.push(push("Left"));                 // not entered from the list: the menu keeps the stick
			Fixture.check("Focus.sections", got.join() == "menu1/4,group1/4,menu1/3,group1/3", got.join());
			f.leave();
			stop();
			stage.removeEventListener(InputEvent.INPUT, section);
			stage.removeChild(menu);
		}

		private static function mouseTakesOver():void
		{
			InputManager.pad = false;
			var menu:MovieClip = new MovieClip();
			stage.addChildAt(menu, 0);
			var module:Sprite = gameList().parent as Sprite;
			menu.addChild(module);
			var items:Array = controls(2);
			for each (var c:Control in items) menu.addChild(c.sprite);
			var f:Focus = new Focus(items);
			var how:Array = [];
			f.onLeave = function(f:Focus, h:String):void { how.push(h); };
			var after:Function = function(over:Sprite, by:Number):String
			{
				f.enter(0);
				move(over, MouseEvent.MOUSE_MOVE, by);
				Fixture.frame(stage);
				var out:String = f.active ? "stays" : "leaves";
				f.leave();
				return out;
			};
			var moves:Array = [after(module, 0), after(module, 9), after(items[0].sprite, 9), after(items[1].sprite, 9), after(menu, 9)];
			Fixture.check("Focus: the mouse takes over on a module or another control", moves.join() == "stays,leaves,stays,leaves,stays" && how.join() == "mouse,mouse",
				moves.join() + " " + how.join());
			stage.removeChild(menu);
		}
	}
}
