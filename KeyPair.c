/* KeyPair Mini for Windows 11. See LICENSE for the MIT terms. */
#include <windows.h>
#include <shellapi.h>
#include <shlobj.h>
#include <cfgmgr32.h>
#include <bcrypt.h>
#include <ktmw32.h>
#include <dwmapi.h>
#include <roapi.h>
#include <winstring.h>
#include <windows.ui.viewmanagement.h>
#include <initguid.h>
#include <devpkey.h>
#include <devguid.h>
#include <stdarg.h>
#include "ui.h"
#define COUNT(a) (sizeof(a)/sizeof((a)[0]))
/* All destinations are fixed arrays. Reject overflow without leaving a
   truncated path or message. The first source may be the destination. */
static BOOL join(WCHAR *out,unsigned capacity,const WCHAR *part,...){
    va_list args;
    unsigned n=0;
    va_start(args,part);
    while(part){
        while(*part){
            if(n+1>=capacity){out[0]=0;va_end(args);return FALSE;}
            out[n++]=*part++;
        }
        part=va_arg(args,const WCHAR *);
    }
    va_end(args);
    out[n]=0;
    return TRUE;
}
#define JOIN(out,...) join((out),COUNT(out),__VA_ARGS__,(const WCHAR *)NULL)
static BOOL starts(const WCHAR *s,const WCHAR *prefix){
    while(*prefix)if(*s++!=*prefix++)return FALSE;
    return TRUE;
}
#include "settings.h"
#include "devices.h"
#include "history.h"
#include "theme.h"

static Device dev;
static HWND mainWindow;
static unsigned active=BAD,undo=BAD;
static const WCHAR globalHint[]=L"日本語の設定で「接続済みキーボード レイアウトを使用する」を選び、再起動してください。";
typedef struct {const WCHAR *text;BOOL question;} Notice;
static INT_PTR CALLBACK dialog(HWND,UINT,WPARAM,LPARAM);
static INT_PTR showNotice(HWND owner,const WCHAR *text,BOOL question){
    Notice info={text,question};
    return DialogBoxParamW(GetModuleHandleW(NULL),MAKEINTRESOURCEW(NOTICE),owner,dialog,(LPARAM)&info);
}
#ifndef TEST_BUILD
#define prompt showNotice
#endif
static void alert(HWND w,const WCHAR *text){
    prompt(w,text,FALSE);
}
static BOOL ready(Device *d,unsigned before){
    static Device check;
    return automatic() && resolve(d->handle,&check) && !lstrcmpW(d->id,check.id)
        && currentMode(check.path)==before;
}
enum { CANCELLED=1, STALE, FAILED, UNCERTAIN, SAVED=42 };

/* An elevated instance will accept only two valid modes and an exact device
   fingerprint. Its final dialog is mandatory even for a manually supplied request. */
static unsigned confirm(const WCHAR *args){
    static WCHAR text[600];
    unsigned before=args[0]-L'0', after=args[1]-L'0';
    if(before>=BAD || after>=BAD || before==after || !automatic() ||
        !match(args+2,&dev) || currentMode(dev.path)!=before)return STALE;
    describe(&dev);
    if(!JOIN(text,dev.name,L"\n",dev.id,L"\n\n",modes[before],L"  →  ",modes[after],
             L"\n\nこの入力元だけ変更しますか？"))return FAILED;
    if(prompt(NULL,text,TRUE)!=IDYES)return CANCELLED;
    if(!ready(&dev,before))return STALE;
    if(!changeMode(dev.path,before,after))return FAILED;
    return currentMode(dev.path)==after?SAVED:UNCERTAIN;
}
static unsigned request(HWND w,unsigned after){
    static SHELLEXECUTEINFOW se;
    static WCHAR self[1024],args[67];
    DWORD code=FAILED,n=GetModuleFileNameW(NULL,self,COUNT(self));
    if(n==0||n>=COUNT(self))return FAILED;
    args[0]=(WCHAR)(L'0'+active);
    args[1]=(WCHAR)(L'0'+after);
    if(!join(args+2,COUNT(args)-2,dev.token,(const WCHAR *)NULL))return FAILED;
    se.cbSize=sizeof(se);
    se.hwnd=w;
    se.fMask=SEE_MASK_NOCLOSEPROCESS | SEE_MASK_NOASYNC | SEE_MASK_FLAG_NO_UI;
    se.lpVerb=L"runas";
    se.lpFile=self;
    se.lpParameters=args;
    se.nShow=SW_SHOWNORMAL;
    if(!ShellExecuteExW(&se))return GetLastError()==ERROR_CANCELLED?CANCELLED:FAILED;
    if(!se.hProcess)return FAILED;
    ShowWindow(w,SW_HIDE);
    WaitForSingleObject(se.hProcess,INFINITE);
    GetExitCodeProcess(se.hProcess,&code);
    CloseHandle(se.hProcess);
    ShowWindow(w,SW_SHOW);
    SetForegroundWindow(w);
    return code;
}

#include "dialog.h"

#ifndef TEST_BUILD
/* /ENTRY omits CRT startup. Initialize the MSVC security cookie before any
   protected frame, keep DEP/ASLR/CFG and use only Windows system DLLs. */
void __cdecl __security_init_cookie(void);
static unsigned run(void){
    int argc=0;
    WCHAR **args=CommandLineToArgvW(GetCommandLineW(),&argc);
    if(!args)return FAILED;
    if(argc!=1){
        if(argc!=2||lstrlenW(args[1])!=66||!IsUserAnAdmin())return CANCELLED;
        return confirm(args[1]);
    }
    if(!automatic()){alert(NULL,globalHint);return STALE;}
    return (unsigned)DialogBoxParamW(GetModuleHandleW(NULL),MAKEINTRESOURCEW(MAIN),NULL,dialog,0);
}
void __cdecl Start(void){
    __security_init_cookie();
    ExitProcess(run());
}
#endif
