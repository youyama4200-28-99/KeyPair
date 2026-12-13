/* One reversible change per instance and Windows user. Compatible with v1.0.0. */
static const char *const codes[]={"Default\r\n","Jis\r\n","Us\r\n"};
static WCHAR dir[MAX_PATH],file[MAX_PATH],pending[MAX_PATH];

static BOOL historyPath(const WCHAR *token){
    return SUCCEEDED(SHGetFolderPathW(NULL,CSIDL_LOCAL_APPDATA,NULL,SHGFP_TYPE_CURRENT,dir)) &&
        JOIN(dir,dir,L"\\KeyPairLayout") && JOIN(file,dir,L"\\",token,L".txt");
}
static DWORD record(char *text,const WCHAR *token,unsigned before,unsigned after){
    DWORD i;
    for(i=0;i<64;i++)text[i]=(char)token[i];
    const char *lines[]={"\r\n",codes[before],codes[after]};
    for(unsigned j=0;j<3;j++){
        const char *p=lines[j];
        while(*p)text[i++]=*p++;
    }
    return i;
}
static unsigned previousMode(const WCHAR *token,unsigned current){
    static char text[96],check[96];
    DWORD n,i;
    if(current>=BAD || !historyPath(token))return BAD;
    HANDLE f=CreateFileW(file,GENERIC_READ,FILE_SHARE_READ,NULL,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,NULL);
    if(f==INVALID_HANDLE_VALUE)return BAD;
    BOOL ok=ReadFile(f,text,sizeof(text),&n,NULL);
    CloseHandle(f);
    if(ok)for(i=0;i<BAD;i++){
        if(i!=current && record(check,token,i,current)==n){
            DWORD at=0;
            while(at<n && check[at]==text[at])at++;
            if(at==n)return i;
        }
    }
    return BAD;
}
static BOOL prepare(const WCHAR *token,unsigned before,unsigned after){
    static char text[96];
    DWORD size=record(text,token,before,after),n;
    if(!historyPath(token))return FALSE;
    if(!CreateDirectoryW(dir,NULL) && GetLastError()!=ERROR_ALREADY_EXISTS)return FALSE;
    if(!GetTempFileNameW(dir,L"KPM",0,pending))return FALSE;
    HANDLE f=CreateFileW(pending,GENERIC_WRITE,0,NULL,TRUNCATE_EXISTING,FILE_ATTRIBUTE_NORMAL,NULL);
    BOOL ok=FALSE;
    if(f!=INVALID_HANDLE_VALUE){
        ok=WriteFile(f,text,size,&n,NULL) && n==size && FlushFileBuffers(f);
        CloseHandle(f);
    }
    if(!ok)DeleteFileW(pending);
    return ok;
}
static BOOL finish(BOOL applied){
    if(!applied)return DeleteFileW(pending);
    return MoveFileExW(pending,file,MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH);
}
