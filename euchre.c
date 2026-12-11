#define UNICODE
#define _UNICODE
#include <windows.h>
#include "game.h"
typedef struct { int width,height; float scale,ox,oy; } View;
#include <ole2.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

/* The flat GDI+ API keeps the rendering code and the executable entirely C. */
typedef struct { float x,y; } FPoint;
typedef struct { unsigned version; void *debug; BOOL background, codecs; } GdiOptions;
extern int WINAPI GdiplusStartup(ULONG_PTR*,const GdiOptions*,void*);
extern void WINAPI GdiplusShutdown(ULONG_PTR);
extern int WINAPI GdipLoadImageFromStream(void*,void**);
extern int WINAPI GdipDisposeImage(void*);
extern int WINAPI GdipCreateFromHDC(HDC,void**);
extern int WINAPI GdipDeleteGraphics(void*);
extern int WINAPI GdipSetInterpolationMode(void*,int);
extern int WINAPI GdipSetPixelOffsetMode(void*,int);
extern int WINAPI GdipCreateImageAttributes(void**);
extern int WINAPI GdipDisposeImageAttributes(void*);
extern int WINAPI GdipSetImageAttributesColorMatrix(void*,int,BOOL,const float*,const float*,int);
extern int WINAPI GdipDrawImagePointsRect(void*,void*,const FPoint*,int,float,float,float,float,int,void*,void*,void*);
static ULONG_PTR token;
static IStream *stream;
static void *deck_image;
static void *muted_ink;
static HBITMAP cloth;
static int cloth_w,cloth_h;

int table_start(HINSTANCE instance) {
    GdiOptions opts={1,0,0,0};
    static const float muted[25]={
        .62f,0,0,0,0, 0,.69f,0,0,0, 0,0,.63f,0,0,
        0,0,0,1,0, .04f,.07f,.05f,0,1
    };
    HRSRC res=FindResourceW(instance,MAKEINTRESOURCEW(101),MAKEINTRESOURCEW(10));
    HGLOBAL mem, source;
    void *dst;
    DWORD bytes;
    if (!res || GdiplusStartup(&token,&opts,NULL)) return 0;
    bytes=SizeofResource(instance,res); source=LoadResource(instance,res);
    mem=GlobalAlloc(GMEM_MOVEABLE,bytes);
    if (!source || !mem) return 0;
    dst=GlobalLock(mem);
    if (!dst) { GlobalFree(mem); return 0; }
    memcpy(dst,LockResource(source),bytes);
    GlobalUnlock(mem);
    if (CreateStreamOnHGlobal(mem,TRUE,&stream)<0) { GlobalFree(mem); return 0; }
    if (GdipLoadImageFromStream(stream,&deck_image)) return 0;
    if (!GdipCreateImageAttributes(&muted_ink))
        GdipSetImageAttributesColorMatrix(muted_ink,1,TRUE,muted,NULL,0);
    return 1;
}
void table_stop(void) {
    if (cloth) DeleteObject(cloth);
    if (muted_ink) GdipDisposeImageAttributes(muted_ink);
    if (deck_image) GdipDisposeImage(deck_image);
    if (stream) stream->lpVtbl->Release(stream);
    if (token) GdiplusShutdown(token);
}
void layout(View *v,int w,int h) {
    float sx=w/960.0f,sy=h/600.0f;
    v->width=w; v->height=h; v->scale=sx<sy?sx:sy;
    v->ox=(w-960*v->scale)/2; v->oy=(h-600*v->scale)/2;
}
static int px(const View *v,float x) { return (int)(v->ox+x*v->scale+0.5f); }
static int py(const View *v,float y) { return (int)(v->oy+y*v->scale+0.5f); }

/* The felt is cached at the window resolution. Grain and side lighting are
   stable between frames, including while the cards are moving. */
