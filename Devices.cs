using System;
using System.Collections.Generic;
using System.Text;
using System.Runtime.InteropServices;
using Microsoft.Win32;

namespace KeyPair {
internal sealed class Device {
    public string Id, Name, Location;
    public IntPtr Handle;
    public bool Same(string id) {return string.Equals(Id,id,StringComparison.OrdinalIgnoreCase);}
    public string ShortName {get {return Name+"  ·  "+Location;}}
}
internal static class Devices {
    [StructLayout(LayoutKind.Sequential)] struct Entry { public IntPtr Handle; public uint Type; }
    [StructLayout(LayoutKind.Sequential)] struct Filter { public ushort Page,Usage; public uint Flags; public IntPtr Target; }
    [StructLayout(LayoutKind.Sequential)] struct Header {public uint Type,Size; public IntPtr Handle,Param;}
    [StructLayout(LayoutKind.Sequential)] struct Key {public Guid Set; public uint Id;
        public Key(string set,uint id){Set=new Guid(set);Id=id;}}
    [DllImport("user32.dll",SetLastError=true)] static extern uint GetRawInputDeviceList([Out] Entry[] entries,ref uint count,uint size);
    [DllImport("user32.dll",CharSet=CharSet.Unicode)] static extern uint GetRawInputDeviceInfo(IntPtr handle,uint command,StringBuilder buffer,ref uint length);
    [DllImport("user32.dll")] static extern bool RegisterRawInputDevices(Filter[] devices,uint count,uint size);
    [DllImport("user32.dll")] static extern uint GetRawInputData(IntPtr raw,uint command,out Header header,ref uint size,uint headerSize);
    [DllImport("cfgmgr32.dll",CharSet=CharSet.Unicode)] static extern uint CM_Get_Device_Interface_PropertyW(string path,ref Key key,out uint kind,[Out] byte[] data,ref uint size,uint flags);
    [DllImport("cfgmgr32.dll",CharSet=CharSet.Unicode)] static extern uint CM_Locate_DevNodeW(out uint dn,string id,uint flags);
    [DllImport("cfgmgr32.dll")] static extern uint CM_Get_Parent(out uint parent,uint dn,uint flags);
    [DllImport("cfgmgr32.dll",CharSet=CharSet.Unicode)] static extern uint CM_Get_DevNode_PropertyW(uint dn,ref Key key,out uint type,[Out] byte[] data,ref uint size,uint flags);
    [DllImport("cfgmgr32.dll",CharSet=CharSet.Unicode)] static extern uint CM_Get_Device_IDW(uint dn,StringBuilder id,uint size,uint flags);
    const string BaseProps="a45c254e-df1c-4efd-8020-67d146a850e0";
    const string BusProps="540b947e-8b40-45bc-a8a2-6a0b894cbda2";
    public const string Root=@"SYSTEM\CurrentControlSet\Enum\";
    public static bool Listen(IntPtr hwnd,bool start) {
        var f=new Filter{Page=1,Usage=6,Flags=start?0u:1u,Target=start?hwnd:IntPtr.Zero};
        return RegisterRawInputDevices(new[]{f},1,(uint)Marshal.SizeOf(typeof(Filter)));
    }
    // RID_HEADER only. No scan codes or key values, no background sink.
    public static IntPtr Source(IntPtr message) {
        Header h;
        uint n=(uint)Marshal.SizeOf(typeof(Header)),size=n;
        return GetRawInputData(message,0x10000005,out h,ref size,n)==n && h.Type==1 ? h.Handle : IntPtr.Zero;
    }
    static string Decode(byte[] b,uint size,uint type) {
        return type==18 && size>1 && size<=b.Length ? Encoding.Unicode.GetString(b,0,(int)size).TrimEnd('\0').Trim() : "";
    }
    static string Property(uint dn,string set,uint prop) {
        var key=new Key(set,prop); uint kind,bytes=4096; var b=new byte[bytes];
        return CM_Get_DevNode_PropertyW(dn,ref key,out kind,b,ref bytes,0)==0?Decode(b,bytes,kind):"";
    }
    static string NodeId(uint dn) {
        var b=new StringBuilder(512);
        return CM_Get_Device_IDW(dn,b,512,0)==0?b.ToString():"";
    }
    static string InterfaceNode(string path) {
        var key=new Key("78c34fc8-104a-4aca-9eA4-524d52996e57",256);
        uint type,bytes=4096;var data=new byte[bytes];
        return CM_Get_Device_Interface_PropertyW(path,ref key,out type,data,ref bytes,0)==0?Decode(data,bytes,type):"";
    }
    public static bool ValidId(string id) {
        if(string.IsNullOrEmpty(id)||id.Length>256||!id.StartsWith(@"HID\",StringComparison.OrdinalIgnoreCase))return false;
        string[] p=id.Split('\\');
        if(p.Length!=3 || p[1].Length==0 || p[2].Length==0)return false;
        foreach(char c in id) if(c<33 || c>126 || c=='/' || c=='"' || c=='#')return false;
        return true;
    }
    static Device Resolve(IntPtr handle) {
        uint n=1024;var b=new StringBuilder((int)n);
        if(GetRawInputDeviceInfo(handle,0x20000007,b,ref n)==uint.MaxValue)return null;
        string path=b.ToString();
        string id=InterfaceNode(path);
        uint dn;
        if(!ValidId(id)||CM_Locate_DevNodeW(out dn,id,0)!=0||!string.Equals(id,NodeId(dn),StringComparison.OrdinalIgnoreCase))return null;
        using(var k=Registry.LocalMachine.OpenSubKey(Root+id)) {
            if(k==null||!string.Equals(k.GetValue("Service") as string,"kbdhid",StringComparison.OrdinalIgnoreCase)||
                !string.Equals(k.GetValue("ClassGUID") as string,"{4d36e96b-e325-11ce-bfc1-08002be10318}",StringComparison.OrdinalIgnoreCase))return null;
        }
        string name="",loc="",friendly=Property(dn,BaseProps,14);
        for(int i=0;i<6;i++){
            string node=NodeId(dn);
            if(i>0 && !(node.StartsWith(@"USB\VID_",StringComparison.OrdinalIgnoreCase)||node.StartsWith("BTH",StringComparison.OrdinalIgnoreCase)||node.StartsWith(@"HID\",StringComparison.OrdinalIgnoreCase)))break;
            string desc=Property(dn,BusProps,4);
            if(desc!="")name=desc;
            string label=Property(dn,BaseProps,14);
            if(label!="" && friendly=="")friendly=label;
            string location=Property(dn,BaseProps,15);
            if(location!="")loc=location;
            if(node.StartsWith(@"USB\VID_",StringComparison.OrdinalIgnoreCase)&&node.IndexOf("&MI_",StringComparison.OrdinalIgnoreCase)<0)break;
            uint parent;if(CM_Get_Parent(out parent,dn,0)!=0)break; dn=parent;
        }
        if(name=="")name=friendly!=""?friendly:"HID キーボード";
        if(loc=="")loc="HID";
        return new Device{Id=id,Name=name.Replace('\r',' ').Replace('\n',' '),Location=loc,Handle=handle};
    }
    public static List<Device> Connected(){
        var list=new List<Device>();
        uint n=0,s=(uint)Marshal.SizeOf(typeof(Entry));
        if(GetRawInputDeviceList(null,ref n,s)!=0||n==0||n>4096) return list;
        var e=new Entry[n];
        uint got=GetRawInputDeviceList(e,ref n,s);
        if(got==uint.MaxValue || got>e.Length)return list;
        for(int i=0;i<got;i++)if(e[i].Type==1){
            Device d=Resolve(e[i].Handle); if(d!=null) list.Add(d);
        }
        return list;
    }
    public static Device Require(string id) {
        if(!ValidId(id))throw new InvalidOperationException("キーボードを識別できません。");
        var matched=Connected().FindAll(d=>d.Same(id));
        if(matched.Count!=1)throw new InvalidOperationException("接続が変わりました。もう一度キーボードを選んでください。");
        return matched[0];
    }
    public static bool Automatic() {
        using(var k=Registry.LocalMachine.OpenSubKey(@"SYSTEM\CurrentControlSet\Services\i8042prt\Parameters")){
            if(k==null)return false;
            foreach(string name in new[]{"LayerDriver JPN","OverrideKeyboardType","OverrideKeyboardSubtype","OverrideKeyboardIdentifier"})
                if(k.GetValue(name)!=null)return false;
            return true;
        }
    }
}
}
