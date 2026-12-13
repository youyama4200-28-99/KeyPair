/* Native dialog. Identification is foreground-only. No input hook or tray. */
enum { WAITING, IDLE, SELECTED };
static unsigned page;
static BOOL listening;
static HANDLE origin;
static DWORD originTime;
static HFONT bold;
/* A normal tap supplies two adjacent device headers. Rely only on these,
   never on a separate WM_KEYUP that may be consumed by a child or the IME.
   P is a suggested key so the user selects the typing interface. */
static HANDLE keySource(HANDLE keyboard,DWORD time){
    BOOL same=keyboard==origin && time-originTime<2000;
    origin=keyboard;
    originTime=time;
    return same?keyboard:NULL;
}
static void listen(HWND w,BOOL on){
    if(on==listening)return;
    RAWINPUTDEVICE filter={1,6,on?0:RIDEV_REMOVE,on?w:NULL};
    origin=NULL;
    BOOL registered=RegisterRawInputDevices(&filter,1,sizeof(filter));
    if(on && (!registered || !SetTimer(w,1,30000,NULL))){
        alert(w,L"入力元を確認できません。");EndDialog(w,1);return;
    }
    listening=on;
    if(!on)KillTimer(w,1);
}
static void show(HWND w,unsigned next,UINT hint){
    static WCHAR info[80];
    BOOL picked=next==SELECTED;
    page=next;
    listen(w,FALSE);
    SendMessageW(w,WM_SETREDRAW,FALSE,0);
    if(picked){
        SetDlgItemTextW(w,NAME,dev.name);
        JOIN(info,L"現在の設定　",modes[active]);
        SetDlgItemTextW(w,STATUS,info);
        for(unsigned i=0;i<BAD;i++)EnableWindow(GetDlgItem(w,FIRST+i),i!=active);
        undo=previousMode(dev.token,active);
        if(undo!=BAD){
            JOIN(info,modes[undo],L" に戻す");
            SetDlgItemTextW(w,UNDO,info);
        }
    }else if(hint){
        LoadStringW(GetModuleHandleW(NULL),hint,info,COUNT(info));
        SetDlgItemTextW(w,HINT,info);
    }
    /* Controls are grouped by page in ui.h. */
    for(int id=CAP;id<=UNDO;id++){
        BOOL visible=id<=TIP?next==WAITING:id<=AGAIN?next==IDLE:picked && (id!=UNDO || undo!=BAD);
        ShowWindow(GetDlgItem(w,id),visible?SW_SHOWNA:SW_HIDE);
    }
    SendMessageW(w,WM_SETREDRAW,TRUE,0);
    RedrawWindow(w,NULL,NULL,RDW_INVALIDATE|RDW_ERASE|RDW_ALLCHILDREN);
    if(next==WAITING){
        SetFocus(w);
        if(GetForegroundWindow()==w)listen(w,TRUE);
    }else SetFocus(GetDlgItem(w,picked?PICK:AGAIN));
}
static void identify(HWND w,HANDLE h){
    listen(w,FALSE);
    if(!automatic()){show(w,IDLE,MSG_FIXED);alert(w,globalHint);return;}
    if(!resolve(h,&dev)){show(w,IDLE,MSG_UNSUPPORTED);return;}
    active=currentMode(dev.path);
    if(active>=BAD){show(w,IDLE,MSG_UNKNOWN);return;}
    describe(&dev);
    show(w,SELECTED,0);
}
static void apply(HWND w,unsigned after){
    if(after>=BAD || after==active || page!=SELECTED)return;
    if(!ready(&dev,active)){show(w,IDLE,MSG_RETRY);return;}
    if(!prepare(dev.token,active,after)){alert(w,L"履歴を保存できず、中止しました。");return;}
    unsigned result=request(w,after);
    BOOL saved=finish(result==SAVED || result==UNCERTAIN);
    if(result==CANCELLED)return;
    if(result==UNCERTAIN || (result==SAVED && currentMode(dev.path)!=after)){
        show(w,IDLE,MSG_VERIFY);return;
    }
    if(result!=SAVED){
        show(w,IDLE,result==STALE?MSG_RETRY:MSG_SAVE_ERROR);return;
    }
    active=after;
    show(w,SELECTED,0);
    if(!saved)alert(w,L"配列は変更済みです。履歴の保存に失敗しました。");
    alert(w,L"同じ接続先につなぎ直してください。");
}
/* Fit the notice to the wrapped device path and keep No as the default.
   Confirmation requires an actual activation of the Yes button. */