static void background(HDC dc,const View *v) {
    HDC src;
    if (!cloth || cloth_w!=v->width || cloth_h!=v->height) {
        BITMAPINFO bi;
        unsigned *bits,noise=3729;
        int x,y;
        if (cloth) DeleteObject(cloth);
        cloth_w=v->width; cloth_h=v->height;
        memset(&bi,0,sizeof(bi));
        bi.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);
        bi.bmiHeader.biWidth=cloth_w; bi.bmiHeader.biHeight=-cloth_h;
        bi.bmiHeader.biPlanes=1; bi.bmiHeader.biBitCount=32;
        cloth=CreateDIBSection(dc,&bi,DIB_RGB_COLORS,(void**)&bits,NULL,0);
        if (!cloth) { FillRect(dc,&(RECT){0,0,cloth_w,cloth_h},(HBRUSH)GetStockObject(DKGRAY_BRUSH)); return; }
        for (y=0;y<cloth_h;++y) {
            float dy=(y/(float)cloth_h-.36f)*1.25f;
            for (x=0;x<cloth_w;++x) {
                float dx=(x/(float)cloth_w-.48f)*1.55f;
                float light=1.0f-dx*dx-dy*dy;
                int grain,r,g,b;
                noise=noise*1664525u+1013904223u;
                grain=(int)(noise>>29)-4+((x+y)%3==0);
                r=13+(int)(25*light)+grain; g=63+(int)(61*light)+grain; b=45+(int)(30*light)+grain;
                bits[(size_t)y*cloth_w+x]=(r<<16)|(g<<8)|b;
            }
        }
    }
    src=CreateCompatibleDC(dc);
    { HGDIOBJ old=SelectObject(src,cloth);
      BitBlt(dc,0,0,v->width,v->height,src,0,0,SRCCOPY);
      SelectObject(src,old); }
    DeleteDC(src);
}
static void label(HDC dc,const View *v,const wchar_t *s,int x,int y,int w,int h,
                  int sz,int weight,COLORREF color,UINT align,int serif) {
    RECT r={px(v,x),py(v,y),px(v,x+w),py(v,y+h)};
    HFONT font=CreateFontW(-(int)(sz*v->scale+.5f),0,0,0,weight,0,0,0,DEFAULT_CHARSET,
              OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,
              serif?L"Georgia":L"Segoe UI");
    HGDIOBJ old=SelectObject(dc,font);
    SetBkMode(dc,TRANSPARENT);
    SetTextColor(dc,RGB(18,66,45));
    OffsetRect(&r,0,1);
    DrawTextW(dc,s,-1,&r,align|DT_VCENTER|DT_SINGLELINE|DT_END_ELLIPSIS|DT_NOPREFIX);
    OffsetRect(&r,0,-1);
    SetTextColor(dc,color);
    DrawTextW(dc,s,-1,&r,align|DT_VCENTER|DT_SINGLELINE|DT_END_ELLIPSIS|DT_NOPREFIX);
    SelectObject(dc,old); DeleteObject(font);
}
static void rule(HDC dc,const View *v,int x,int y,int w,COLORREF color) {
    RECT r={px(v,x),py(v,y),px(v,x+w),py(v,y)+1};
    HBRUSH b=CreateSolidBrush(color); FillRect(dc,&r,b); DeleteObject(b);
}
typedef struct { float x,y,w,h,angle; } Pose;
static void card(void *graphics,const View *v,int id,Pose p,void *ink) {
    FPoint q[3];
    float cs=(float)cos(p.angle),sn=(float)sin(p.angle);
    int i;
    for (i=0;i<3;++i) {
        float x=(i==1?.5f:-.5f)*p.w,y=(i==2?.5f:-.5f)*p.h;
        q[i].x=v->ox+(p.x+x*cs-y*sn)*v->scale;
        q[i].y=v->oy+(p.y+x*sn+y*cs)*v->scale;
    }
    GdipDrawImagePointsRect(graphics,deck_image,q,3,(float)(id%7*180),(float)(id/7*256),
                            180,256,2,ink,NULL,NULL);
}


