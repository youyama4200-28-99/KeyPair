/* Only these two per-device DWORDs are allowed. Unknown pairs stay read-only. */
enum { AUTO, JIS, US, BAD };
static const WCHAR *const valueNames[2]={L"KeyboardTypeOverride", L"KeyboardSubtypeOverride"};
static const DWORD values[3][2]={{0,0},{7,2},{4,0}};
static const WCHAR *const modes[]={L"自動",L"JIS",L"US"};

static BOOL automatic(void){
    static const WCHAR *const names[]={L"LayerDriver JPN",L"OverrideKeyboardType",L"OverrideKeyboardSubtype",L"OverrideKeyboardIdentifier"};
    HKEY key;
    unsigned i;
    if(RegOpenKeyExW(HKEY_LOCAL_MACHINE,L"SYSTEM\\CurrentControlSet\\Services\\i8042prt\\Parameters",0,KEY_QUERY_VALUE,&key))return FALSE;
    for(i=0;i<COUNT(names);i++)
        if(RegQueryValueExW(key,names[i],NULL,NULL,NULL,NULL)!=ERROR_FILE_NOT_FOUND)break;
    RegCloseKey(key);
    return i==COUNT(names);
}

static unsigned readMode(HKEY key){
    unsigned i,missing=0;
    DWORD pair[2];
    for(i=0;i<2;i++){
        DWORD size=sizeof(DWORD),type;
        LONG err=RegQueryValueExW(key,valueNames[i],NULL,&type,(BYTE*)&pair[i],&size);
        if(err==ERROR_FILE_NOT_FOUND)missing++;
        else if(err || type!=REG_DWORD || size!=sizeof(DWORD))return BAD;
    }
    if(missing)return missing==2?AUTO:BAD;
    for(i=JIS;i<=US;i++)if(pair[0]==values[i][0] && pair[1]==values[i][1])return i;
    return BAD;
}

static unsigned currentMode(const WCHAR *path){
    HKEY key;
    unsigned mode=BAD;
    if(!RegOpenKeyExW(HKEY_LOCAL_MACHINE,path,0,KEY_QUERY_VALUE,&key)){
        mode=readMode(key);
        RegCloseKey(key);
    }
    return mode;
}

/* The operating system discards uncommitted changes when the last handle closes.
   A missing transaction service is a hard stop, never a two-step fallback. */
static BOOL changeMode(const WCHAR *path,unsigned before,unsigned after){
    HANDLE tx;
    HKEY key;
    BOOL ok=FALSE;
    if(before>=BAD || after>=BAD || before==after)return FALSE;
    tx=CreateTransaction(NULL,NULL,0,0,0,0,NULL);
    if(tx==INVALID_HANDLE_VALUE)return FALSE;
    if(!RegOpenKeyTransactedW(HKEY_LOCAL_MACHINE,path,0,KEY_QUERY_VALUE|KEY_SET_VALUE,&key,tx,NULL)){
        if(readMode(key)==before){
            unsigned i;
            for(i=0;i<2;i++){
                LONG err=after==AUTO ? RegDeleteValueW(key,valueNames[i]) :
                    RegSetValueExW(key,valueNames[i],0,REG_DWORD,(const BYTE*)&values[after][i],sizeof(DWORD));
                if(err)break;
            }
            ok=(i==2 && readMode(key)==after);
        }
        RegCloseKey(key);
        if(ok)ok=CommitTransaction(tx);
    }
    CloseHandle(tx);
    return ok;
}