static void initNotice(HWND w,const Notice *info){
    HWND label=GetDlgItem(w,BODY),no=GetDlgItem(w,IDNO),yes=GetDlgItem(w,IDYES);
    RECT body,frame,client,units={10,10,62,20};
    HDC dc=GetDC(label);
    GetClientRect(label,&body);
    int width=body.right;
    HFONT old=SelectObject(dc,(HFONT)SendMessageW(w,WM_GETFONT,0,0));
    int height=DrawTextW(dc,info->text,-1,&body,DT_CALCRECT|DT_EDITCONTROL|DT_WORDBREAK|DT_NOPREFIX);
    SelectObject(dc,old);
    ReleaseDC(label,dc);
    if(!height || body.right>width){EndDialog(w,IDCANCEL);return;}
    GetWindowRect(w,&frame);
    GetClientRect(w,&client);
    MapDialogRect(w,&units);
    int y=height+2*units.top;
    int change=y+units.bottom+units.top-client.bottom;
    SetWindowPos(w,NULL,frame.left,frame.top-change/2,frame.right-frame.left,
        frame.bottom-frame.top+change,SWP_NOZORDER|SWP_NOACTIVATE);
    MoveWindow(label,units.left,units.top,width,height,FALSE);
    SetWindowTextW(label,info->text);
    int right=client.right-units.left-units.right;
    MoveWindow(no,right,y,units.right,units.bottom,FALSE);
    if(info->question)MoveWindow(yes,right-units.right-units.left/2,y,units.right,units.bottom,FALSE);
    else{
        ShowWindow(yes,SW_HIDE);
        SetWindowTextW(no,L"OK");
    }
    SendMessageW(w,DM_SETDEFID,IDNO,0);
    SetFocus(no);
    SetForegroundWindow(w);
}
static void draw(const DRAWITEMSTRUCT *s){
    static WCHAR text[64];
    HDC dc=s->hDC;
    RECT r=s->rcItem;
    unsigned id=s->CtlID;
    BOOL cap=id==CAP,option=(id>=FIRST && id<=US_BUTTON) || id==IDYES || id==IDNO;
    BOOL selected=id==IDNO || (option && id-FIRST==active);
    BOOL pressed=(s->itemState&ODS_SELECTED)!=0;
    COLORREF fg=cap||selected?colors.onAccent:option?colors.buttonText:colors.link;
    int old=SaveDC(dc);
    FillRect(dc,&r,paper);
    if(option||cap){
        /* RoundRect takes a diameter. At 100% scaling this gives 3 px corners. */
        int round=(r.bottom-r.top+4)/9;
        COLORREF bg=selected||cap?colors.accent:pressed?colors.pressed:colors.button;
        SelectObject(dc,GetStockObject(DC_BRUSH));
        SelectObject(dc,GetStockObject(colors.contrast?DC_PEN:NULL_PEN));
        if(colors.contrast)SetDCPenColor(dc,colors.buttonText);
        SetDCBrushColor(dc,bg);
        RoundRect(dc,r.left,r.top,r.right,r.bottom,round,round);
    }else if(pressed)fg=colors.text;
    SetBkMode(dc,TRANSPARENT);
    SetTextColor(dc,fg);
    SelectObject(dc,option||cap?bold:(HFONT)SendMessageW(s->hwndItem,WM_GETFONT,0,0));
    GetWindowTextW(s->hwndItem,text,COUNT(text));
    DrawTextW(dc,text,-1,&r,DT_CENTER|DT_VCENTER|DT_SINGLELINE|DT_NOPREFIX);
    if((s->itemState&ODS_FOCUS) && !(s->itemState&ODS_NOFOCUSRECT)){
        InflateRect(&r,-4,-4);DrawFocusRect(dc,&r);
    }
    RestoreDC(dc,old);
}
static INT_PTR CALLBACK dialog(HWND w,UINT msg,WPARAM wp,LPARAM lp){
    switch(msg){
    case WM_INITDIALOG:{
        LOGFONTW lf;
        if(!lp)mainWindow=w;
        if(!mainWindow || w==mainWindow)winrt=SUCCEEDED(RoInitialize(RO_INIT_SINGLETHREADED));
        refreshTheme(w);
        if(lp){initNotice(w,(const Notice*)lp);return FALSE;}
        GetObjectW((HFONT)SendMessageW(w,WM_GETFONT,0,0),sizeof(lf),&lf);
        lf.lfWeight=FW_SEMIBOLD;
        lf.lfHeight=lf.lfHeight*4/3;
        bold=CreateFontIndirectW(&lf);
        SendDlgItemMessageW(w,NAME,WM_SETFONT,(WPARAM)bold,FALSE);
        show(w,WAITING,0);
        return FALSE;
    }
    case WM_THEMECHANGED:
    case WM_SYSCOLORCHANGE:
    case WM_SETTINGCHANGE:
    case WM_DWMCOLORIZATIONCOLORCHANGED:
        refreshTheme(w);
        break;
    case WM_ACTIVATE:
        if(LOWORD(wp)!=WA_INACTIVE && paper)refreshTheme(w);
        if(w==mainWindow && page==WAITING)listen(w,LOWORD(wp)!=WA_INACTIVE);
        break;
    case WM_TIMER:
        if(w==mainWindow && page==WAITING && listening)show(w,IDLE,MSG_TIMEOUT);
        break;
    case WM_INPUT:
        if(listening && GET_RAWINPUT_CODE_WPARAM(wp)==RIM_INPUT && GetForegroundWindow()==w){
            RAWINPUTHEADER h;
            UINT n=sizeof(h);
            BOOL valid=GetRawInputData((HRAWINPUT)lp,RID_HEADER,&h,&n,sizeof(h))==sizeof(h) && h.dwType==RIM_TYPEKEYBOARD;
            if(!valid || !h.hDevice)show(w,IDLE,MSG_UNSUPPORTED);
            else if(keySource(h.hDevice,(DWORD)GetMessageTime()))identify(w,h.hDevice);
        }
        return FALSE;
    case WM_COMMAND:{
        unsigned id=LOWORD(wp);
        if(w!=mainWindow){
            if(id==IDYES && HIWORD(wp)==BN_CLICKED && lp && (HWND)lp==GetDlgItem(w,IDYES) &&
               IsWindowVisible((HWND)lp))EndDialog(w,IDYES);
            else if(id==IDNO || id==IDCANCEL || id==IDOK)EndDialog(w,IDNO);
            return TRUE;
        }
        if(id==IDCANCEL){EndDialog(w,0);return TRUE;}
        if(HIWORD(wp)!=BN_CLICKED || !lp)return FALSE;
        if(id==PICK || id==AGAIN)show(w,WAITING,0);
        else if(id==UNDO)apply(w,undo);
        else if(id>=FIRST && id<=US_BUTTON)apply(w,id-FIRST);
        return TRUE;
    }
    case WM_DRAWITEM: draw((const DRAWITEMSTRUCT*)lp);return TRUE;
    case WM_CTLCOLORDLG: return (INT_PTR)paper;
    case WM_CTLCOLORSTATIC:
        SetTextColor((HDC)wp,GetDlgCtrlID((HWND)lp)==STATUS?colors.secondary:colors.text);
        SetBkMode((HDC)wp,TRANSPARENT);
        return (INT_PTR)paper;
    case WM_DESTROY:
        if(mainWindow && w!=mainWindow)break;
        listen(w,FALSE);
        DeleteObject(bold);
        DeleteObject(paper);
        paper=NULL;
        if(glyph)DestroyIcon(glyph);
        glyph=NULL;
        if(winrt)RoUninitialize();
        mainWindow=NULL;
        break;
    }
    return FALSE;
}
