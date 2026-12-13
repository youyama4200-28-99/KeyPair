/* Tests run without admin rights. The registry write calls below are compiled
   against in-memory doubles. The live-device probes only request KEY_QUERY_VALUE. */
#include <windows.h>
#include <shlobj.h>
#include <ktmw32.h>
#include <stdio.h>
#include <string.h>
#include <strsafe.h>
#include <stdlib.h>
#include <math.h>
#include <shellapi.h>

static unsigned checks;
#define CHECK(test) do { checks++; if(!(test)){ fprintf(stderr,"FAIL %s:%d: %s\n",__FILE__,__LINE__,#test);exit(3); } }while(0)
typedef struct {DWORD value,kind,length;LONG err;} Item;
static Item realPair[2], txPair[2];
static int stage,changed,committed,readError,txOpened;
enum { NORMAL, NO_TX, NO_OPEN, WRITE1, WRITE2, VERIFY, NO_COMMIT };
#define MOCK_KEY ((HKEY)(ULONG_PTR)0x1209)
#define MOCK_TX ((HANDLE)(ULONG_PTR)0x1210)
#define MOCK_CURRENT ((HKEY)(ULONG_PTR)0x1211)
static const WCHAR *mockPath=L"test";
static const WCHAR *expectedId;
static int staleAtPrompt,failedReadback,elevations;
static WCHAR localRoot[MAX_PATH];
static unsigned idx(const WCHAR *name){
    if(!lstrcmpW(name,L"KeyboardTypeOverride"))return 0;
    CHECK(!lstrcmpW(name,L"KeyboardSubtypeOverride"));return 1;
}
static HRESULT dirMock(HWND owner,int key,HANDLE token,DWORD flags,WCHAR *dst){
    (void)owner;(void)token;(void)flags;
    CHECK(key==CSIDL_LOCAL_APPDATA);
    return StringCchCopyW(dst,MAX_PATH,localRoot);
}
static HANDLE beginMock(void){
    CHECK(!txOpened);
    if(stage==NO_TX)return INVALID_HANDLE_VALUE;
    txOpened=1;
    changed=0; committed=0;
    memcpy(txPair,realPair,sizeof(txPair));
    return MOCK_TX;
}
static LONG openMock(HKEY root,const WCHAR *path,DWORD options,REGSAM access,HKEY *out,HANDLE tx,void *ext){
    CHECK(root==HKEY_LOCAL_MACHINE && path && !lstrcmpW(path,mockPath) && options==0 &&
          access==(KEY_QUERY_VALUE|KEY_SET_VALUE) && tx==MOCK_TX && !ext);
    if(stage==NO_OPEN)return ERROR_ACCESS_DENIED;
    *out=MOCK_KEY;return ERROR_SUCCESS;
}
static LONG queryMock(HKEY root,const WCHAR *path,DWORD options,REGSAM access,HKEY *out){
    CHECK(root==HKEY_LOCAL_MACHINE && access==KEY_QUERY_VALUE);
    if(lstrcmpW(path,mockPath))return RegOpenKeyExW(root,path,options,access,out);
    *out=MOCK_CURRENT;
    return ERROR_SUCCESS;
}
static LONG readMock(HKEY key,const WCHAR *name,DWORD *reserved,DWORD *kind,BYTE *bytes,DWORD *cb){
    if(key!=MOCK_KEY && key!=MOCK_CURRENT)return RegQueryValueExW(key,name,reserved,kind,bytes,cb);
    Item *it=&(key==MOCK_KEY?txPair:realPair)[idx(name)];
    if(readError || (key==MOCK_KEY && changed==2 && stage==VERIFY) ||
       (key==MOCK_CURRENT && failedReadback && committed))return ERROR_ACCESS_DENIED;
    if(it->err)return it->err;
    if(*cb<it->length)return ERROR_MORE_DATA;
    *kind=it->kind;*cb=it->length;*(DWORD*)bytes=it->value;return ERROR_SUCCESS;
}
static LONG setMock(HKEY k,const WCHAR *name,DWORD reserved,DWORD kind,const BYTE *v,DWORD n){
    unsigned i=idx(name);
    CHECK(k==MOCK_KEY&&reserved==0&&kind==REG_DWORD&&n==4);
    changed++;
    if((stage==WRITE1 && changed==1)||(stage==WRITE2 && changed==2))return ERROR_ACCESS_DENIED;
    txPair[i]=(Item){*(const DWORD*)v,kind,n,0};return 0;
}
static LONG delMock(HKEY k,const WCHAR *name){
    unsigned i=idx(name);
    CHECK(k==MOCK_KEY);changed++;
    if((stage==WRITE1 && changed==1)||(stage==WRITE2 && changed==2))return ERROR_ACCESS_DENIED;
    txPair[i].err=ERROR_FILE_NOT_FOUND;return 0;
}
static BOOL commitMock(HANDLE tx){
    CHECK(txOpened && tx==MOCK_TX && changed==2);
    if(stage==NO_COMMIT)return FALSE;
    committed++;
    memcpy(realPair,txPair,sizeof(txPair));return TRUE;
}
static LONG closeKeyMock(HKEY k){return k==MOCK_KEY || k==MOCK_CURRENT?0:RegCloseKey(k);}
static BOOL closeMock(HANDLE h){
    if(h!=MOCK_TX)return CloseHandle(h);
    CHECK(txOpened);txOpened=0;return TRUE;
}
static BOOL noElevation(SHELLEXECUTEINFOW *p){
    CHECK(!lstrcmpW(p->lpVerb,L"runas") && lstrlenW(p->lpParameters)==66);
    CHECK(p->fMask&SEE_MASK_NOCLOSEPROCESS);
    elevations++;SetLastError(ERROR_CANCELLED);return FALSE;
}
static int answer=IDNO,asked,notices;
static int boxMock(HWND owner,const WCHAR *msg,BOOL question){
    if(!question){
        CHECK(msg && *msg);
        notices++;
        return IDOK;
    }
    CHECK(!owner);
    CHECK(!notices);
    CHECK(expectedId && wcsstr(msg,expectedId) && wcsstr(msg,L"→"));asked++;
    if(staleAtPrompt)realPair[0].err=ERROR_ACCESS_DENIED;
    return answer;
}
#define RegOpenKeyExW queryMock
#define RegOpenKeyTransactedW openMock
#define RegSetValueExW setMock
#define RegDeleteValueW delMock
#define RegQueryValueExW readMock
#define RegCloseKey closeKeyMock
#define CommitTransaction commitMock
#define CloseHandle closeMock
#define CreateTransaction(a,b,c,d,e,f,g) beginMock()
#define SHGetFolderPathW dirMock
#define ShellExecuteExW noElevation
#define prompt boxMock
#include "KeyPair.c"
#undef RegOpenKeyExW
#undef CreateTransaction
#undef RegOpenKeyTransactedW
#undef CloseHandle
#undef RegCloseKey
#undef prompt

