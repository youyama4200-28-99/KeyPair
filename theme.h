/* Windows.UI.ViewManagement.UISettings supplies the app mode and accent,
   independently of the taskbar's light/dark preference. */
typedef __x_ABI_CWindows_CUI_CViewManagement_CIUISettings3 UISettings3;
typedef __x_ABI_CWindows_CUI_CColor UIColor;
static const GUID settingsId={0x03021be4,0x5254,0x4781,{0x81,0x94,0x51,0x68,0xf7,0xd0,0x6d,0x7b}};
typedef struct {
    COLORREF window,text,secondary,button,buttonText,pressed,accent,onAccent,link;
    BOOL dark,contrast;
} Palette;
static Palette colors;
static HBRUSH paper;
static HICON glyph;
static BOOL winrt;
#ifdef TEST_BUILD
static void previewPalette(Palette *p);
#endif

static BOOL systemAccent(BOOL *dark,COLORREF *accent){
    static const WCHAR name[]=L"Windows.UI.ViewManagement.UISettings";
    HSTRING_HEADER header;
    HSTRING str;
    IInspectable *obj;
    UISettings3 *ui;
    UIColor fg,shade;
    if(FAILED(WindowsCreateStringReference(name,COUNT(name)-1,&header,&str)) ||
       FAILED(RoActivateInstance(str,&obj)))return FALSE;
    HRESULT hr=obj->lpVtbl->QueryInterface(obj,&settingsId,(void**)&ui);
    obj->lpVtbl->Release(obj);
    if(FAILED(hr))return FALSE;
    hr=ui->lpVtbl->GetColorValue(ui,UIColorType_Foreground,&fg);
    if(SUCCEEDED(hr)){
        *dark=fg.G>127;
        hr=ui->lpVtbl->GetColorValue(ui,*dark?UIColorType_AccentLight2:UIColorType_AccentDark1,&shade);
        if(SUCCEEDED(hr))*accent=RGB(shade.R,shade.G,shade.B);
    }
    ui->lpVtbl->Release(ui);
    return SUCCEEDED(hr);
}
/* Piecewise linear sRGB luminance, in thousandths. The margin at both
   thresholds allows for interpolation, even with custom accent colors. */
static unsigned linear(unsigned c){
    static const WORD table[]={0,5,14,30,51,80,117,162,216,279,352,434,527,631,745,871,1000};
    unsigned i=c>>4;
    return table[i]+((table[i+1]-table[i])*(c&15)>>4);
}
static unsigned luminance(COLORREF c){
    return (54*linear(GetRValue(c))+183*linear(GetGValue(c))+19*linear(GetBValue(c)))>>8;
}
static void standardPalette(Palette *p,BOOL dark,COLORREF accent){
    const COLORREF white=RGB(255,255,255);
    p->dark=dark;
    p->contrast=FALSE;
    p->window=dark?0x202020:0xfafafa;
    p->text=p->buttonText=dark?white:0x191919;
    p->secondary=dark?0xbfbfbf:0x606060;
    p->button=dark?0x343434:0xececec;
    p->pressed=dark?0x454545:0xdedede;
    p->onAccent=dark?0:white;
    /* Keep link text readable even when the requested shade is very pale
       or very deep. Blend toward the foreground only when necessary. */
    while(dark?luminance(accent)<252:luminance(accent)>168)
        accent=((accent&0xfefefe)>>1)+(dark?0x808080:0);
    p->accent=p->link=accent;
}
static void systemPalette(Palette *p){
    p->window=GetSysColor(COLOR_WINDOW);
    p->secondary=p->text=GetSysColor(COLOR_WINDOWTEXT);
    p->button=p->pressed=GetSysColor(COLOR_BTNFACE);
    p->buttonText=GetSysColor(COLOR_BTNTEXT);
    p->accent=GetSysColor(COLOR_HIGHLIGHT);
    p->onAccent=GetSysColor(COLOR_HIGHLIGHTTEXT);
    p->link=GetSysColor(COLOR_HOTLIGHT);
    p->dark=FALSE;
    p->contrast=TRUE;
}
static void readPalette(Palette *p){
    HIGHCONTRASTW hc={sizeof(hc),0,NULL};
    BOOL dark;
    COLORREF accent;
    if(SystemParametersInfoW(SPI_GETHIGHCONTRAST,sizeof(hc),&hc,0)
        && !(hc.dwFlags&HCF_HIGHCONTRASTON) && winrt && systemAccent(&dark,&accent))
        standardPalette(p,dark,accent);
    else systemPalette(p);
}
/* A small keyboard with a two-pixel corner. The title bar icon follows
   the current accent. Explorer uses the neutral icon in the resources. */
static DWORD argb(COLORREF c){
    return 0xff000000u|((DWORD)GetRValue(c)<<16)|(c&0xff00)|GetBValue(c);
}
static void setIcon(HWND w){
    static const WORD keys[16]={0,0,0,0,0x366c,0x366c,0,0x366c,0x366c,0,0x0ff0,0x0ff0};
    static const WORD edge[16]={0xffff,0xffff,0xc003,0x8001,0,0,0,0,0,0,0,0,0x8001,0xc003,0xffff,0xffff};
    static DWORD pixels[256];
    DWORD bg=argb(colors.accent),fg=argb(colors.onAccent);
    for(unsigned i=0;i<COUNT(pixels);i++){
        WORD bit=(WORD)(1u<<(i%16));
        pixels[i]=(edge[i/16]&bit)?0:(keys[i/16]&bit)?fg:bg;
    }
    /* The AND mask in an icon is stored with the leftmost bit first. */
    static WORD mask[16];
    for(unsigned i=0;i<COUNT(edge);i++)mask[i]=(WORD)((edge[i]<<8)|(edge[i]>>8));
    HICON icon=CreateIcon(NULL,16,16,1,32,(const BYTE*)mask,(const BYTE*)pixels);
    if(!icon)return;
    SendMessageW(w,WM_SETICON,ICON_BIG,(LPARAM)icon);
    SendMessageW(w,WM_SETICON,ICON_SMALL,(LPARAM)icon);
    if(glyph)DestroyIcon(glyph);
    glyph=icon;
}
static void refreshTheme(HWND w){
    /* Windows 11 DWM values, also for builds with the 19041 headers. */
    enum { DARK_TITLE=20, CORNER_PREFERENCE=33, ROUND_SMALL=3 };
    static const DWORD corners=ROUND_SMALL;
    readPalette(&colors);
#ifdef TEST_BUILD
    previewPalette(&colors);
#endif
    if(paper)DeleteObject(paper);
    paper=CreateSolidBrush(colors.window);
    DwmSetWindowAttribute(w,DARK_TITLE,&colors.dark,sizeof(BOOL));
    DwmSetWindowAttribute(w,CORNER_PREFERENCE,&corners,sizeof(corners));
    if(!GetWindow(w,GW_OWNER))setIcon(w);
    RedrawWindow(w,NULL,NULL,RDW_INVALIDATE|RDW_ERASE|RDW_ALLCHILDREN|RDW_FRAME);
}
