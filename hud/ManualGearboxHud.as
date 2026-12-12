package
{
   import flash.display.DisplayObject;
   import flash.display.DisplayObjectContainer;
   import flash.display.MovieClip;
   import flash.display.Sprite;
   import flash.display.Stage;
   import flash.events.Event;
   import flash.events.IOErrorEvent;
   import flash.events.MouseEvent;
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
      private var cursor:MovieClip;
      private var cursorBounds:Rectangle;
      private var cursorX:Number = 0;
      private var cursorY:Number = 0;
      private var drawn:String = "";
      private var hiding:Boolean = false;
      private var listening:Stage;
      private var tracking:Boolean = false;
      private var lastX:Number = 0;
      private var lastY:Number = 0;
      private var mouseDX:Number = 0;
      private var mouseDY:Number = 0;
      private var frameTime:int = 0;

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
            this.drawn = "";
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
            this.drawn = "";
         }
         if(this.listening !== this.stage)
         {
            if(this.listening)
            {
               this.listening.removeEventListener(MouseEvent.MOUSE_MOVE,this.moved);
            }
            this.listening = this.stage;
            this.listening.addEventListener(MouseEvent.MOUSE_MOVE,this.moved);
            this.tracking = false;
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
            this.state = null;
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
         var mx:int = Math.round(this.mouseDX);
         var my:int = Math.round(this.mouseDY);
         this.mouseDX = this.mouseDX - mx;
         this.mouseDY = this.mouseDY - my;
         var flags:int = (shown ? 1 : 0) | (this.canvas.visible ? 2 : 0);
         var url:String = this.BRIDGE + "_" + this.sequence + "_" + flags + "_" + (shown ? this.parts() : 0) + "_" + scale + "_" + angle + "_" + mx + "_" + my + ".txt";
         this.sequence = (this.sequence + 1) % 100000;
         this.loading = true;
         this.started = now;
         this.due = now + 30;
         this.loader.load(new URLRequest(url));
      }

      private function received(event:Event) : void
      {
         this.loading = false;
         try
         {
            var data:URLVariables = new URLVariables(String(this.loader.data).replace(/\s+$/,""));
            this.state = String(data.v) == "1" ? data : null;
         }
         catch(error:Error)
         {
            this.state = null;
         }
      }

      private function failed(event:Event) : void
      {
         this.loading = false;
         this.state = null;
      }

      private function moved(event:MouseEvent) : void
      {
         if(this.tracking)
         {
            this.mouseDX = Math.max(-2000,Math.min(2000,this.mouseDX + event.stageX - this.lastX));
            this.mouseDY = Math.max(-2000,Math.min(2000,this.mouseDY + event.stageY - this.lastY));
         }
         this.lastX = event.stageX;
         this.lastY = event.stageY;
         this.tracking = true;
      }

      private function removed(event:Event) : void
      {
         this.restore();
         if(this.listening)
         {
            this.listening.removeEventListener(MouseEvent.MOUSE_MOVE,this.moved);
            this.listening = null;
         }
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
         this.drawn = "";
      }

      private function restore() : void
      {
         if(this.hiding && this.widget)
         {
            this.widget.alpha = 1;
         }
         this.hiding = false;
         if(this.canvas)
         {
            this.canvas.visible = false;
         }
      }

      private function align(count:int, caps:int) : void
      {
         var columns:int = Math.ceil((count + ((caps & 1) != 0 ? 1 : 0)) / 2);
         var right:Number = this.FIRST_X + (columns - 1) * this.COLUMN_SPACING;
         var m:Matrix = this.widget.transform.matrix.clone();
         var ox:Number = this.ANCHOR_X - right / this.UNIT;
         var oy:Number = this.ANCHOR_Y - this.RAIL_Y / this.UNIT;
         m.tx = m.tx + (m.a * ox + m.c * oy);
         m.ty = m.ty + (m.b * ox + m.d * oy);
         m.a = m.a / this.UNIT;
         m.b = m.b / this.UNIT;
         m.c = m.c / this.UNIT;
         m.d = m.d / this.UNIT;
         this.canvas.transform.matrix = m;
      }

      private function show(count:int, caps:int, elapsed:Number) : void
      {
         this.widget.alpha = 0;
         this.hiding = true;
         var mode:int = int(this.state.mode);
         var gear:int = int(this.state.gear);
         var signature:String = count + ":" + caps + ":" + mode + ":" + gear;
         if(signature != this.drawn)
         {
            this.draw(count,caps,mode,gear);
            this.drawn = signature;
         }
         this.canvas.visible = true;
         var tx:Number = Number(this.state.cx);
         var ty:Number = Number(this.state.cy);
         if(String(this.state.lever) == "1")
         {
            if(!this.cursor.visible)
            {
               this.cursorX = tx;
               this.cursorY = ty;
            }
            var k:Number = Math.min(1,elapsed * 30);
            this.cursorX = this.cursorX + (tx - this.cursorX) * k;
            this.cursorY = this.cursorY + (ty - this.cursorY) * k;
            this.cursor.visible = true;
         }
         else
         {
            this.cursor.visible = false;
         }
         this.cursor.x = this.cursorX - (this.cursorBounds.x + this.cursorBounds.width / 2) * this.UNIT;
         this.cursor.y = this.cursorY - (this.cursorBounds.y + this.cursorBounds.height / 2) * this.UNIT;
      }

      private function symbol(name:String, frame:int = 1) : MovieClip
      {
         var type:Class = getDefinitionByName(name) as Class;
         var clip:MovieClip = new type() as MovieClip;
         clip.stopAnim = function():void
         {
            clip.stop();
         };
         clip.gotoAndStop(Math.max(1,Math.min(frame,clip.totalFrames)));
         clip.mouseEnabled = false;
         clip.mouseChildren = false;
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
         var dx:Number = x2 - x1;
         var dy:Number = y2 - y1;
         var length:Number = Math.sqrt(dx * dx + dy * dy);
         if(length > r1 + r2)
         {
            this.line(x1 + dx * r1 / length,y1 + dy * r1 / length,x2 - dx * r2 / length,y2 - dy * r2 / length);
         }
      }

      private function radius(selectedMode:int, selectedGear:int, mode:int, gear:int) : Number
      {
         return selectedMode == mode && (mode != 1 || selectedGear == gear) ? 35 : 28;
      }

      private function node(text:String, x:Number, y:Number, selected:Boolean, mode:int, small:Boolean = false) : void
      {
         var name:String = small ? "hud_lib_fla.hud_transmission_end_77" : (mode == 0 ? "hud_lib_fla.hud_transmission_pass_n_old_82" : (mode == 2 ? "hud_lib_fla.hud_transmission_pass_r_83" : (mode == 3 ? "hud_lib_fla.hud_transmission_pass_h_85" : "hud_lib_fla.hud_transmission_pass_a_80")));
         var clip:MovieClip = this.symbol(name,selected ? 20 : 1);
         clip.scaleX = this.UNIT;
         clip.scaleY = this.UNIT;
         clip.x = x - (small ? 5 : 10) * this.UNIT;
         clip.y = y - (small ? 5 : 10) * this.UNIT;
         if((mode == 1 || mode == 4) && clip.numChildren > 1)
         {
            clip.getChildAt(1).visible = false;
         }
         this.canvas.addChild(clip);
         if(mode == 1 || mode == 4 || small)
         {
            var field:TextField = this.label(text,small ? 12 : 10);
            field.x = small ? x + 28 : x - field.width / 2;
            field.y = y - field.height / 2;
            this.canvas.addChild(field);
         }
      }

      private function draw(count:int, caps:int, mode:int, gear:int) : void
      {
         while(this.canvas.numChildren)
         {
            this.canvas.removeChildAt(0);
         }
         var columns:int = Math.ceil((count + ((caps & 1) != 0 ? 1 : 0)) / 2);
         var right:Number = this.FIRST_X + (columns - 1) * this.COLUMN_SPACING;
         var center:Number = this.FIRST_X + int((columns - 1) / 2) * this.COLUMN_SPACING;
         var neutral:Number = this.radius(mode,gear,0,0);
         var left:Number = (caps & 28) != 0 ? this.LOW_X : this.FIRST_X;
         if(center - neutral > left)
         {
            this.line(left,this.RAIL_Y,center - neutral,this.RAIL_Y);
         }
         if(right > center + neutral)
         {
            this.line(center + neutral,this.RAIL_Y,right,this.RAIL_Y);
         }
         var n:int = 1;
         while(n <= count)
         {
            var x:Number = this.FIRST_X + int((n - 1) / 2) * this.COLUMN_SPACING;
            var y:Number = (n - 1) % 2 ? this.LOWER_Y : this.UPPER_Y;
            this.join(x,this.RAIL_Y,x == center ? neutral : 0,x,y,this.radius(mode,gear,1,n));
            this.node(String(n),x,y,mode == 1 && gear == n,1);
            n++;
         }
         this.node("N",center,this.RAIL_Y,mode == 0,0);
         if((caps & 1) != 0)
         {
            var rx:Number = this.FIRST_X + int(count / 2) * this.COLUMN_SPACING;
            this.join(rx,this.RAIL_Y,rx == center ? neutral : 0,rx,this.LOWER_Y,this.radius(mode,gear,2,0));
            this.node("R",rx,this.LOWER_Y,mode == 2,2);
         }
         if((caps & 2) != 0)
         {
            this.join(this.FIRST_X,this.UPPER_Y,this.radius(mode,gear,1,1),this.HIGH_X,this.HIGH_BEND_Y,0);
            this.join(this.HIGH_X,this.HIGH_BEND_Y,0,this.HIGH_X,this.HIGH_Y,this.radius(mode,gear,3,0));
            this.node("H",this.HIGH_X,this.HIGH_Y,mode == 3,3);
         }
         var low:Number = (caps & 4) != 0 ? this.radius(mode,gear,4,0) : 0;
         if((caps & 12) != 0)
         {
            this.join(this.LOW_X,this.LOW_Y,low,this.LOW_X,this.RAIL_Y,0);
         }
         if((caps & 4) != 0)
         {
            this.node("L",this.LOW_X,this.LOW_Y,mode == 4,4);
         }
         if((caps & 8) != 0)
         {
            this.join(this.LOW_X,this.LOW_PLUS_Y,14,this.LOW_X,this.LOW_Y,low);
            this.node("+",this.LOW_X,this.LOW_PLUS_Y,mode == 5,5,true);
         }
         if((caps & 16) != 0)
         {
            this.join(this.LOW_X,this.RAIL_Y,0,this.LOW_X,this.LOW_MINUS_Y,14);
            this.node("-",this.LOW_X,this.LOW_MINUS_Y,mode == 6,6,true);
         }
         var status:String = "MANUAL " + (mode == 1 ? gear + "/" + count : (mode == 2 ? "R" : (mode == 3 ? "H" : (mode == 4 ? "L" : (mode == 5 ? "L+" : (mode == 6 ? "L-" : "N"))))));
         var footer:MovieClip = this.symbol("hud_lib_fla.hud_transmission_status_91");
         var field:TextField = footer.text.textField as TextField;
         field.wordWrap = false;
         field.multiline = false;
         field.autoSize = TextFieldAutoSize.LEFT;
         field.text = status;
         footer.scaleX = this.UNIT;
         footer.scaleY = this.UNIT;
         footer.x = center + this.COLUMN_SPACING / 2 - (field.x + field.width / 2) * this.UNIT;
         footer.y = this.FOOTER_Y;
         this.canvas.addChild(footer);
         this.cursor = this.symbol("hud_lib_fla.hud_transmission_runner_height_96",20);
         this.cursorBounds = this.cursor.getBounds(this.cursor);
         this.cursor.scaleX = this.UNIT;
         this.cursor.scaleY = this.UNIT;
         this.cursor.visible = false;
         this.canvas.addChild(this.cursor);
      }
   }
}
