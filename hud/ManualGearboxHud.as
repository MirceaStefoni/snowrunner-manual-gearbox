package
{
   import flash.display.DisplayObject;
   import flash.display.DisplayObjectContainer;
   import flash.display.MovieClip;
   import flash.display.Shape;
   import flash.display.Sprite;
   import flash.events.Event;
   import flash.events.IOErrorEvent;
   import flash.events.SecurityErrorEvent;
   import flash.geom.Matrix;
   import flash.geom.Rectangle;
   import flash.net.URLLoader;
   import flash.net.URLRequest;
   import flash.net.URLVariables;
   import flash.text.TextField;
   import flash.text.TextFieldAutoSize;
   import flash.text.TextFormat;
   import flash.utils.getDefinitionByName;
   import flash.utils.getTimer;

   public class ManualGearboxHud extends Sprite
   {
      private const BRIDGE:String = "MANUAL_GEARBOX_BRIDGE";
      __LAYOUT__

      private var loader:URLLoader;
      private var loading:Boolean = false;
      private var started:int = 0;
      private var due:int = 0;
      private var sequence:int = 0;
      private var state:URLVariables;
      private var widget:MovieClip;
      private var canvas:Sprite;
      private var built:String = "";
      private var nodes:Object;
      private var labels:Object;
      private var labelColor:uint = 0xFFFFFF;
      private var segments:Array;
      private var highlighted:String = "";
      private var footer:TextField;
      private var footerClip:MovieClip;
      private var center:Number = 0;
      private var runner:MovieClip;
      private var holding:Boolean = false;
      private var releasing:int = -1;
      private var grabs:int = -1;
      private var closing:Boolean = false;
      private var tapped:Boolean = false;
      private var centers:Object;
      private var tints:Object = {};
      private var fills:Object = {};
      private var cursorX:Number = 0;
      private var cursorY:Number = 0;
      private var hiding:Boolean = false;
      private var frameTime:int = 0;
      private var stateTime:int = 0;
      private var pressTime:int = 0;
      private var playing:Array = [];

      public function ManualGearboxHud()
      {
         super();
         this.mouseEnabled = false;
         this.mouseChildren = false;
         this.loader = new URLLoader();
         this.loader.addEventListener(Event.COMPLETE,this.received);
         this.loader.addEventListener(IOErrorEvent.IO_ERROR,this.failed);
         this.loader.addEventListener(SecurityErrorEvent.SECURITY_ERROR,this.failed);
         this.addEventListener(Event.ENTER_FRAME,this.tick);
         this.addEventListener(Event.REMOVED_FROM_STAGE,this.removed);
      }

      private function tick(event:Event) : void
      {
         try
         {
            this.update();
         }
         catch(error:Error)
         {
            this.state = null;
            this.built = "";
            this.restore();
         }
      }

      private function update() : void
      {
         var box:DisplayObjectContainer = this.parent;
         if(!box || !this.stage)
         {
            return;
         }
         var current:MovieClip = box.getChildByName("transmission") as MovieClip;
         if(!current)
         {
            return;
         }
         if(current !== this.widget)
         {
            this.restore();
            this.widget = current;
            this.built = "";
         }
         if(!this.canvas)
         {
            this.canvas = new Sprite();
            this.canvas.mouseEnabled = false;
            this.canvas.mouseChildren = false;
            this.canvas.visible = false;
            this.addChild(this.canvas);
         }
         var now:int = getTimer();
         if(this.state && now - this.stateTime > 500)
         {
            this.state = null;
         }
         var elapsed:Number = Math.min(0.1,Math.max(0,(now - this.frameTime) / 1000));
         this.frameTime = now;
         var count:int = this.state ? Math.max(1,Math.min(32,int(this.state.count))) : 1;
         var caps:int = this.state ? int(this.state.caps) : 0;
         this.align(count,caps);
         var shown:Boolean = this.onScreen(box) && this.widget.visible;
         if(shown && this.state && String(this.state.active) == "1")
         {
            this.show(count,caps,elapsed);
         }
         else
         {
            this.restore();
         }
         if(this.loading && now - this.started > 600)
         {
            try
            {
               this.loader.close();
            }
            catch(error:Error)
            {
            }
            this.loading = false;
         }
         if(!this.loading && now >= this.due)
         {
            this.request(shown,now);
         }
      }

      private function onScreen(item:DisplayObject) : Boolean
      {
         while(item)
         {
            if(!item.visible || item.alpha <= 0.01)
            {
               return false;
            }
            item = item.parent;
         }
         return true;
      }

      private function part(group:String, name:String) : Boolean
      {
         var holder:DisplayObjectContainer = this.widget.getChildByName(group) as DisplayObjectContainer;
         if(!holder || !holder.visible)
         {
            return false;
         }
         var item:DisplayObject = holder.getChildByName(name);
         return item != null && item.visible;
      }

      private function parts() : int
      {
         var names:Array = ["passes","pass_r","passes","pass_h","passes","pass_l","passes","pass_n","passes","pass_a","ends","end_l_up","ends","end_l_down","ends","end_l_up_ex","ends","end_l_down_ex","ways","way_l_up","ways","way_l_down","ways","way_l_up_ex","ways","way_l_down_ex","links","link_l_up","links","link_l_down","links_exp","link_l_up","links_exp","link_l_down"];
         var mask:int = 0;
         var i:int = 0;
         while(i < names.length)
         {
            if(this.part(names[i],names[i + 1]))
            {
               mask = mask | 1 << int(i / 2);
            }
            i = i + 2;
         }
         return mask;
      }

      private function request(shown:Boolean, now:int) : void
      {
         var m:Matrix = this.canvas.transform.concatenatedMatrix;
         var scale:int = Math.round(Math.sqrt(m.a * m.a + m.b * m.b) * 1000);
         var angle:int = Math.round(Math.atan2(m.b,m.a) * 180 / Math.PI);
         var flags:int = (shown ? 1 : 0) | (this.canvas.visible ? 2 : 0);
         var url:String = this.BRIDGE + "_" + this.sequence + "_" + flags + "_" + (shown ? this.parts() : 0) + "_" + scale + "_" + angle + ".txt";
         this.sequence = (this.sequence + 1) % 100000;
         this.loading = true;
         this.started = now;
         this.due = now + 15;
         this.loader.load(new URLRequest(url));
      }

      private function received(event:Event) : void
      {
         this.loading = false;
         try
         {
            var data:URLVariables = new URLVariables(String(this.loader.data).replace(/\s+$/,""));
            if(String(data.v) == "1")
            {
               this.state = data;
               this.stateTime = getTimer();
            }
         }
         catch(error:Error)
         {
         }
      }

      private function failed(event:Event) : void
      {
         this.loading = false;
      }

      private function removed(event:Event) : void
      {
         this.restore();
         if(this.loading)
         {
            try
            {
               this.loader.close();
            }
            catch(error:Error)
            {
            }
            this.loading = false;
         }
         this.state = null;
         this.built = "";
      }

      private function restore() : void
      {
         if(this.hiding && this.widget)
         {
            this.widget.alpha = 1;
         }
         this.hiding = false;
         this.holding = false;
         this.releasing = -1;
         this.closing = false;
         this.tapped = false;
         if(this.runner)
         {
            this.runner.visible = false;
         }
         if(this.canvas)
         {
            this.canvas.visible = false;
         }
      }

      private function columns(count:int, caps:int) : int
      {
         return Math.ceil((count + ((caps & 1) != 0 ? 1 : 0)) / 2);
      }

      private function align(count:int, caps:int) : void
      {
         var right:Number = this.FIRST_X + (this.columns(count,caps) - 1) * this.COLUMN_SPACING;
         var left:Number = (caps & 28) != 0 ? this.LOW_X : this.FIRST_X;
         var fit:Number = Math.min(1,this.FIT_WIDTH / Math.max(1,right - left + 2 * this.NODE_RADIUS));
         var m:Matrix = this.widget.transform.matrix.clone();
         var ox:Number = this.ANCHOR_X - right * fit / this.UNIT;
         var oy:Number = this.ANCHOR_Y - this.RAIL_Y * fit / this.UNIT;
         m.tx = m.tx + (m.a * ox + m.c * oy);
         m.ty = m.ty + (m.b * ox + m.d * oy);
         m.a = m.a * fit / this.UNIT;
         m.b = m.b * fit / this.UNIT;
         m.c = m.c * fit / this.UNIT;
         m.d = m.d * fit / this.UNIT;
         this.canvas.transform.matrix = m;
      }

      private function key(mode:int, gear:int) : String
      {
         switch(mode)
         {
            case 1:
               return "g" + gear;
            case 2:
               return "r";
            case 3:
               return "h";
            case 4:
               return "l";
            case 5:
               return "lp";
            case 6:
               return "lm";
            default:
               return "n";
         }
      }

      private function status(mode:int, gear:int, count:int) : String
      {
         switch(mode)
         {
            case 1:
               return "MANUAL " + gear + "/" + count;
            case 2:
               return "MANUAL R";
            case 3:
               return "MANUAL H";
            case 4:
               return "MANUAL L";
            case 5:
               return "MANUAL L+";
            case 6:
               return "MANUAL L-";
            default:
               return "MANUAL N";
         }
      }

      private function show(count:int, caps:int, elapsed:Number) : void
      {
         this.widget.alpha = 0;
         this.hiding = true;
         var mode:int = int(this.state.mode);
         var gear:int = int(this.state.gear);
         var layout:String = count + ":" + caps;
         if(layout != this.built)
         {
            this.build(count,caps);
            this.built = layout;
            this.highlighted = "";
            this.holding = false;
            this.releasing = -1;
            this.closing = false;
            this.tapped = false;
            this.grabs = int(this.state.grab);
         }
         this.canvas.visible = true;
         this.highlight(this.key(mode,gear),this.status(mode,gear,count));
         this.move(String(this.state.lever) == "1",int(this.state.grab),Number(this.state.cx),Number(this.state.cy),elapsed);
      }

      private function highlight(name:String, text:String) : void
      {
         if(name == this.highlighted)
         {
            return;
         }
         var old:MovieClip = this.nodes[this.highlighted] as MovieClip;
         var next:MovieClip = this.nodes[name] as MovieClip;
         this.tint(this.highlighted,false);
         this.tint(name,true);
         if(old && !this.fills[this.highlighted])
         {
            this.play(old,"out",21,30);
         }
         if(next && !this.fills[name])
         {
            if(this.highlighted == "")
            {
               next.gotoAndStop(20);
            }
            else
            {
               this.play(next,"over",11,20);
            }
         }
         var fill:Shape = this.fills[name] as Shape;
         if(fill)
         {
            fill.alpha = 1;
         }
         this.highlighted = name;
         this.footer.text = text;
         this.footerClip.x = this.center + this.COLUMN_SPACING / 2 - (this.footer.x + this.footer.width / 2) * this.UNIT;
      }

      private function tint(name:String, dark:Boolean) : void
      {
         var field:TextField = this.labels[name] as TextField;
         if(!field || this.tints[name] === dark)
         {
            return;
         }
         this.tints[name] = dark;
         var color:uint = dark ? 0x262626 : this.labelColor;
         var format:TextFormat = field.getTextFormat();
         format.color = color;
         field.setTextFormat(format);
         field.defaultTextFormat = format;
         field.textColor = color;
      }

      private function play(clip:MovieClip, label:String, first:int, last:int) : void
      {
         for each(var item:Array in this.playing)
         {
            if(item[0] === clip)
            {
               this.playing.splice(this.playing.indexOf(item),1);
               break;
            }
         }
         clip.gotoAndPlay(label);
         this.playing.push([clip,first,last]);
      }

      private function hold() : void
      {
         var i:int = this.playing.length - 1;
         while(i >= 0)
         {
            var item:Array = this.playing[i];
            var clip:MovieClip = item[0];
            if(clip.currentFrame >= item[2] || clip.currentFrame < item[1])
            {
               clip.gotoAndStop(item[2]);
               this.playing.splice(i,1);
            }
            i--;
         }
      }

      private function move(lever:Boolean, grab:int, tx:Number, ty:Number, elapsed:Number) : void
      {
         var now:int = getTimer();
         var pressed:Boolean = grab != this.grabs;
         this.grabs = grab;
         if(pressed)
         {
            if(!this.holding && this.releasing < 0 && !this.closing)
            {
               this.cursorX = tx;
               this.cursorY = ty;
            }
            this.play(this.runner,"over",11,20);
            this.closing = true;
            this.pressTime = now;
            this.releasing = -1;
            this.tapped = !lever;
         }
         else if(lever && !this.holding && !this.closing)
         {
            this.cursorX = tx;
            this.cursorY = ty;
            this.runner.gotoAndStop("down");
            this.releasing = -1;
         }
         else if(!lever && this.holding)
         {
            this.tapped = true;
         }
         this.holding = lever;
         this.hold();
         if(this.closing && (this.runner.currentFrame >= 20 || this.runner.currentFrame < 11 || now - this.pressTime > 600))
         {
            this.closing = false;
            if(lever)
            {
               this.runner.gotoAndStop("down");
            }
         }
         if(this.tapped && !this.closing)
         {
            this.tapped = false;
            this.play(this.runner,"out_good",21,30);
            this.releasing = now;
         }
         var k:Number = 1 - Math.exp(-elapsed * 28);
         this.cursorX = this.cursorX + (tx - this.cursorX) * k;
         this.cursorY = this.cursorY + (ty - this.cursorY) * k;
         this.snap();
         if(this.releasing >= 0 && now - this.releasing > 450)
         {
            this.releasing = -1;
         }
         for(var key:String in this.fills)
         {
            var disc:Shape = this.fills[key] as Shape;
            if(key != this.highlighted && disc.alpha > 0)
            {
               disc.alpha = Math.max(0,disc.alpha - elapsed * 6);
            }
         }
         this.runner.visible = lever || this.closing || this.tapped || this.releasing >= 0;
         this.runner.x = this.cursorX;
         this.runner.y = this.cursorY;
         var nearest:Number = Number.MAX_VALUE;
         for(var name:String in this.labels)
         {
            var c:Array = this.centers[name] as Array;
            var dx:Number = this.cursorX - c[0];
            var dy:Number = this.cursorY - c[1];
            nearest = Math.min(nearest,Math.sqrt(dx * dx + dy * dy));
            this.tint(name,name == this.highlighted);
         }
         var t:Number = Math.max(0,Math.min(1,(nearest - this.NODE_RADIUS * 0.3) / (this.NODE_RADIUS * 0.9)));
         this.runner.alpha = 0.25 + 0.75 * t * t * (3 - 2 * t);
      }

      private function snap() : void
      {
         var bestX:Number = this.cursorX;
         var bestY:Number = this.cursorY;
         var best:Number = Number.MAX_VALUE;
         for each(var s:Array in this.segments)
         {
            var dx:Number = s[2] - s[0];
            var dy:Number = s[3] - s[1];
            var span:Number = dx * dx + dy * dy;
            var t:Number = span > 0 ? Math.max(0,Math.min(1,((this.cursorX - s[0]) * dx + (this.cursorY - s[1]) * dy) / span)) : 0;
            var px:Number = s[0] + dx * t;
            var py:Number = s[1] + dy * t;
            var d:Number = (px - this.cursorX) * (px - this.cursorX) + (py - this.cursorY) * (py - this.cursorY);
            if(d < best)
            {
               best = d;
               bestX = px;
               bestY = py;
            }
         }
         this.cursorX = bestX;
         this.cursorY = bestY;
      }

      private function prepare(clip:MovieClip) : MovieClip
      {
         try
         {
            clip.stopAnim = function():void
            {
               clip.stop();
            };
         }
         catch(error:Error)
         {
         }
         clip.mouseEnabled = false;
         clip.mouseChildren = false;
         var i:int = 0;
         while(i < clip.numChildren)
         {
            var child:MovieClip = clip.getChildAt(i) as MovieClip;
            if(child)
            {
               this.prepare(child);
            }
            i++;
         }
         return clip;
      }

      private function symbol(name:String, frame:int = 1) : MovieClip
      {
         var type:Class = getDefinitionByName(name) as Class;
         var clip:MovieClip = this.prepare(new type() as MovieClip);
         clip.gotoAndStop(Math.max(1,Math.min(frame,clip.totalFrames)));
         return clip;
      }

      private function label(text:String, size:Number) : TextField
      {
         var holder:MovieClip = this.symbol("hud_lib_fla.hud_transmission_status_91");
         var field:TextField = holder.text.textField as TextField;
         holder.text.removeChild(field);
         var format:TextFormat = field.getTextFormat();
         format.size = size;
         format.align = "center";
         field.defaultTextFormat = format;
         field.multiline = false;
         field.wordWrap = false;
         field.autoSize = TextFieldAutoSize.CENTER;
         field.selectable = false;
         field.mouseEnabled = false;
         field.text = text;
         field.setTextFormat(format);
         field.scaleX = this.UNIT;
         field.scaleY = this.UNIT;
         return field;
      }

      private function line(x1:Number, y1:Number, x2:Number, y2:Number) : void
      {
         var dx:Number = x2 - x1;
         var dy:Number = y2 - y1;
         var length:Number = Math.sqrt(dx * dx + dy * dy);
         if(length <= 0)
         {
            return;
         }
         var way:MovieClip = this.symbol("hud_lib_fla.hud_transmission_way_75");
         var bounds:Rectangle = way.getBounds(way);
         if(bounds.height <= 0)
         {
            return;
         }
         var angle:Number = Math.atan2(dy,dx) - Math.PI / 2;
         way.scaleX = this.UNIT;
         way.scaleY = length / bounds.height;
         way.rotation = angle * 180 / Math.PI;
         var lx:Number = (bounds.x + bounds.width / 2) * way.scaleX;
         var ly:Number = bounds.y * way.scaleY;
         way.x = x1 - Math.cos(angle) * lx + Math.sin(angle) * ly;
         way.y = y1 - Math.sin(angle) * lx - Math.cos(angle) * ly;
         this.canvas.addChild(way);
      }

      private function join(x1:Number, y1:Number, r1:Number, x2:Number, y2:Number, r2:Number) : void
      {
         this.segments.push([x1,y1,x2,y2]);
         var dx:Number = x2 - x1;
         var dy:Number = y2 - y1;
         var length:Number = Math.sqrt(dx * dx + dy * dy);
         if(length > r1 + r2)
         {
            this.line(x1 + dx * r1 / length,y1 + dy * r1 / length,x2 - dx * r2 / length,y2 - dy * r2 / length);
         }
      }

      private function node(name:String, text:String, x:Number, y:Number, symbolName:String, small:Boolean = false) : void
      {
         var clip:MovieClip = this.symbol(symbolName);
         clip.scaleX = this.UNIT;
         clip.scaleY = this.UNIT;
         clip.x = x - (small ? 5 : 10) * this.UNIT;
         clip.y = y - (small ? 5 : 10) * this.UNIT;
         this.canvas.addChild(clip);
         this.nodes[name] = clip;
         if(!small)
         {
            var i:int = 1;
            while(i < clip.numChildren)
            {
               clip.getChildAt(i).visible = false;
               i++;
            }
            var fill:Shape = new Shape();
            fill.graphics.beginFill(0xFFFFFF);
            fill.graphics.drawCircle(0,0,10 * this.UNIT);
            fill.graphics.endFill();
            fill.x = x;
            fill.y = y;
            fill.alpha = 0;
            this.canvas.addChild(fill);
            this.fills[name] = fill;
         }
         if(text != "")
         {
            var field:TextField = this.label(text,small ? 12 : 10);
            field.x = small ? x + 28 : x - field.width / 2;
            field.y = y - field.height / 2;
            this.canvas.addChild(field);
            if(!small)
            {
               this.labelColor = field.textColor;
               this.labels[name] = field;
               this.centers[name] = [x,y];
            }
         }
      }

      private function build(count:int, caps:int) : void
      {
         while(this.canvas.numChildren)
         {
            this.canvas.removeChildAt(0);
         }
         this.nodes = {};
         this.labels = {};
         this.centers = {};
         this.tints = {};
         this.fills = {};
         this.playing = [];
         this.segments = [];
         var r:Number = this.NODE_RADIUS;
         var cols:int = this.columns(count,caps);
         var right:Number = this.FIRST_X + (cols - 1) * this.COLUMN_SPACING;
         this.center = this.FIRST_X + int((cols - 1) / 2) * this.COLUMN_SPACING;
         var left:Number = (caps & 28) != 0 ? this.LOW_X : this.FIRST_X;
         this.join(left,this.RAIL_Y,0,this.center,this.RAIL_Y,r);
         this.join(this.center,this.RAIL_Y,r,right,this.RAIL_Y,0);
         var n:int = 1;
         while(n <= count)
         {
            var x:Number = this.FIRST_X + int((n - 1) / 2) * this.COLUMN_SPACING;
            var y:Number = (n - 1) % 2 ? this.LOWER_Y : this.UPPER_Y;
            this.join(x,this.RAIL_Y,x == this.center ? r : 0,x,y,r);
            this.node("g" + n,String(n),x,y,"hud_lib_fla.hud_transmission_pass_a_80");
            n++;
         }
         this.node("n","N",this.center,this.RAIL_Y,"hud_lib_fla.hud_transmission_pass_a_80");
         if((caps & 1) != 0)
         {
            var rx:Number = this.FIRST_X + int(count / 2) * this.COLUMN_SPACING;
            this.join(rx,this.RAIL_Y,rx == this.center ? r : 0,rx,this.LOWER_Y,r);
            this.node("r","R",rx,this.LOWER_Y,"hud_lib_fla.hud_transmission_pass_a_80");
         }
         if((caps & 2) != 0)
         {
            this.join(this.FIRST_X,this.UPPER_Y,r,this.HIGH_X,this.HIGH_BEND_Y,0);
            this.join(this.HIGH_X,this.HIGH_BEND_Y,0,this.HIGH_X,this.HIGH_Y,r);
            this.node("h","H",this.HIGH_X,this.HIGH_Y,"hud_lib_fla.hud_transmission_pass_a_80");
         }
         var low:Number = (caps & 4) != 0 ? r : 0;
         if((caps & 12) != 0)
         {
            this.join(this.LOW_X,this.LOW_Y,low,this.LOW_X,this.RAIL_Y,0);
         }
         if((caps & 4) != 0)
         {
            this.node("l","L",this.LOW_X,this.LOW_Y,"hud_lib_fla.hud_transmission_pass_a_80");
         }
         if((caps & 8) != 0)
         {
            this.join(this.LOW_X,this.LOW_PLUS_Y,14,this.LOW_X,this.LOW_Y,low);
            this.node("lp","+",this.LOW_X,this.LOW_PLUS_Y,"hud_lib_fla.hud_transmission_end_77",true);
         }
         if((caps & 16) != 0)
         {
            this.join(this.LOW_X,this.RAIL_Y,0,this.LOW_X,this.LOW_MINUS_Y,14);
            this.node("lm","-",this.LOW_X,this.LOW_MINUS_Y,"hud_lib_fla.hud_transmission_end_77",true);
         }
         this.footerClip = this.symbol("hud_lib_fla.hud_transmission_status_91");
         this.footer = this.footerClip.text.textField as TextField;
         this.footer.wordWrap = false;
         this.footer.multiline = false;
         this.footer.autoSize = TextFieldAutoSize.LEFT;
         this.footerClip.scaleX = this.UNIT;
         this.footerClip.scaleY = this.UNIT;
         this.footerClip.y = this.FOOTER_Y;
         this.canvas.addChild(this.footerClip);
         this.runner = this.symbol("hud_transmission_runner");
         var height:MovieClip = this.runner.getChildByName("runner_height") as MovieClip;
         if(height)
         {
            height.gotoAndStop(1);
         }
         this.runner.scaleX = this.UNIT;
         this.runner.scaleY = this.UNIT;
         this.runner.visible = false;
         this.canvas.addChild(this.runner);
         for each(var field:TextField in this.labels)
         {
            this.canvas.setChildIndex(field,this.canvas.numChildren - 1);
         }
      }
   }
}