/* Preview and contrast checks have no Windows settings side effects. */
static unsigned sample;
static void previewPalette(Palette *p){
    if(sample==1)standardPalette(p,FALSE,RGB(0,103,192));
    if(sample==2)standardPalette(p,TRUE,RGB(233,162,255));
    if(sample==3){
        p->window=p->button=p->pressed=p->onAccent=0;
        p->text=p->secondary=p->buttonText=0xffffff;
        p->accent=RGB(255,240,0);
        p->link=RGB(64,255,255);
        p->contrast=TRUE;p->dark=TRUE;
    }
}
static double unitLight(unsigned byte){
    double c=byte/255.0;
    return c<=0.04045?c/12.92:pow((c+0.055)/1.055,2.4);
}
static double luma(COLORREF c){
    return 0.2126*unitLight(GetRValue(c))+0.7152*unitLight(GetGValue(c))+0.0722*unitLight(GetBValue(c));
}
static double ratio(COLORREF a,COLORREF b){
    double x=luma(a)+0.05,y=luma(b)+0.05;
    return x>y?x/y:y/x;
}
static void themeTests(void){
    Palette p;
    BOOL dark=FALSE;
    COLORREF accent=0;
    winrt=SUCCEEDED(RoInitialize(RO_INIT_SINGLETHREADED));
    CHECK(winrt && systemAccent(&dark,&accent));
    readPalette(&p);
    printf("Windows theme: %s, selected #%02X%02X%02X, accent text contrast %.2f\n",
        p.contrast?"contrast":p.dark?"dark":"light",
        GetRValue(p.accent),GetGValue(p.accent),GetBValue(p.accent),ratio(p.accent,p.onAccent));
    if(!p.contrast)CHECK(dark==p.dark && ratio(p.accent,p.onAccent)>=4.5);
    RoUninitialize();winrt=FALSE;
    readPalette(&p);
    CHECK(p.contrast && p.text==GetSysColor(COLOR_WINDOWTEXT) && p.window==GetSysColor(COLOR_WINDOW));
    CHECK(p.accent==GetSysColor(COLOR_HIGHLIGHT) && p.onAccent==GetSysColor(COLOR_HIGHLIGHTTEXT));
    double lowest=100;
    unsigned palettes=0;
    for(int mode=0;mode<=1;mode++){
        standardPalette(&p,mode,mode?RGB(76,194,255):RGB(0,103,192));
        CHECK(p.accent==(mode?RGB(76,194,255):RGB(0,103,192)));
        CHECK(p.dark==mode && !p.contrast && ratio(p.window,p.text)>=4.5 && ratio(p.window,p.secondary)>=4.5);
        CHECK(ratio(p.button,p.buttonText)>=4.5 && ratio(p.pressed,p.buttonText)>=4.5);
        for(unsigned r=0;r<=255;r+=17)for(unsigned g=0;g<=255;g+=17)for(unsigned b=0;b<=255;b+=17){
            standardPalette(&p,mode,RGB(r,g,b));
            double a=ratio(p.accent,p.onAccent),link=ratio(p.window,p.link);
            if(a<lowest)lowest=a;
            if(link<lowest)lowest=link;
            palettes++;
        }
    }
    printf("Accent samples: %u, minimum contrast %.3f\n",palettes,lowest);
    CHECK(lowest>=4.5 && palettes==8192);
}

