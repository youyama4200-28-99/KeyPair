using System;
using System.Reflection;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Markup;
using System.Windows.Media;
using System.Windows.Media.Imaging;
using System.IO;
using System.Collections.Generic;
namespace KeyPair {
internal class Tests {
    static int count;
    static void Check(bool pass,string msg){if(!pass)throw new Exception(msg);count++;}
    static void Refuse(Action f,string name){
        bool fail=false;try{f();}catch{fail=true;}Check(fail,name);
    }
    sealed class Fake:IValues {
        public int? a,b;
        public int writes,fail;
        public Fake(Mode mode) {
            if(mode==Mode.Jis){a=7;b=2;}else if(mode==Mode.Us){a=4;b=0;}
        }
        public int? Get(string n){if(n==Layout.Type)return a;if(n==Layout.Sub)return b;throw new Exception();}
        public void Set(string n,int? v){
            if(++writes==fail)throw new IOException("fake fail");
            if(n==Layout.Type)a=v;else if(n==Layout.Sub)b=v;else throw new Exception();
        }
    }
    static void Model(){
        Mode[] options={Mode.Default,Mode.Jis,Mode.Us};
        foreach(var before in options)foreach(var after in options){
            var f=new Fake(before);
            if(before==after){Refuse(()=>Layout.SetChecked(f,before,after),"no op");Check(f.writes==0,"no writes");continue;}
            Layout.SetChecked(f,before,after);Check(Layout.Read(f)==after,"after");
            Layout.SetChecked(f,after,before);Check(Layout.Read(f)==before,"before");
            foreach(int n in new[]{1,2}){
                var g=new Fake(before){fail=n};
                Refuse(()=>Layout.SetChecked(g,before,after),"write failure");
                Check(Layout.Read(g)==before,"roll back");
            }
            Refuse(()=>Layout.SetChecked(f,after,before),"stale");
        }
        foreach(int t in new[]{0,4,7,19}){
            var f=new Fake(Mode.Default){a=t};
            Refuse(()=>Layout.SetChecked(f,Mode.Default,Mode.Jis),"partial");
            Check(f.writes==0,"preserve");
        }
        var unusual=new Fake(Mode.Default){a=7,b=0};
        Check(Layout.Read(unusual)==Mode.Other,"custom");
        Refuse(()=>Layout.SetChecked(unusual,Mode.Other,Mode.Us),"custom refuse");
        Check(!Devices.ValidId(@"ROOT\Keyboard\0000")&&!Devices.ValidId(@"HID\A\B\Subkey")&&!Devices.ValidId(@"HID\\X")&&!Devices.ValidId(null),"reject");
        Check(Devices.ValidId(@"HID\VID_1234&PID_0001\8&0000"),"hid");
        Check(Layout.Parse("5")==Mode.Other,"parse");
        Check(Layout.Type=="KeyboardTypeOverride" && Layout.Sub=="KeyboardSubtypeOverride","names");
        string folder=Path.Combine(Environment.CurrentDirectory,"test-"+Path.GetRandomFileName());
        var history=new History(folder);
        var path=history.Prepare("test",Mode.Default,Mode.Jis);
        Check(history.Previous("test",Mode.Jis)==Mode.Other,"pending");
        history.Commit("test",path);
        Check(history.Previous("Test",Mode.Jis)==Mode.Default,"undo");
        Check(history.Previous("test",Mode.Us)==Mode.Other,"stale history");
        Check(history.Previous("test2",Mode.Jis)==Mode.Other,"different device");
        history.Commit("test",history.Prepare("test",Mode.Jis,Mode.Default));
        Check(history.Previous("test",Mode.Default)==Mode.Jis,"redo");
        string file=Path.Combine(folder,Layout.Token("test")+".txt");
        File.WriteAllText(file,"incorrect");
        Check(history.Previous("test",Mode.Jis)==Mode.Other,"broken history");
        File.Delete(file); Directory.Delete(folder);
    }
    static void Render(Window w,string key) {
        var el=(FrameworkElement)w.Content;
        el.Measure(new Size(750,640));el.Arrange(new Rect(0,0,750,640));el.UpdateLayout();
        var bmp=new RenderTargetBitmap(750,640,96,96,PixelFormats.Pbgra32);
        var dv=new DrawingVisual();
        using(var dc=dv.RenderOpen()) {dc.DrawRectangle(w.Background,null,new Rect(0,0,750,640));dc.DrawRectangle(new VisualBrush(el){ ViewboxUnits=BrushMappingMode.Absolute,Viewbox=new Rect(0,0,750,640),AutoLayoutContent=false },null,new Rect(0,0,750,640));}
        bmp.Render(dv);
        var enc=new PngBitmapEncoder();enc.Frames.Add(BitmapFrame.Create(bmp));
        using(var s=File.Create(key+".png"))enc.Save(s);
    }
    [STAThread] public static int Main(){
        try {
            Model();
            var app=new Application();
            Window w;
            using(var s=Assembly.GetExecutingAssembly().GetManifestResourceStream("Window.xaml"))w=(Window)XamlReader.Load(s);
            var screen=new Screen(w);
            var apply=(Button)w.FindName("Apply");
            Check(!apply.IsEnabled,"start disabled");
            Render(w,"Initial");
            var devices=Devices.Connected();
            Console.WriteLine("Connected HID keyboards: "+devices.Count+" Automatic: "+Devices.Automatic());
            int rendered=0;
            foreach(var d in devices){
                Check(Devices.Require(d.Id).Handle==d.Handle,"map");
                var current=Layout.Current(d);
                Console.WriteLine(d.ShortName+" | "+current+" | "+d.Id);
                if(!Layout.Known(current))continue;
                screen.ShowDevice(d);
                Check(!apply.IsEnabled,"no changes");
                var choice=current==Mode.Jis?Mode.Us:Mode.Jis;
                if(Devices.Automatic())Check(Program.Target(Layout.Token(d.Id),current,choice).Same(d.Id),"target");
                if(current==Mode.Jis || rendered==0)Render(w,"Selected");
                ((RadioButton)w.FindName(choice.ToString())).IsChecked=true;
                Check(apply.IsEnabled==Devices.Automatic(),"select");
                if(current==Mode.Jis || rendered==0)Render(w,"Change");
                rendered++;
            }
            Refuse(()=>Program.Target("missing",Mode.Default,Mode.Jis),"missing device");
            Console.WriteLine("PASS "+count);
            return 0;
        }catch(Exception e){Console.WriteLine(e);return 1;}
    }
}
}