#include <wchar.h>
#include <stdio.h>
#include <time.h>
#include <wctype.h>
#define LEN(a) (sizeof(a)/sizeof((a)[0]))
static HINSTANCE app;
static HWND window,go,pass;
static Game game;
static View view;
static int count=4, fast, hover=-1;
static DWORD due;
static wchar_t names[8][25]={L"South",L"West",L"North",L"East",L"Avery",L"Robin",L"Quinn",L"Blair"};
static const wchar_t *suits[]={L"Clubs",L"Diamonds",L"Spades",L"Hearts",L"No trump high",L"No trump low"};
static const wchar_t settings[]=L"Software\\EuchreCardTable";
static void preferences(int save){
 HKEY key;DWORD size,type,n;
 if(save){
  if(RegCreateKeyExW(HKEY_CURRENT_USER,settings,0,NULL,0,KEY_SET_VALUE,NULL,&key,NULL))return;
  n=count;RegSetValueExW(key,L"Seats",0,REG_DWORD,(BYTE*)&n,sizeof n);
 }else{
  if(RegOpenKeyExW(HKEY_CURRENT_USER,settings,0,KEY_READ,&key))return;
  size=sizeof n;
  if(!RegQueryValueExW(key,L"Seats",0,&type,(BYTE*)&n,&size)&&type==REG_DWORD&&(n==4||(n>=6&&n<=8)))count=n;
 }
 for(int i=0;i<8;i++){
  wchar_t k[12],s[25]={0};swprintf(k,LEN(k),L"Seat%d",i+1);
  if(save)RegSetValueExW(key,k,0,REG_SZ,(BYTE*)names[i],(lstrlenW(names[i])+1)*sizeof(wchar_t));
  else{size=sizeof s;if(!RegQueryValueExW(key,k,0,&type,(BYTE*)s,&size)&&type==REG_SZ&&s[0]){s[24]=0;lstrcpyW(names[i],s);}}
 }
 RegCloseKey(key);
}
static void restart(void){start(&game,count,GetTickCount()^(unsigned)clock()^(unsigned)time(NULL));}
static int waiting(void){return game.phase==SUMMARY||game.phase==OVER||game.phase==REDEAL;}
static void controls(void){
 int auction=game.turn==0 && game.phase==BID;
 SetWindowTextW(go,waiting()?(game.phase==OVER?L"Play again":L"Next deal"):L"Make a bid...");
 int x=auction?375:417;
 MoveWindow(go,px(&view,x),py(&view,389),(int)(126*view.scale),(int)(31*view.scale),TRUE);
 MoveWindow(pass,px(&view,511),py(&view,389),(int)(74*view.scale),(int)(31*view.scale),TRUE);
 ShowWindow(go,auction||waiting()?SW_SHOW:SW_HIDE);ShowWindow(pass,auction?SW_SHOW:SW_HIDE);
}
static void change(void){
 hover=-1;due=GetTickCount()+(game.phase==TRICK?(fast?550:1400):(fast?160:560));
 controls();InvalidateRect(window,NULL,FALSE);
}
static double angle(int seat){return 6.283185307179586*seat/game.seats;}
static float sx(int p){return (float)(480-379*sin(angle(p)));}
static float sy(int p){return (float)(245+201*cos(angle(p)));}
static Pose pose(int p,int i){
 float k=i-(game.hand[p].n-1)*.5f;
 if(!p)return (Pose){480+k*44,505+k*k*.4f-(i==hover?8:0),91,130,k*.027f};
 return (Pose){sx(p)+k*8,sy(p)+k*k*.24f,47,67,k*.047f};
}
static int hit(int x,int y){
 if(game.turn||view.scale<=0)return -1;
 for(int i=game.hand[0].n-1;i>=0;i--){
  Pose p=pose(0,i);float a=(x-view.ox)/view.scale-p.x,b=(y-view.oy)/view.scale-p.y;
  if(fabs(a*cos(p.angle)+b*sin(p.angle))<p.w*.47 && fabs(-a*sin(p.angle)+b*cos(p.angle))<p.h*.47)return i;
 }return -1;
}
static void center(HDC d,const wchar_t *s,int y,int sz,COLORREF col){
 label(d,&view,s,205,y,550,30,sz,FW_NORMAL,col,DT_CENTER,sz>17);
}
static void paint(HDC d){
 COLORREF white=RGB(252,251,239),gold=RGB(255,226,153);
 wchar_t s[200],hint[160]=L"";void *gfx=NULL;
 background(d,&view);
 if(!GdipCreateFromHDC(d,&gfx)){
  GdipSetInterpolationMode(gfx,7);GdipSetPixelOffsetMode(gfx,4);
  for(int p=0;p<count;p++)for(int i=0;i<game.hand[p].n;i++){
   if(p && !active(&game,p) && game.phase>=PLAY)break;
   int c=game.hand[p].c[i];
   card(gfx,&view,p?41:c/6*10+4+c%6,pose(p,i),!p && game.turn==0 && game.phase==PLAY && !allowed(&game,i)?muted_ink:NULL);
  }
  if(game.phase==BID && count==4){int c=game.up;card(gfx,&view,game.offers<4?c/6*10+4+c%6:41,(Pose){480,227,82,116,0},NULL);}
  for(int i=0;i<game.played;i++){
   int c=game.cards[i],p=game.order[i];
   card(gfx,&view,c/6*10+4+c%6,(Pose){480-106*(float)sin(angle(p)),235+66*(float)cos(angle(p)),62,88,0},NULL);
  }
  GdipDeleteGraphics(gfx);
 }
 for(int p=0;p<count;p++){
  int x=p?(int)sx(p):480,y=p?(int)sy(p)+38:565;
  label(d,&view,names[p],x-86,y,172,23,17,FW_SEMIBOLD,(!waiting()&&p==game.turn)?gold:white,DT_CENTER,0);
  if(p){swprintf(s,LEN(s),L"Team %d%ls",p%2+1,game.alone&&!active(&game,p)?L"  ·  Sitting out":p==game.dealer?L"  ·  Dealer":L"");
   label(d,&view,s,x-88,y+21,176,19,12,FW_NORMAL,white,DT_CENTER,0);}
 }
 label(d,&view,count==4?L"Euchre":L"Bid Euchre",20,10,180,26,21,FW_NORMAL,white,DT_LEFT,1);
 rule(d,&view,20,40,155,RGB(111,151,124));
 for(int i=0;i<2;i++){
  swprintf(s,LEN(s),L"%ls    %d",i?L"Team 2":L"Your team",game.score[i]);
  label(d,&view,s,20,45+22*i,170,22,15,FW_NORMAL,white,DT_LEFT,0);
 }
 swprintf(s,LEN(s),L"Hand %d   ·   %d seats",game.round,count);
 label(d,&view,s,730,10,210,28,17,FW_NORMAL,white,DT_RIGHT,1);
 if(game.caller>=0){
  swprintf(s,LEN(s),L"%ls  ·  %ls",names[game.caller],suits[game.trump]);
  label(d,&view,s,670,41,270,22,14,FW_NORMAL,white,DT_RIGHT,0);
  if(count==4)lstrcpyW(s,game.alone?L"Going alone":L"Playing with partner");
  else if(game.alone)lstrcpyW(s,L"Best");else swprintf(s,LEN(s),L"Bid %d",game.bid);
  label(d,&view,s,745,64,195,21,14,FW_NORMAL,gold,DT_RIGHT,0);
 }
 switch(game.phase){
 case BID:
  swprintf(s,LEN(s),L"%ls %ls",names[game.turn],game.turn?L"is bidding":L"· Your bid");
  if(count==4)swprintf(hint,LEN(hint),game.offers<4?L"Order up %ls or pass":L"Name any suit except %ls, or pass",suits[game.up/6]);
  else if(game.bid)swprintf(hint,LEN(hint),L"High bid %d · Raise, bid Best, or pass",game.bid);
  else lstrcpyW(hint,L"Bid tricks and name trump, or pass");
  break;
 case TRICK:swprintf(s,LEN(s),L"%ls takes the trick",names[game.winner]);break;
 case PLAY:swprintf(s,LEN(s),L"%ls %ls",names[game.turn],game.turn?(game.played?L"to play":L"leads"):(game.played?L"· Play a card":L"· Your lead"));break;
 case GIFT:swprintf(s,LEN(s),L"%ls · Give your best card to %ls",names[game.turn],names[game.caller]);break;
 case BEST_DISCARD:case DEALER_DISCARD:swprintf(s,LEN(s),L"%ls · Choose a discard",names[game.turn]);break;
 case REDEAL:lstrcpyW(s,L"Everyone passed");break;
 case SUMMARY:case OVER:
  if(game.phase==OVER)swprintf(s,LEN(s),L"Team %d wins the match",game.matchwinner+1);
  else lstrcpyW(s,L"Hand complete");
  swprintf(hint,LEN(hint),L"Team 1   %+d     ·     Team 2   %+d",game.delta[0],game.delta[1]);break;
 }
 center(d,s,329,21,white);center(d,hint,358,15,gold);
 swprintf(s,LEN(s),L"Tricks   %d – %d",game.tricks[0],game.tricks[1]);label(d,&view,s,20,568,170,24,15,FW_NORMAL,white,DT_LEFT,0);
 swprintf(s,LEN(s),L"Game to %d",count==4?10:54);label(d,&view,s,750,568,190,24,15,FW_NORMAL,white,DT_RIGHT,0);
}


