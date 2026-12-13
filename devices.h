/* Resolve a Raw Input handle through the PnP manager. No product-specific IDs. */
typedef struct {
    WCHAR id[MAX_DEVICE_ID_LEN], name[256], path[MAX_DEVICE_ID_LEN+64];
    WCHAR token[65];
    DEVINST node;
    HANDLE handle;
} Device;

static BOOL property(DEVINST dn,const DEVPROPKEY *prop,DEVPROPTYPE expected,void *buf,ULONG bytes){
    DEVPROPTYPE type;
    return CM_Get_DevNode_PropertyW(dn,prop,&type,buf,&bytes,0)==CR_SUCCESS && type==expected;
}
static BOOL resolve(HANDLE h,Device *d){
    static WCHAR iface[1024],service[64];
    static BYTE ascii[MAX_DEVICE_ID_LEN],hash[32];
    static const WCHAR hex[]=L"0123456789ABCDEF";
    GUID cls;
    UINT size=COUNT(iface);
    ULONG bytes=sizeof(d->id),status,problem;
    DEVPROPTYPE kind;
    unsigned i;
    if(!h || GetRawInputDeviceInfoW(h,RIDI_DEVICENAME,iface,&size)==(UINT)-1 ||
       CM_Get_Device_Interface_PropertyW(iface,&DEVPKEY_Device_InstanceId,&kind,(BYTE*)d->id,&bytes,0)!=CR_SUCCESS ||
       kind!=DEVPROP_TYPE_STRING || bytes<12 || bytes>sizeof(d->id) || d->id[bytes/2-1] ||
       d->id[0]!=L'H' || d->id[1]!=L'I' || d->id[2]!=L'D' || d->id[3]!=L'\\' ||
       CM_Locate_DevNodeW(&d->node,d->id,CM_LOCATE_DEVNODE_NORMAL)!=CR_SUCCESS ||
       CM_Get_DevNode_Status(&status,&problem,d->node,0)!=CR_SUCCESS || !(status&DN_STARTED) ||
       !property(d->node,&DEVPKEY_Device_ClassGuid,DEVPROP_TYPE_GUID,&cls,sizeof(cls)) ||
       !InlineIsEqualGUID(&cls,&GUID_DEVCLASS_KEYBOARD) ||
       !property(d->node,&DEVPKEY_Device_Service,DEVPROP_TYPE_STRING,service,sizeof(service)) ||
       lstrcmpiW(service,L"kbdhid"))return FALSE;
    /* KeyPair 1.x uses the uppercase PnP instance ID encoded as UTF-8 (ASCII). */
    for(i=0;d->id[i];i++){
        WCHAR c=d->id[i];
        if(c<33 || c>126)return FALSE;
        ascii[i]=(BYTE)((c>=L'a' && c<=L'z')?c-32:c);
    }
    if(BCryptHash(BCRYPT_SHA256_ALG_HANDLE,NULL,0,ascii,i,hash,sizeof(hash))!=0)return FALSE;
    for(i=0;i<64;i++)d->token[i]=hex[(i&1)?(hash[i/2]&15):(hash[i/2]>>4)];
    d->token[64]=0;
    /* The instance ID is supplied solely by Windows, never by a command line or file. */
    d->handle=h;
    return JOIN(d->path,L"SYSTEM\\CurrentControlSet\\Enum\\",d->id,L"\\Device Parameters");
}
static void describe(Device *d){
    DEVINST dn=d->node;
    static WCHAR buf[256],friendly[256],id[MAX_DEVICE_ID_LEN];
    unsigned i;
    friendly[0]=d->name[0]=0;
    for(i=0;i<6;i++){
        if(CM_Get_Device_IDW(dn,id,COUNT(id),0)!=CR_SUCCESS)break;
        BOOL usb=starts(id,L"USB\\VID_");
        if(i && !(usb||starts(id,L"BTH")||starts(id,L"HID\\")))break;
        if(property(dn,&DEVPKEY_Device_BusReportedDeviceDesc,DEVPROP_TYPE_STRING,buf,sizeof(buf)) && buf[0])
            JOIN(d->name,buf);
        if(!friendly[0] && property(dn,&DEVPKEY_Device_FriendlyName,DEVPROP_TYPE_STRING,buf,sizeof(buf)))
            JOIN(friendly,buf);
        /* A USB composite interface has &MI_xx before the instance suffix.
           Its parent is the physical product. Never walk up to the USB hub. */
        if(usb){
            const WCHAR *p=id+4;
            while(*p && *p!=L'\\' && !starts(p,L"&MI_"))p++;
            if(*p!=L'&')break;
        }
        if(CM_Get_Parent(&dn,dn,0)!=CR_SUCCESS)break;
    }
    if(!d->name[0])JOIN(d->name,friendly[0]?friendly:L"HID キーボード");
    for(i=0;d->name[i];i++){
        WCHAR c=d->name[i];
        if(c<32 || (c>=0x202a && c<=0x202e) || (c>=0x2066 && c<=0x2069))d->name[i]=L' ';
    }
}

/* Re-enumerate in the consenting process. Refuse absent or ambiguous matches. */
static BOOL match(const WCHAR *token,Device *out){
    static RAWINPUTDEVICELIST inputs[1024];
    static Device temp;
    UINT i,cap=COUNT(inputs),n=GetRawInputDeviceList(inputs,&cap,sizeof(inputs[0]));
    HANDLE found=NULL;
    if(n>COUNT(inputs))return FALSE;
    for(i=0;i<n;i++){
        if(inputs[i].dwType!=RIM_TYPEKEYBOARD || !resolve(inputs[i].hDevice,&temp) ||
            lstrcmpW(token,temp.token))continue;
        if(found)return FALSE;
        found=inputs[i].hDevice;
    }
    return found && resolve(found,out) && !lstrcmpW(token,out->token);
}