static void setPair(unsigned m){
    stage=NORMAL;changed=0;committed=0;readError=0;
    for(unsigned i=0;i<2;i++)realPair[i]=(Item){values[m][i],REG_DWORD,4,m==AUTO?ERROR_FILE_NOT_FOUND:0};
    memcpy(txPair,realPair,sizeof(txPair));
}
static void modesTest(void){
    CHECK(values[JIS][0]==7 && values[JIS][1]==2 && values[US][0]==4 && values[US][1]==0);
    for(unsigned a=0;a<3;a++){
        setPair(a);CHECK(readMode(MOCK_KEY)==a);
        CHECK(!changeMode(L"test",a,a) && !changeMode(L"test",a,BAD) && !changeMode(L"test",BAD,a));
        for(unsigned b=0;b<3;b++)if(b!=a){
            for(int fault=NORMAL;fault<=NO_COMMIT;fault++){
                setPair(a);stage=fault;
                CHECK(changeMode(L"test",a,b)==(fault==NORMAL));
                CHECK(committed==(fault==NORMAL) && !txOpened);
                stage=NORMAL;memcpy(txPair,realPair,sizeof(txPair));
                CHECK(readMode(MOCK_KEY)==(fault==NORMAL?b:a));
            }
            setPair(a);
            CHECK(!changeMode(L"test",b,a) && !changed && !committed);
        }
    }
    for(unsigned i=0;i<2;i++){
        setPair(JIS);realPair[i].kind=REG_SZ;
        CHECK(!changeMode(L"test",JIS,AUTO) && changed==0);
        setPair(JIS);realPair[i].length=2;
        CHECK(!changeMode(L"test",JIS,AUTO) && changed==0);
        setPair(JIS);realPair[i].length=8;
        CHECK(!changeMode(L"test",JIS,US) && changed==0);
        setPair(JIS);realPair[i].err=ERROR_FILE_NOT_FOUND;
        CHECK(!changeMode(L"test",AUTO,JIS) && changed==0);
        setPair(AUTO);realPair[i].err=ERROR_ACCESS_DENIED;
        CHECK(!changeMode(L"test",AUTO,US) && changed==0);
    }
    setPair(JIS);realPair[1].value=0;CHECK(!changeMode(L"test",JIS,AUTO) && changed==0);
}
static const WCHAR tokenA[]=L"0123456789ABCDEF0123456789ABCDEF0123456789ABCDEF0123456789ABCDEF";
static const WCHAR tokenB[]=L"0123456789ABCDEF0123456789ABCDEF0123456789ABCDEF0123456789ABCDE0";
static void boundaryTests(void){
    alert(NULL,L"Test");
    CHECK(notices==1 && asked==0);
    notices=0;
    WCHAR s[5];
    CHECK(JOIN(s,L"a",L"",L"bc",L"d") && !lstrcmpW(s,L"abcd"));
    CHECK(!JOIN(s,s,L"e") && !s[0]);
    CHECK(JOIN(s,L"あ") && JOIN(s,s,L"いうえ") && !lstrcmpW(s,L"あいうえ"));
    CHECK(!JOIN(s,L"abcdef") && !s[0]);
    for(UINT id=MSG_RETRY;id<=MSG_TIMEOUT;id++){
        WCHAR label[80];
        int n=LoadStringW(GetModuleHandleW(NULL),id,label,COUNT(label));
        CHECK(n>0 && n<79);
    }
    HANDLE one=(HANDLE)(ULONG_PTR)11,two=(HANDLE)(ULONG_PTR)22;
    CHECK(!keySource(one,0) && keySource(one,10)==one);
    CHECK(!keySource(one,2010));
    CHECK(!keySource(two,2150) && !keySource(one,2151));
    CHECK(!keySource(two,2200) && keySource(two,2222)==two);
    CHECK(!keySource(NULL,2300) && !keySource(NULL,2301));
    CHECK(!keySource(one,0xfffffff0) && keySource(one,0)==one);
    origin=NULL;
    CHECK(!keySource(one,1));
    origin=NULL;
}
static void historyTest(void){
    char data[96];
    CHECK(record(data,tokenA,JIS,AUTO)==80);
    CHECK(!memcmp(data+64,"\r\nJis\r\nDefault\r\n",16));
    CHECK(previousMode(tokenA,AUTO)==BAD);
    for(unsigned i=0;i<3;i++)for(unsigned j=0;j<3;j++)if(i!=j){
        CHECK(prepare(tokenA,i,j) && finish(TRUE));
        CHECK(previousMode(tokenA,j)==i && previousMode(tokenA,i)==BAD);
        CHECK(previousMode(tokenB,j)==BAD);
        CHECK(prepare(tokenA,j,i) && finish(FALSE));
        CHECK(previousMode(tokenA,j)==i);
    }
    CHECK(prepare(tokenA,AUTO,JIS) && finish(TRUE));
    CHECK(historyPath(tokenA));
    HANDLE f=CreateFileW(file,GENERIC_WRITE,0,NULL,TRUNCATE_EXISTING,0,NULL);
    DWORD n=0;
    CHECK(f!=INVALID_HANDLE_VALUE && WriteFile(f,"broken",6,&n,NULL));
    CloseHandle(f);CHECK(previousMode(tokenA,JIS)==BAD);
    CHECK(DeleteFileW(file));
    CHECK(RemoveDirectoryW(dir));
}
/* Verify the complete confirmation flow against a real, re-enumerated
   instance. Only a private in-memory copy can be changed. */