static const int counts[]={4,6,7,8};
static int selected(HWND dlg,int id){return (int)SendDlgItemMessageW(dlg,id,CB_GETCURSEL,0,0);}
static void option(HWND dlg,int id,const wchar_t *s,int value){
 LRESULT i=SendDlgItemMessageW(dlg,id,CB_ADDSTRING,0,(LPARAM)s);
 SendDlgItemMessageW(dlg,id,CB_SETITEMDATA,i,value);
}
static void seat_fields(HWND d){
 int n=counts[selected(d,300)];
 for(int i=0;i<8;i++){EnableWindow(GetDlgItem(d,310+i),i<n);EnableWindow(GetDlgItem(d,400+i),i<n);}
}
static INT_PTR CALLBACK players(HWND d,UINT m,WPARAM w,LPARAM l){
 (void)l;
 if(m==WM_INITDIALOG){
  int cur=0;for(int i=0;i<4;i++){
   wchar_t s[30];swprintf(s,LEN(s),L"%d · %ls",counts[i],i?L"Bid Euchre":L"Euchre");
   option(d,300,s,counts[i]);if(counts[i]==count)cur=i;
  }
  SendDlgItemMessageW(d,300,CB_SETCURSEL,cur,0);
  for(int i=0;i<8;i++){SetDlgItemTextW(d,310+i,names[i]);SendDlgItemMessageW(d,310+i,EM_SETLIMITTEXT,24,0);}
  seat_fields(d);return TRUE;
 }
 if(m==WM_COMMAND){
  if(LOWORD(w)==300 && HIWORD(w)==CBN_SELCHANGE){seat_fields(d);return TRUE;}
  if(LOWORD(w)==IDCANCEL){EndDialog(d,0);return TRUE;}
  if(LOWORD(w)==IDOK){
   int n=counts[selected(d,300)];wchar_t fresh[8][25];
   for(int i=0;i<n;i++){
    GetDlgItemTextW(d,310+i,fresh[i],25);
    if(!fresh[i][wcsspn(fresh[i],L" \t")]){MessageBoxW(d,L"Enter a name for each active seat.",L"Players",MB_OK);SetFocus(GetDlgItem(d,310+i));return TRUE;}
   }
   if(n!=count && MessageBoxW(d,L"Changing the number of seats starts a new match. Continue?",L"Change players",MB_OKCANCEL)!=IDOK)return TRUE;
   for(int i=0;i<n;i++)lstrcpyW(names[i],fresh[i]);
   if(count!=n){count=n;restart();}preferences(1);EndDialog(d,1);return TRUE;
  }
 }
 return FALSE;
}
static INT_PTR CALLBACK bidding(HWND d,UINT m,WPARAM w,LPARAM l){
 (void)l;
 if(m==WM_INITDIALOG){
  if(count==4)option(d,330,game.offers<4?L"Order up":L"Call trump",1);
  else{
   for(int i=game.bid+1;i<=game.size;i++){
    wchar_t s[26];swprintf(s,LEN(s),L"%d trick%ls",i,i==1?L"":L"s");option(d,330,s,i);
   }
   option(d,330,L"Best",game.size+1);ShowWindow(GetDlgItem(d,332),SW_HIDE);
  }
  for(int t=0;t<(count==4?4:6);t++){
   if(count==4 && ((game.offers<4)!=(t==game.up/6)))continue;
   option(d,331,suits[t],t);
  }
  SendDlgItemMessageW(d,330,CB_SETCURSEL,0,0);SendDlgItemMessageW(d,331,CB_SETCURSEL,0,0);return TRUE;
 }
 if(m==WM_COMMAND){
  if(LOWORD(w)==IDCANCEL){EndDialog(d,0);return TRUE;}
  if(LOWORD(w)==IDOK){
   int a=(int)SendDlgItemMessageW(d,330,CB_GETITEMDATA,selected(d,330),0);
   int t=(int)SendDlgItemMessageW(d,331,CB_GETITEMDATA,selected(d,331),0);
   if(bid(&game,a,t,IsDlgButtonChecked(d,332)==BST_CHECKED))EndDialog(d,1);
   return TRUE;
  }
 }
 return FALSE;
}
static void help(void){
 const wchar_t *rules=count==4?
 L"Four players form two alternating partnerships. Each gets five cards. Order up the exposed card and the dealer picks it up and discards. After four passes, call another suit. Eight passes give the next dealer a new deal.\n\nThe caller can go alone. The caller’s team needs three tricks for one point. A sweep earns two points, or four alone. If the defenders stop the contract they score two. Play to 10.":
 L"One clockwise auction sets a trick target and a contract. Bid higher or pass. High and Low are no-trump contracts; Low ranks nine highest and ace lowest. The bidder leads. The first of two identical cards wins a tie.\n\nBest ends the auction. Each partner gives the bidder one card and sits out. The bidder discards back to hand size and must sweep. Best adds an eight-point bonus or penalty.\n\nDefenders score tricks taken. Makers score tricks taken on success or lose the target on failure. Reach 54 to win; reaching -54 loses. If both teams cross 54, the bidder’s team wins.\n\nSix seats get eight cards each. Seven play four against three with six each and six undealt. Eight play four against four with six each.";
 wchar_t text[1800];swprintf(text,LEN(text),L"%ls\n\nFollow the led suit when possible. In suited play, the jack of trump is highest. The same-color jack is second and belongs to trump.",rules);
 MessageBoxW(window,text,count==4?L"Standard Euchre":L"Bid Euchre",MB_OK);
}
static void command(int id){
 switch(id){
 case 10:if(MessageBoxW(window,L"Start a new match?",L"Euchre",MB_OKCANCEL)==IDOK)restart();break;
 case 11:DialogBoxParamW(app,MAKEINTRESOURCEW(200),window,players,0);break;
 case 12:fast=!fast;CheckMenuItem(GetMenu(window),12,MF_BYCOMMAND|(fast?MF_CHECKED:MF_UNCHECKED));break;
 case 13:help();break;
 case 14:DestroyWindow(window);return;
 case 21:if(game.phase==BID&&!game.turn)bid(&game,0,0,0);break;
 case 20:
  if(game.phase==OVER)restart();
  else if(waiting())deal(&game);
  else if(game.phase==BID&&!game.turn)DialogBoxParamW(app,MAKEINTRESOURCEW(201),window,bidding,0);
  break;
 }
 change();
}
static LRESULT CALLBACK proc(HWND h,UINT m,WPARAM w,LPARAM l){
 switch(m){
 case WM_CREATE:
  window=h;
  go=CreateWindowW(L"BUTTON",L"Make a bid...",WS_CHILD|BS_PUSHBUTTON,0,0,0,0,h,(HMENU)20,app,NULL);
  pass=CreateWindowW(L"BUTTON",L"Pass",WS_CHILD|BS_PUSHBUTTON,0,0,0,0,h,(HMENU)21,app,NULL);
  SendMessageW(go,WM_SETFONT,(WPARAM)GetStockObject(DEFAULT_GUI_FONT),0);
  SendMessageW(pass,WM_SETFONT,(WPARAM)GetStockObject(DEFAULT_GUI_FONT),0);
  restart();change();SetTimer(h,1,90,NULL);return 0;
 case WM_GETMINMAXINFO:((MINMAXINFO*)l)->ptMinTrackSize=(POINT){730,510};return 0;
 case WM_SIZE:if(LOWORD(l)&&HIWORD(l)){layout(&view,LOWORD(l),HIWORD(l));controls();InvalidateRect(h,NULL,FALSE);}return 0;
 case WM_ERASEBKGND:return 1;
 case WM_PAINT:{
  PAINTSTRUCT ps;HDC dc=BeginPaint(h,&ps);
  if(view.width && view.height){
   HDC buffer=CreateCompatibleDC(dc);HBITMAP bmp=CreateCompatibleBitmap(dc,view.width,view.height);
   HGDIOBJ old=SelectObject(buffer,bmp);paint(buffer);BitBlt(dc,0,0,view.width,view.height,buffer,0,0,SRCCOPY);
   SelectObject(buffer,old);DeleteObject(bmp);DeleteDC(buffer);
  }EndPaint(h,&ps);return 0;
 }
 case WM_TIMER:
  if(IsWindowEnabled(h)&&!IsIconic(h)&&(LONG)(GetTickCount()-due)>=0){
   if(game.phase==TRICK){collect(&game);change();}
   else if(!waiting() && game.turn){ai(&game);change();}
  }return 0;
 case WM_COMMAND:command(LOWORD(w));return 0;
 case WM_MOUSEMOVE:{
  int i=hit((short)LOWORD(l),(short)HIWORD(l));if(!allowed(&game,i))i=-1;
  if(i!=hover){hover=i;InvalidateRect(h,NULL,FALSE);}
  if(i>=0)SetCursor(LoadCursorW(NULL,IDC_HAND));return 0;
 }
 case WM_LBUTTONDOWN:{
  int i=hit((short)LOWORD(l),(short)HIWORD(l));if(!game.turn && choose(&game,i))change();return 0;
 }
 case WM_DESTROY:KillTimer(h,1);PostQuitMessage(0);return 0;
 }
 return DefWindowProcW(h,m,w,l);
}
int WINAPI WinMain(HINSTANCE instance,HINSTANCE prev,LPSTR args,int show){
 (void)prev;(void)args;app=instance;preferences(0);
 if(!table_start(app)){MessageBoxW(NULL,L"Could not open the card artwork.",L"Euchre",MB_OK);return 1;}
 WNDCLASSW wc={0};wc.hInstance=app;wc.lpfnWndProc=proc;wc.hCursor=LoadCursorW(NULL,IDC_ARROW);
 wc.hIcon=LoadIconW(app,MAKEINTRESOURCEW(1));wc.lpszClassName=L"EuchreCardTable";
 if(!RegisterClassW(&wc))return 1;
 HMENU menu=CreateMenu(),gm=CreatePopupMenu(),pm=CreatePopupMenu(),hm=CreatePopupMenu();
 AppendMenuW(gm,MF_STRING,10,L"&New match");AppendMenuW(gm,MF_STRING,12,L"&Fast play");AppendMenuW(gm,MF_STRING,14,L"E&xit");
 AppendMenuW(pm,MF_STRING,11,L"&Names and player count...");AppendMenuW(hm,MF_STRING,13,L"&Rules");
 AppendMenuW(menu,MF_POPUP,(UINT_PTR)gm,L"&Game");AppendMenuW(menu,MF_POPUP,(UINT_PTR)pm,L"&Players");AppendMenuW(menu,MF_POPUP,(UINT_PTR)hm,L"&Help");
 RECT r={0,0,960,600};AdjustWindowRect(&r,WS_OVERLAPPEDWINDOW,TRUE);
 HWND h=CreateWindowW(wc.lpszClassName,L"Euchre",WS_OVERLAPPEDWINDOW|WS_CLIPCHILDREN,CW_USEDEFAULT,CW_USEDEFAULT,r.right-r.left,r.bottom-r.top,NULL,menu,app,NULL);
 if(!h)return 1;ShowWindow(h,show);UpdateWindow(h);MSG msg;
 while(GetMessageW(&msg,NULL,0,0)>0){TranslateMessage(&msg);DispatchMessageW(&msg);}
 table_stop();return 0;
}

