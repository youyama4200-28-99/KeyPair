using System;
using System.Text;
using System.Security.Cryptography;
using System.IO;
using Microsoft.Win32;

namespace KeyPair {
internal enum Mode { Default, Jis, Us, Other }
internal interface IValues {
    int? Get(string name);
    void Set(string name,int? val);
}
internal sealed class Values : IValues,IDisposable {
    readonly RegistryKey k;
    internal Values(Device d,bool write) {
        if(!Devices.ValidId(d.Id))throw new InvalidOperationException("対象を識別できません。");
        k=Registry.LocalMachine.OpenSubKey(Devices.Root+d.Id+@"\Device Parameters",write);
        if(k==null)throw new InvalidOperationException("この機器には設定可能な Device Parameters がありません。");
    }
    public int? Get(string name){
        object val=k.GetValue(name,null,RegistryValueOptions.DoNotExpandEnvironmentNames);
        if(val==null) {
            if(Array.Exists(k.GetValueNames(),v=>v.Equals(name,StringComparison.OrdinalIgnoreCase)))throw new InvalidDataException("未対応の値があるため変更できません。");
            return null;
        }
        if(k.GetValueKind(name)!=RegistryValueKind.DWord)throw new InvalidDataException("既存の設定が DWORD 以外のため変更できません。");
        return (int)val;
    }
    public void Set(string name,int? val) {
        if(val.HasValue)k.SetValue(name,val.Value,RegistryValueKind.DWord);
        else k.DeleteValue(name,false);
    }
    public void Dispose(){k.Dispose();}
}
internal static class Layout {
    internal const string Type="KeyboardTypeOverride", Sub="KeyboardSubtypeOverride";
    public static string Label(Mode mode){
        switch(mode){
            case Mode.Default:return "個別指定なし";
            case Mode.Jis:return "日本語（JIS）";
            case Mode.Us:return "英語（US）";
            default:return "未対応の設定";
        }
    }
    internal static bool Known(Mode m){return m==Mode.Default||m==Mode.Jis||m==Mode.Us;}
    internal static Mode Read(IValues v) {
        int? a=v.Get(Type),b=v.Get(Sub);
        if(a==null&&b==null)return Mode.Default;
        if(a==7&&b==2)return Mode.Jis;
        if(a==4&&b==0)return Mode.Us;
        return Mode.Other;
    }
    public static Mode Current(Device d){using(var v=new Values(d,false))return Read(v);}
    static int?[] Pair(Mode m){
        if(m==Mode.Default)return new int?[]{null,null};
        if(m==Mode.Jis)return new int?[]{7,2};
        if(m==Mode.Us)return new int?[]{4,0};
        throw new InvalidOperationException("未対応の設定です。");
    }
    internal static void SetChecked(IValues v,Mode before,Mode after) {
        if(!Known(before)||!Known(after)||before==after ||Read(v)!=before)
            throw new InvalidOperationException("設定が変化したか、変更できない値です。再選択してください。");
        int?[] old=Pair(before), next=Pair(after);
        string[] names={Type,Sub};int count=0;
        try {
            for(int i=0;i<2;i++){
                if(v.Get(names[i])!=old[i])throw new InvalidOperationException("設定が同時に変更されました。");
                v.Set(names[i],next[i]);count++;
            }
            if(Read(v)!=after)throw new IOException("書き込んだ値を確認できません。");
        }catch(Exception ex){
            try {
                for(int i=count-1;i>=0;i--) if(v.Get(names[i])==next[i])v.Set(names[i],old[i]);
                if(Read(v)!=before)throw new IOException();
            }catch{throw new IOException("元の状態に戻せたか確認できません。変更前は「"+Label(before)+"」です。2つの値を確認してください。",ex);}
            throw new IOException("設定を変更できませんでした。元の値を確認済みです。\n"+ex.Message,ex);
        }
    }
    public static string Token(string id){
        using(var hash=SHA256.Create())return BitConverter.ToString(hash.ComputeHash(Encoding.UTF8.GetBytes(id.ToUpperInvariant()))).Replace("-","");
    }
    internal static Mode Parse(string s) {
        return s=="Jis"?Mode.Jis:s=="Us"?Mode.Us:s=="Default"?Mode.Default:Mode.Other;
    }
}
internal sealed class History {
    readonly string dir;
    public History(string folder){dir=folder;}
    public static History Local(){return new History(Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),"KeyPairLayout"));}
    string FileName(string id){return Path.Combine(dir,Layout.Token(id)+".txt");}
    public Mode Previous(string id,Mode current) {
        string data=FileName(id);
        if(!File.Exists(data))return Mode.Other;
        var a=File.ReadAllLines(data);
        if(a.Length!=3 || a[0]!=Layout.Token(id)||Layout.Parse(a[2])!=current||!Layout.Known(current))return Mode.Other;
        Mode before=Layout.Parse(a[1]);
        return before==current?Mode.Other:before;
    }
    public string Prepare(string id,Mode before,Mode after) {
        Directory.CreateDirectory(dir);
        string f=Path.Combine(dir,Guid.NewGuid().ToString("N")+".pending");
        using(var s=new FileStream(f,FileMode.CreateNew,FileAccess.Write,FileShare.None))
        using(var w=new StreamWriter(s)){w.WriteLine(Layout.Token(id));w.WriteLine(before);w.WriteLine(after);w.Flush();s.Flush(true);}
        return f;
    }
    public void Commit(string id,string path) {
        string dest=FileName(id);
        if(File.Exists(dest))File.Replace(path,dest,null);else File.Move(path,dest);
    }
}
}