static void confirmationTest(Device *d,unsigned m){
    WCHAR params[67];
    unsigned to=(m+1)%3;
    params[0]=(WCHAR)(L'0'+m);
    params[1]=(WCHAR)(L'0'+to);
    CHECK(SUCCEEDED(StringCchCopyW(params+2,65,d->token)));
    expectedId=d->id;
    asked=0;answer=IDNO;
    CHECK(confirm(params)==CANCELLED && asked==1);
    params[0]=params[1];CHECK(confirm(params)==STALE && asked==1);
    params[0]=L'9';CHECK(confirm(params)==STALE && asked==1);
    params[0]=(WCHAR)(L'0'+m);
    params[2]=L'X';CHECK(confirm(params)==STALE && asked==1);
    params[2]=d->token[0];
    mockPath=d->path;
    answer=IDYES;
    setPair(to);CHECK(confirm(params)==STALE && asked==1 && !changed);
    setPair(m);staleAtPrompt=1;
    CHECK(confirm(params)==STALE && asked==2 && !changed);
    staleAtPrompt=0;
    setPair(m);stage=WRITE2;
    CHECK(confirm(params)==FAILED && asked==3 && !committed && currentMode(mockPath)==m);
    setPair(m);failedReadback=1;
    CHECK(confirm(params)==UNCERTAIN && asked==4 && committed==1);
    failedReadback=0;
    setPair(m);
    CHECK(confirm(params)==SAVED && asked==5 && committed==1 && currentMode(mockPath)==to);
    mockPath=L"test";
    CHECK(currentMode(d->path)==m);
    answer=IDNO;expectedId=NULL;
    active=m;elevations=0;
    CHECK(request(NULL,to)==CANCELLED && elevations==1);
}
static int deviceTest(void){
    static RAWINPUTDEVICELIST all[1024];
    UINT cap=COUNT(all),n=GetRawInputDeviceList(all,&cap,sizeof(all[0]));
    CHECK(n<=COUNT(all));
    printf("Windows per-device layout: %d\n",automatic());
    int keyboards=0;
    for(UINT i=0;i<n;i++){
        if(all[i].dwType!=RIM_TYPEKEYBOARD)continue;
        Device d,found;
        if(!resolve(all[i].hDevice,&d))continue;
        CHECK(match(d.token,&found) && !lstrcmpW(d.id,found.id));
        describe(&d);
        unsigned m=currentMode(d.path);
        wprintf(L"%ls | %ls | %ls | %u\n",d.name,d.id,d.token,m);
        if(m!=BAD){
            CHECK(ready(&d,m)==automatic());
            HANDLE tx=CreateTransaction(NULL,NULL,0,0,0,0,NULL);
            HKEY k;
            CHECK(tx!=INVALID_HANDLE_VALUE);
            LONG e=RegOpenKeyTransactedW(HKEY_LOCAL_MACHINE,d.path,0,KEY_QUERY_VALUE,&k,tx,NULL);
            if(e)printf("Transacted read error=%ld\n",e);
            CHECK(e==0 && readMode(k)==m);
            RegCloseKey(k);CloseHandle(tx);
            if(automatic())confirmationTest(&d,m);
        }
        keyboards++;
    }
    CHECK(!match(tokenB,&dev));
    CHECK(!resolve(NULL,&dev));
    printf("HID keyboards resolved: %d\n",keyboards);
    return keyboards;
}
/* Preview with an invented device and an isolated history. No elevation. */
static INT_PTR CALLBACK preview(HWND w,UINT msg,WPARAM wp,LPARAM lp){
    if(msg==WM_INITDIALOG){
        dialog(w,msg,wp,lp);
        SetWindowTextW(w,L"KeyPair Mini  •  Preview");
        HWND status=GetDlgItem(w,STATUS);
        SetWindowLongPtrW(status,GWL_STYLE,GetWindowLongPtrW(status,GWL_STYLE)|SS_NOTIFY);
        HWND name=GetDlgItem(w,NAME);
        SetWindowLongPtrW(name,GWL_STYLE,GetWindowLongPtrW(name,GWL_STYLE)|SS_NOTIFY);
        StringCchCopyW(dev.name,COUNT(dev.name),L"USB Keyboard");
        StringCchCopyW(dev.token,COUNT(dev.token),tokenA);
        active=JIS;
        CHECK(prepare(tokenA,US,JIS) && finish(TRUE));
        show(w,SELECTED,0);
        return FALSE;
    }
    if(msg==WM_COMMAND && HIWORD(wp)==BN_CLICKED){
        unsigned id=LOWORD(wp);
        if(id==NAME){
            const WCHAR *example=sample==2?
                L"USB Keyboard with a deliberately long product name for layout testing\n"
                L"HID\\VID_0000&PID_0000&MI_00&Col01\\PREVIEW"
                L"1234567890ABCDEFGHIJKLMNOPQRSTUVWXYZ1234567890ABCDEFGHIJKLMNOPQRSTUVWXYZ"
                L"1234567890ABCDEFGHIJKLMNOPQRSTUVWXYZ1234567890ABCDEFGHIJKLMNOPQRSTUVWXYZ&END"
                L"\n\nJIS  →  US\n\nこの入力元だけ変更しますか？":
                L"USB Keyboard\nHID\\VID_0000&PID_0000&MI_00&Col01\\PREVIEW&0000\n\nJIS  →  US\n\nこの入力元だけ変更しますか？";
            if(showNotice(w,example,TRUE)==IDYES)
                showNotice(w,L"プレビューです。設定は変更されません。",FALSE);
            return TRUE;
        }
        if(id==STATUS){
            sample=(sample+1)%4;
            SendMessageW(w,WM_THEMECHANGED,0,0);
            return TRUE;
        }
        if(id==UNDO || (id>=FIRST && id<=US_BUTTON)){
            unsigned choice=(id==UNDO)?undo:id-FIRST;
            if(choice<BAD && choice!=active){
                CHECK(prepare(tokenA,active,choice) && finish(TRUE));
                active=choice;show(w,SELECTED,0);
            }
            return TRUE;
        }
    }
    return dialog(w,msg,wp,lp);
}
#ifdef PREVIEW_BUILD
int WINAPI wWinMain(HINSTANCE app,HINSTANCE prevInst,LPWSTR opts,int how){
    (void)app;(void)prevInst;(void)opts;(void)how;
#else
int wmain(int argc,WCHAR **argv){
    (void)argv;(void)argc;
#endif
    WCHAR tmp[MAX_PATH];
    CHECK(GetModuleFileNameW(NULL,tmp,COUNT(tmp))>0);
    *wcsrchr(tmp,L'\\')=0;
    CHECK(SUCCEEDED(StringCchPrintfW(localRoot,COUNT(localRoot),L"%s\\kp-test-%lu",tmp,GetCurrentProcessId())));
    CHECK(CreateDirectoryW(localRoot,NULL));
#ifdef PREVIEW_BUILD
    themeTests();boundaryTests();modesTest();historyTest();deviceTest();
    DialogBoxParamW(GetModuleHandleW(NULL),MAKEINTRESOURCEW(MAIN),NULL,preview,0);
    CHECK(historyPath(tokenA));
    CHECK(DeleteFileW(file));CHECK(RemoveDirectoryW(dir));
#else
    if(argc==1){themeTests();boundaryTests();modesTest();historyTest();deviceTest();}
    else if(!lstrcmpW(argv[1],L"--preview")){
        DialogBoxParamW(GetModuleHandleW(NULL),MAKEINTRESOURCEW(MAIN),NULL,preview,0);
        CHECK(historyPath(tokenA));
        CHECK(DeleteFileW(file));CHECK(RemoveDirectoryW(dir));
    }
#endif
    CHECK(RemoveDirectoryW(localRoot));
    printf("PASS %u checks\n",checks);
    return 0;
}
