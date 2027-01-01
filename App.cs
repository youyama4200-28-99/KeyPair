using System;
using System.IO;
using System.Linq;
using System.Reflection;
using System.Diagnostics;
using System.Security.Principal;
using System.Windows;
using System.Windows.Interop;
using System.Windows.Controls;
using System.Windows.Media;
using System.Windows.Threading;
using System.Windows.Markup;
using System.ComponentModel;
using System.Threading.Tasks;

namespace KeyPair {
internal static class Program {
    internal const string Title="KeyPair  |  キーボード配列";
    [STAThread] public static int Main(string[] args){
        try {
            if(args.Length!=0)return Admin(args);
            var app=new Application();
            Window w;
            using(var stream=Assembly.GetExecutingAssembly().GetManifestResourceStream("Window.xaml"))w=(Window)XamlReader.Load(stream);
            new Screen(w);
            return app.Run(w);
        }catch(Exception e){MessageBox.Show(e.GetBaseException().Message,Title,MessageBoxButton.OK,MessageBoxImage.Error);return 3;}
    }
    internal static Device Target(string token,Mode before,Mode after){
        if(!Devices.Automatic())throw new InvalidOperationException("Windows のキーボード レイアウト設定を確認してください。");
        if(!Layout.Known(before)||!Layout.Known(after)||before==after)throw new InvalidOperationException("指定が無効です。");
        var a=Devices.Connected().Where(d=>Layout.Token(d.Id)==token).ToList();
        if(a.Count!=1 || Layout.Current(a[0])!=before)throw new InvalidOperationException("対象の接続または設定が変化しました。選び直してください。");
        return a[0];
    }
    static int Admin(string[] a){
        if(a.Length!=4||a[0]!="--apply"||!new WindowsPrincipal(WindowsIdentity.GetCurrent()).IsInRole(WindowsBuiltInRole.Administrator))return 4;
        Mode before=Layout.Parse(a[2]), after=Layout.Parse(a[3]);
        var d=Target(a[1],before,after);
        string change=after==Mode.Default?"2つの個別指定を削除します。":"配列の個別指定を保存します。";
        if(MessageBox.Show(d.Name+"\n"+d.Id+"\n\n"+Layout.Label(before)+"  →  "+Layout.Label(after)+"\n\n"+change+"\nこのキーボードだけに適用しますか？",
            Title,MessageBoxButton.YesNo,MessageBoxImage.Question,MessageBoxResult.No)!=MessageBoxResult.Yes)return 2;
        d=Target(a[1],before,after);
        using(var v=new Values(d,true))Layout.SetChecked(v,before,after);
        return 0;
    }
}
internal sealed class Screen {
    readonly Window w;
    readonly DispatcherTimer timer=new DispatcherTimer();
    readonly History history=History.Local();
    Device selected;
    Mode current=Mode.Other,previous=Mode.Other;
    bool listening,busy,automatic,currentRead;
    DateTime until;
    IntPtr hwnd;
    HwndSource source;
    T C<T>(string id) where T:FrameworkElement {return (T)w.FindName(id);}
    Button B(string id){return C<Button>(id);}
    TextBlock T(string id){return C<TextBlock>(id);}
    RadioButton R(Mode m){return C<RadioButton>(m.ToString());}
    bool Sharing {get{return C<Grid>("ShareStatus").Visibility==Visibility.Visible;}}
    static readonly Mode[] Options={Mode.Jis,Mode.Us,Mode.Default};
    public Screen(Window window) {
        w=window;
        w.MaxHeight=SystemParameters.WorkArea.Height;
        w.MaxWidth=SystemParameters.WorkArea.Width;
        w.SourceInitialized+=delegate{
            hwnd=new WindowInteropHelper(w).Handle;
            source=HwndSource.FromHwnd(hwnd);
            source.AddHook(Hook);
        };
        w.Deactivated+=delegate{if(listening)Stop();};
        w.Closing+=delegate(object sender,CancelEventArgs e){if(busy)e.Cancel=true;else Stop();};
        timer.Interval=TimeSpan.FromMilliseconds(250);
        timer.Tick+=delegate{
            double secs=(until-DateTime.UtcNow).TotalSeconds;
            if(secs<=0){Stop();T("Tip").Text="時間切れです。もう一度「キーを押して選択」を押してください。";}
            else T("Countdown").Text="入力待ち   ·   残り "+Math.Ceiling(secs)+" 秒";
        };
        B("Pick").Click+=delegate{Begin();};
        B("Cancel").Click+=delegate{Stop();};
        foreach(Mode mode in Options) R(mode).Checked+=delegate{Update();};
        B("Apply").Click+=delegate{Apply(Choice());};
        B("Undo").Click+=delegate{Apply(previous);};
        B("ShareStatusButton").Click+=delegate{OpenShareStatus();};
        B("CloseShareStatusButton").Click+=delegate{CloseShareStatus();};
        Status();
    }
    void Status(){
        automatic=Devices.Automatic();
        T("Status").Text=automatic?"接続機器ごとの配列が有効":"Windows の設定を確認";
        C<Border>("StatusBox").Background=new SolidColorBrush(automatic?Color.FromRgb(223,238,234):Color.FromRgb(255,232,187));
        if(!automatic)T("Tip").Text="「設定」→「時刻と言語」→「言語と地域」→「日本語」の言語のオプションで、接続済みキーボードのレイアウトを選び、再起動してください。";
    }
    Mode Choice(){foreach(Mode m in Options)if(R(m).IsChecked==true)return m;return Mode.Other;}
    void Update(){
        Mode choice=Choice();
        bool ok=selected!=null && automatic && Layout.Known(current) && !busy;
        C<FrameworkElement>("Modes").IsEnabled=ok;
        B("Apply").IsEnabled=ok && Layout.Known(choice) && choice!=current;
        B("Undo").IsEnabled=ok && Layout.Known(previous);
        ((ToolTip)B("Undo").ToolTip).Content=Layout.Known(previous)?"戻す先  "+Layout.Label(previous):"このアプリでの前回の変更はありません。";
        B("ShareStatusButton").IsEnabled=!busy;
        if(selected!=null && Layout.Known(current)) T("Note").Text=choice==current?
            "現在の個別設定が選択されています。変更したい配列を選んでください。":
            "変更内容　"+Layout.Label(current)+"   →   "+Layout.Label(choice)+"　　対象はこの入力元だけです。";
    }
    void SetMainTooltipsVisible(bool visible){
        foreach(var owner in new FrameworkElement[]{T("Name"),B("Undo")}) {
            var tip=owner.ToolTip as ToolTip;
            if(tip==null)continue;
            tip.Visibility=visible?Visibility.Visible:Visibility.Collapsed;
            if(!visible)tip.IsOpen=false;
        }
    }
    void OpenShareStatus(){
        if(listening||busy||Sharing)return;
        var text=C<TextBox>("ShareStatusText");
        text.Text=ShareStatus.Format(automatic,selected!=null,currentRead,current,Choice(),B("Undo").IsEnabled);
        SetMainTooltipsVisible(false);
        var main=C<ScrollViewer>("Main");
        main.Visibility=Visibility.Collapsed;
        main.IsEnabled=false;
        C<Grid>("ShareStatus").Visibility=Visibility.Visible;
        text.Focus();
    }
    void CloseShareStatus(){
        if(!Sharing)return;
        C<Grid>("ShareStatus").Visibility=Visibility.Collapsed;
        C<TextBox>("ShareStatusText").Text="";
        var main=C<ScrollViewer>("Main");
        main.IsEnabled=true;
        main.Visibility=Visibility.Visible;
        SetMainTooltipsVisible(true);
        B("ShareStatusButton").Focus();
    }
    void Begin(){
        if(busy||listening||Sharing)return;
        Clear();
        if(!Devices.Listen(hwnd,true)){Error("入力元を確認できません。アプリを開き直してください。");return;}
        listening=true; until=DateTime.UtcNow.AddSeconds(30);
        T("Countdown").Text="入力待ち   ·   残り 30 秒";
        C<ScrollViewer>("Main").Visibility=Visibility.Collapsed;
        C<Border>("Wait").Visibility=Visibility.Visible;
        w.Focus();timer.Start();
    }
    void Stop(){
        if(!listening)return;
        Devices.Listen(hwnd,false);
        timer.Stop();listening=false;
        C<Border>("Wait").Visibility=Visibility.Collapsed;
        C<ScrollViewer>("Main").Visibility=Visibility.Visible;
    }
    IntPtr Hook(IntPtr h,int msg,IntPtr wp,IntPtr lp,ref bool handled){
        if(msg==0x00FF && wp==IntPtr.Zero && listening && w.IsActive){
            var handle=Devices.Source(lp);
            Stop();
            try{
                var a=Devices.Connected().FindAll(d=>d.Handle==handle);
                if(handle==IntPtr.Zero||a.Count!=1)throw new InvalidOperationException("この入力元は対象外です。Windows が HID キーボードとして認識する機器を使用してください。");
                ShowDevice(a[0]);
            }catch(Exception e){Error(e.Message);}
        }
        return IntPtr.Zero;
    }
    void Clear(){
        selected=null;previous=current=Mode.Other;currentRead=false;
        foreach(var m in Options)R(m).IsChecked=false;
        T("Name").Text="キーボードを選んでください";T("Name").ToolTip=null;
        T("Path").Text="接続方式や USB ポートが変わったときは、もう一度選んでください。";
        T("Port").Text="";T("Current").Text="設定したいキーボードの入力元を確認します。";
        T("Note").Text="選んだ入力元だけに適用します。変更時には管理者の確認が必要です。";
        T("Tip").Text="変更後は、同じ USB ポートに挿し直して反映します。入力言語の切り替えは不要です。";
        B("Pick").Content="キーを押して選択";
        Status();Update();
    }
    internal void ShowDevice(Device d){
        Clear();selected=d;
        T("Name").Text=d.Name;T("Name").ToolTip=new ToolTip{Content=d.Name};
        T("Port").Text=d.Location;T("Path").Text=d.Id;
        B("Pick").Content="キーボードを選び直す";
        T("Current").Text="個別設定を確認できません";
        current=Layout.Current(d);
        currentRead=true;
        T("Current").Text="個別設定　"+Layout.Label(current);
        if(!Layout.Known(current)){T("Note").Text="既存の値が未対応の組み合わせです。上書きせずに停止しました。";Update();return;}
        R(current).IsChecked=true;
        try{previous=history.Previous(d.Id,current);}catch{T("Tip").Text="前回の変更記録を読み込めません。";}
        Update();
    }
    void Error(string text){MessageBox.Show(w,text,Program.Title,MessageBoxButton.OK,MessageBoxImage.Warning);}
    async void Apply(Mode after){
        if(busy||Sharing||selected==null||!automatic||!Layout.Known(after)||after==current)return;
        Mode before=current;string id=selected.Id, path=null;
        string token=Layout.Token(id);bool changed=false;
        try{
            busy=true; B("Pick").IsEnabled=false;Update();
            var d=Program.Target(token,before,after);
            if(d.Handle!=selected.Handle)throw new InvalidOperationException("入力元が再接続されました。選び直してください。");
            if(MessageBox.Show(w,d.ShortName+"\n"+d.Id+"\n\n"+Layout.Label(before)+"  →  "+Layout.Label(after)+"\n\n管理者確認に進みますか？\n適用後はキーボードの再接続が必要です。",
                Program.Title,MessageBoxButton.OKCancel,MessageBoxImage.Question,MessageBoxResult.Cancel)!=MessageBoxResult.OK)return;
            path=history.Prepare(id,before,after);
            var info=new ProcessStartInfo(Assembly.GetExecutingAssembly().Location,
                "--apply "+token+" "+before+" "+after){UseShellExecute=true,Verb="runas"};
            var p=Process.Start(info);
            int code=await Task.Run(()=>{using(p){p.WaitForExit();return p.ExitCode;}});
            if(code==2){T("Tip").Text="変更をキャンセルしました。";return;}
            if(code!=0)throw new InvalidOperationException("変更を完了できませんでした。もう一度選択して現在値を確認してください。");
            changed=true;
            history.Commit(id,path);path=null;
            ShowDevice(Devices.Require(id));
            if(current!=after)throw new IOException("設定を再確認できません。");
            T("Tip").Text="保存しました。対象のキーボードを同じ接続先につなぎ直し、メモ帳で配列を確認してください。";
        }catch(Win32Exception e){
            if(e.NativeErrorCode==1223)T("Tip").Text="管理者確認をキャンセルしました。";
            else { Clear();Error(e.Message); }
        }catch(Exception e){
            Clear();Error((changed?"書き込みは完了しました。変更前は「"+Layout.Label(before)+"」です。\n":"")+e.Message);
        }finally{
            if(!changed && path!=null)try{File.Delete(path);}catch{}
            busy=false;B("Pick").IsEnabled=true;Update();
        }
    }
}
}
