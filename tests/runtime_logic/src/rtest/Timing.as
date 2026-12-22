package rtest
{
	import flash.display.Sprite;
	import flash.display.Stage;
	import uixl.Frame;
	import uixl.Log;

	/** uixl.Frame */
	public class Timing
	{
		private static var stage:Stage;
		private static var d:Sprite;
		private static var n:int;

		public static function run(root:Sprite):void
		{
			stage = root.stage;
			d = new Sprite();
			root.addChild(d);
			after();
			until();
			several(root);
			work();
			root.removeChild(d);
		}

		private static function count():void { n++; }

		private static function after():void
		{
			n = 0;
			Frame.after(d, 30, count);
			Fixture.frame(stage);
			var early:int = n;
			Fixture.frame(stage, 40);
			Fixture.frame(stage, 40);
			Fixture.check("Frame.after runs once, not early", early == 0 && n == 1, early + " " + n);
			n = 0;
			Frame.after(d, -5, count);
			Frame.after(d, 0, count)();     // cancelled
			Frame.after(null, 5, null)();
			Fixture.frame(stage);
			Fixture.check("Frame.after without a time, cancelled, without an object", n == 1, String(n));
		}

		private static function until():void
		{
			var seen:Array = [];
			Frame.until(d, 30, function(ms:int):Boolean { seen.push(ms); return false; });
			Fixture.frame(stage, 5);
			Fixture.frame(stage, 40);
			Fixture.frame(stage, 5);
			Fixture.check("Frame.until ends at its time", seen.length == 2 && seen[0] >= 5 && seen[0] <= 30 && seen[1] == 30, seen.join());
			n = 0;
			Frame.until(d, 1000, function(ms:int):Boolean { return ++n == 2; });
			for (var i:int = 0; i < 4; i++) Fixture.frame(stage);
			Fixture.check("Frame.until ends with true", n == 2, String(n));
			n = 0;
			Frame.until(d, 1000, function(ms:int):Boolean { n++; throw new Error("boom"); });
			Fixture.frame(stage);
			Fixture.frame(stage);
			var last:String = Log.lines[Log.lines.length - 1];
			Fixture.check("Frame.until reports an error and ends", n == 1 && last.indexOf("boom") > 0, n + " " + last);
		}

		// one ends another, one begins meanwhile, one waits for the stage; all end with their object
		private static function several(root:Sprite):void
		{
			var off:Sprite = new Sprite();
			var log:Array = [];
			Frame.after(off, 0, function():void { log.push("off"); });
			Frame.after(d, 0, function():void { stop(); log.push("a"); Frame.after(d, 0, function():void { log.push("new"); }); });
			var stop:Function = Frame.until(d, 1000, function(ms:int):Boolean { log.push("cancelled"); return false; });
			Frame.until(d, 1000, function(ms:int):Boolean { log.push("b"); return false; });
			Fixture.frame(stage);
			root.addChild(off);
			Fixture.frame(stage);
			Fixture.frame(stage);
			root.removeChild(d);
			Fixture.frame(stage);
			root.addChild(d);
			Fixture.frame(stage);
			root.removeChild(off);
			Fixture.check("Frame with several at once, up to leaving the stage", log.join() == "a,b,b,new,off,b", log.join());
		}

		// 1000 a second, at most 4 a frame
		private static function work():void
		{
			var got:Array = [];
			var todo:int = 10;
			Frame.work(d, function(most:int):int { got.push(most); most = Math.min(most, todo); todo -= most; return most; }, 1000, 4, 20);
			Fixture.frame(stage, 30);       // the time counts from here, and 20 ms pass first
			Fixture.frame(stage, 5);
			var before:int = got.length;
			for (var i:int = 0; i < 6; i++) Fixture.frame(stage, 20);
			Fixture.check("Frame.work", before == 0 && got.join() == "4,4,4,4", before + " " + got.join());
			got = [];
			Frame.work(d, function(most:int):int { got.push(most); return got.length == 1 ? 24 : 0; }, 1000, 4);
			Fixture.frame(stage);
			Fixture.frame(stage, 5);        // does 24 where 4 are due: the next not before 20 more ms have passed
			Fixture.frame(stage, 4);
			var still:int = got.length;
			for (i = 0; i < 12; i++) Fixture.frame(stage, 5);
			Fixture.check("Frame.work with more than asked for", still == 1 && got.length == 2, still + " " + got.join());
		}
	}
}
