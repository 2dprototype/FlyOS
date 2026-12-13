// UI toolkit: theme, input, system bars, widgets, keyboard, notifications, settings.
#include "ui.h"
Config cfg; Theme th; Input in; Note notes_log[8]; int notes_count, unread;
volatile int fg_pid, shell_pid; volatile bool want_recents, want_lock, shade_open;
const char* const ACCENT_NAMES[6]={"Mocha","Tokyo Night","Gruvbox","Nord","Rose Pine","Dracula"};
static u32 anim_t0, toast_until, last_input; static int toast_i;

// ---- settings ----
u32 pin_hash(const char* p){ u32 h=2166136261u; for(int r=0;r<2000;r++) for(const char* s=p;*s;s++) h=(h^(u8)*s^r)*16777619u; return h?h:1; }
struct TP { Col bg,card,text,dim,acc,acc2,danger,ok; Col lbg,lcard,ltext,ldim,lacc,lacc2; };
static const TP TPS[NTHEMES]={
 {0xFF1E1E2E,0xFF2A2B3C,0xFFCDD6F4,0xFFA6ADC8,0xFFCBA6F7,0xFF94E2D5,0xFFF38BA8,0xFFA6E3A1, 0xFFEFF1F5,0xFFFFFFFF,0xFF4C4F69,0xFF6C6F85,0xFF8839EF,0xFF179299},
 {0xFF1A1B26,0xFF24283B,0xFFC0CAF5,0xFF7982A9,0xFF7AA2F7,0xFFBB9AF7,0xFFF7768E,0xFF9ECE6A, 0xFFD5D6DB,0xFFE9E9ED,0xFF343B58,0xFF6C6E75,0xFF34548A,0xFF5A4A78},
 {0xFF282828,0xFF3C3836,0xFFEBDBB2,0xFFA89984,0xFFFE8019,0xFFB8BB26,0xFFFB4934,0xFFB8BB26, 0xFFFBF1C7,0xFFF2E5BC,0xFF3C3836,0xFF7C6F64,0xFFAF3A03,0xFF79740E},
 {0xFF2E3440,0xFF3B4252,0xFFECEFF4,0xFF9AA5B8,0xFF88C0D0,0xFFA3BE8C,0xFFBF616A,0xFFA3BE8C, 0xFFECEFF4,0xFFE5E9F0,0xFF2E3440,0xFF5E6B80,0xFF5E81AC,0xFF4C7A5A},
 {0xFF191724,0xFF26233A,0xFFE0DEF4,0xFF908CAA,0xFFEBBCBA,0xFFC4A7E7,0xFFEB6F92,0xFF9CCFD8, 0xFFFAF4ED,0xFFFFFAF3,0xFF575279,0xFF797593,0xFFD7827E,0xFF907AA9},
 {0xFF282A36,0xFF44475A,0xFFF8F8F2,0xFF9AA3C7,0xFFBD93F9,0xFFFF79C6,0xFFFF5555,0xFF50FA7B, 0xFFF8F8F2,0xFFFFFFFF,0xFF282A36,0xFF6272A4,0xFF7C4DFF,0xFFD6409F}};
void config_apply(){
  const TP& p=TPS[(u32)cfg.accent%NTHEMES];
  if(cfg.dark) th={p.bg,fade(p.card,255),fade(p.text,26),p.text,p.dim,p.acc,p.acc2,p.danger,p.ok,0,p.bg};
  else         th={p.lbg,fade(p.lcard,255),fade(p.ltext,22),p.ltext,p.ldim,p.lacc,p.lacc2,p.danger,p.ok,0,0xFFFFFFFF};
  reg(R_BRIGHT)=cfg.bright; reg(R_TEXTSCALE)=cfg.textscale; reg(R_FONT)=cfg.family;
  radio_apply();
}
void config_save(){
  if(!fs_write("/sd/settings.cfg",(const char*)&cfg,sizeof cfg)) fs_write("/etc/settings.cfg",(const char*)&cfg,sizeof cfg);
}
void config_load(){
  Config c; const u32 MAGIC=0x46593302;
  if((fs_read("/sd/settings.cfg",(char*)&c,sizeof c)==sizeof c||fs_read("/etc/settings.cfg",(char*)&c,sizeof c)==sizeof c)&&c.magic==MAGIC) cfg=c;
  else cfg={MAGIC,1,0,3,0,100,100,0,1,420,0,120,0,0,0,1};
  config_apply();
}

// ---- notifications and sound ----
void beep(int hz,int ms){ if(cfg.sound&&!cfg.dnd) reg(R_BEEP)=((u32)hz<<16)|ms; }
void notify(const char* title,const char* body){
  Lock l; for(int i=7;i>0;i--) notes_log[i]=notes_log[i-1];
  str_cpy(notes_log[0].title,title,24); str_cpy(notes_log[0].body,body,64); notes_log[0].minute=rtc()/60;
  if(notes_count<8) notes_count++; unread++;
  if(!cfg.dnd){ toast_until=millis()+3000; toast_i=0; beep(880,90); }
}
void clock_str(char* o,int m){ Str s; s.d(m/60%24,2).c(':').d(m%60,2); str_cpy(o,s.b,8); }

// ---- input ----
static int down_x,down_y,last_y; static bool pressed,moved;
bool hit(int x,int y,int w,int h){ return in.tap&&in.x>=x&&in.x<x+w&&in.y>=y&&in.y<y+h; }
static void read_input(){
  in.tap=in.back=in.enter=false; in.scroll=0; in.key=0; in.nchars=0; in.chars[0]=0;
  for(;;){
    u32 e=reg(R_INPUT); if(!e) break;
    last_input=millis(); int type=e>>24; u32 v=e&0xFFFFFF;
    if(type==EV_DOWN||type==EV_MOVE||type==EV_UP){
      int x=v&0xFFF, y=v>>12; in.px=x; in.py=y;
      if(type==EV_DOWN){ pressed=true; moved=false; down_x=x; down_y=last_y=y; }
      else if(pressed){
        if(x-down_x>8||down_x-x>8||y-down_y>8||down_y-y>8) moved=true;
        if(moved) in.scroll+=y-last_y; last_y=y;
        if(type==EV_UP){ pressed=false; if(!moved){ in.tap=true; in.x=down_x; in.y=down_y; break; } } } }
    else if(type==EV_WHEEL) in.scroll+=(int)(e<<8)>>8;
    else if(type==EV_BACK){ in.back=true; break; }
    else if(type==EV_KEY){
      if(v>=32&&v<127){ if(in.nchars<23){ in.chars[in.nchars++]=v; in.chars[in.nchars]=0; } if(in.nchars==23) break; continue; }
      if(v>127&&v<K_UP) continue;          // text entry is ASCII
      in.key=v; if(v==K_ENTER) in.enter=true; break; }
  }
  in.down=pressed;
}
void ui_reset(){ while(reg(R_INPUT)){} pressed=false; in={}; anim_t0=millis(); last_input=millis(); }
void go_home(){
  if(task_pid()==shell_pid) return;
  watchdog_watch(0); fg_pid=shell_pid;
  while(fg_pid!=task_pid()) task_sleep(30);
  ui_reset();
}

// ---- system bars ----
// Smart status bar. Every item reports its width, then items are dropped in a fixed order of importance until
// the row fits: network name, battery %, Bluetooth, alarm, quiet, airplane, notification count. The clock, the
// network icon and the battery icon are never dropped, so nothing can overlap at any screen width.
enum { SB_LABEL, SB_PCT, SB_BT, SB_ALARM, SB_DND, SB_AIR, SB_NOTE, SB_COUNT };
static void status_bar(){
  int W=SW(), pad=W<330?8:16, gap=W<330?6:9, cy=15;
  char t[8]; clock_str(t,rtc()/60); int cw=g_measure(t,14,FACE_BOLD);
  g_text(pad+2,7,t,14,th.text,FACE_BOLD);
  bool batt=netst.bat>=0; Col bc=batt&&netst.bat<=15&&!netst.chg?th.danger:th.text;
  Str pct; if(batt) pct.d(netst.bat).c('%'); else pct.s("AC");
  int pw=g_measure(pct.b,12,FACE_UI);
  Str cnt; int nn=unread?unread:0; if(nn>9) cnt.s("9+"); else if(nn) cnt.d(nn);
  bool airOn=cfg.airplane!=0, btOn=cfg.bt&&netst.btpresent>0&&!airOn;
  bool want[SB_COUNT]={false,true,btOn,cfg.alarm_on!=0,cfg.dnd!=0,airOn,unread>0};
  const char* label=netst.type==1?netst.name:netst.type==2?"Ethernet":airOn?"Airplane":"Offline";
  int lw=g_measure(label,12,FACE_UI); if(lw>W/3) lw=W/3;
  int netw=16, batw=22, notew=14+(cnt.n?g_measure(cnt.b,11,FACE_BOLD)+2:0);
  int avail=W-2*pad-cw-14;                                   // room for everything right of the clock
  auto need=[&](const bool* on)->int{ int n=netw+gap+batw; if(on[SB_PCT]) n+=pw+4;
    if(on[SB_BT]) n+=14+gap; if(on[SB_ALARM]) n+=13+gap; if(on[SB_DND]) n+=13+gap; if(on[SB_AIR]) n+=14+gap; if(on[SB_NOTE]) n+=notew+gap; return n; };
  static const int DROP[]={SB_PCT,SB_BT,SB_ALARM,SB_DND,SB_AIR,SB_NOTE};
  for(int i=0;i<6&&need(want)>avail;i++) want[DROP[i]]=false;
  int r=W-pad;
  // battery (drawn, so the level is exact)
  if(want[SB_PCT]){ r-=pw; g_text(r,8,pct.b,12,bc,FACE_UI); r-=4; }
  r-=batw; g_rect(r,10,19,10,3,fade(bc,150)); g_rect(r+1,11,17,8,2,th.bg); g_rect(r+19,13,2,4,1,fade(bc,150));
  int fill=batt?netst.bat*15/100:15; if(fill<1) fill=1; g_rect(r+2,12,fill,6,1,bc);
  if(netst.chg) icon_n("lightning-charge-fill",r+9,15,9,batt?th.bg:th.text);
  r-=gap+netw; int nx=r+netw/2;
  const char* ni=airOn||netst.type==0?"wifi-off":netst.type==2?"ethernet":netst.sig>66?"wifi":netst.sig>33?"wifi-2":"wifi-1";
  icon_n(ni,nx,cy,15,netst.type==0||airOn?th.danger:th.text); r-=gap;
  if(want[SB_AIR]){ r-=14; icon_n("airplane-fill",r+7,cy,13,th.text); r-=gap; }
  if(want[SB_DND]){ r-=13; icon_n("moon-fill",r+6,cy,12,th.text); r-=gap; }
  if(want[SB_ALARM]){ r-=13; icon_n("alarm-fill",r+6,cy,12,th.text); r-=gap; }
  if(want[SB_BT]){ r-=14; icon_n("bluetooth",r+7,cy,13,th.text); r-=gap; }
  if(want[SB_NOTE]){ r-=notew; icon_n("bell-fill",r+6,cy,12,th.accent); if(cnt.n) g_text(r+14,8,cnt.b,11,th.accent,FACE_BOLD); r-=gap; }
  // network name fills whatever is left between the clock and the icons, and shortens with an ellipsis
  int lx=pad+2+cw+gap+2, room=r-lx; if(room>=44){ if(lw>room) lw=room; g_text(lx,8,label,12,netst.type?th.dim:th.danger,FACE_UI,lw); }
}
static bool titlebar;
static void nav_bar(){
  int W=SW(),H=SH(), y=H-44;
  g_rect(0,y,W,44,0,fade(th.bg,200));
  icon(I_BACK,W/2-80,y+22,18,th.text); icon(I_HOME,W/2,y+22,20,th.text); icon(I_RECENTS,W/2+80,y+22,17,th.text);
}
bool frame(){
  g_layer(0,256);
  if((i32)(toast_until-millis())>0&&notes_count){
    int W=SW(), w=W-24>420?420:W-24, x=(W-w)/2;
    g_rect(x,34,w,56,20,th.card);
    g_disc(x+28,62,16,th.accent); icon(I_BELL,x+28,62,17,th.onacc);
    g_text(x+54,42,notes_log[toast_i].title,13,th.text,FACE_BOLD,w-66);
    g_text(x+54,62,notes_log[toast_i].body,12,th.dim,FACE_UI,w-66);
  }
  nav_bar();
  gpu(GC_PRESENT);
  task_sleep(33-millis()%33); watchdog_feed();
  read_input();
  if(ringing==1){ ringing=2; call_screen(caller,true); ringing=0; ui_reset(); }
  if(alarm_ring){ int k=alarm_ring; alarm_ring=0; message(k==1?"Alarm":"Timer",k==1?"Time to get up.":"Your timer has finished."); }
  bool shell=task_pid()==shell_pid;
  int H=SH(), W=SW();
  if(in.tap&&in.y>=H-44){                                  // nav bar
    in.tap=false;
    if(in.x<W/2-45) in.back=true; else if(in.x<W/2+45) in.key=K_HOME; else in.key=K_RECENTS;
  }
  if(titlebar&&in.tap&&in.y>=30&&in.y<72&&in.x<52){ in.tap=false; in.back=true; }
  titlebar=false;
  if(in.tap&&in.y<30){ in.tap=false; shade_open=true; if(!shell) go_home(); }
  if(!shell&&(in.key==K_HOME||in.key==K_RECENTS)){ want_recents=in.key==K_RECENTS; in.key=0; go_home(); }
  if(!shell&&cfg.autolock&&millis()-last_input>(u32)cfg.autolock*1000){ want_lock=true; go_home(); }
  if(shell&&cfg.autolock&&millis()-last_input>(u32)cfg.autolock*1000) want_lock=true;
  if(in.tap||in.key||in.nchars) toast_until=0;
  return !in.back;
}

// ---- widgets ----
int bottom(){ return SH()-44; }
int page(const char* title){
  g_layer(0,256); g_noclip(); g_wall(cfg.wall%NWALLS,th.bg,th.accent,th.accent2); status_bar();
  u32 t=millis()-anim_t0; if(t<200){ int r=200-t; g_layer(r*r/2200,256-r); }
  if(!title) return 32;
  int W=SW(); titlebar=true;
  icon(I_BACK,26,52,20,th.text);
  g_text(52,38,title,22,th.text,FACE_BOLD,W-70);
  return 80;
}
void card(int x,int y,int w,int h){ g_rect(x,y,w,h,h<70?h/2<20?h/2:20:20,th.card); }
bool button(int x,int y,int w,int h,const char* label,bool primary,int ic){
  bool over=in.down&&in.px>=x&&in.px<x+w&&in.py>=y&&in.py<y+h;
  int r=h/2;
  g_rect(x,y,w,h,r,primary?th.accent:th.card);
  if(over) g_rect(x,y,w,h,r,th.card2);
  Col c=primary?th.onacc:th.text; int tw=*label?g_measure(label,14,FACE_BOLD):0;
  if(ic>=0){ if(*label){ icon(ic,x+w/2-tw/2-11,y+h/2,17,c); g_text(x+w/2-tw/2+3,y+h/2-9,label,14,c,FACE_BOLD,w-30); } else icon(ic,x+w/2,y+h/2,19,c); }
  else g_center(x+w/2,y+h/2-9,label,14,c,FACE_BOLD,w-8);
  return hit(x,y,w,h);
}
bool icon_button(int cx,int cy,int ic,bool filled){
  g_disc(cx,cy,18,filled?th.accent:th.card); icon(ic,cx,cy,18,filled?th.onacc:th.text);
  return hit(cx-22,cy-22,44,44);
}
int chips(int y,const char* const* names,int n,int cur){
  int x=16,w=(SW()-32)/n; g_rect(x,y,w*n,34,17,th.card);
  for(int i=0;i<n;i++){
    if(i==cur) g_rect(x+i*w+3,y+3,w-6,28,14,th.accent);
    g_center(x+i*w+w/2,y+8,names[i],SW()<300?11:13,i==cur?th.onacc:th.dim,FACE_BOLD,w-6);
    if(hit(x+i*w,y,w,34)) cur=i; }
  if(in.key==K_TAB) cur=(cur+1)%n;
  return cur;
}
int list(List& l,int y0,int y1,int n,row_fn fn,void* ctx,const char* empty){
  const int RH=58; int W=SW(), view=y1-y0, max=n*RH-view; if(max<0) max=0;
  l.scroll-=in.scroll;
  if(n&&in.key==K_DOWN) l.sel=(l.sel+1)%n; if(n&&in.key==K_UP) l.sel=l.sel<=0?n-1:l.sel-1;
  if(in.key==K_DOWN||in.key==K_UP){ if(l.sel*RH<l.scroll) l.scroll=l.sel*RH; if((l.sel+1)*RH>l.scroll+view) l.scroll=(l.sel+1)*RH-view; }
  if(l.scroll>max) l.scroll=max; if(l.scroll<0) l.scroll=0;
  if(!n){ g_center(W/2,y0+40,empty,14,th.dim); return -1; }
  int got=-1; g_clip(0,y0,W,view);
  for(int i=l.scroll/RH;i<n&&i*RH-l.scroll<view;i++){
    int y=y0+i*RH-l.scroll; Row r=fn(i,ctx);
    card(12,y+3,W-24,RH-6); if(i==l.sel) g_rect(12,y+3,W-24,RH-6,12,fade(th.accent,70));
    int tx=28;
    if(r.icon>=0||r.iname){ g_disc(39,y+29,18,fade(th.accent,60)); if(r.iname) icon_n(r.iname,39,y+29,17,th.accent); else icon(r.icon,39,y+29,17,th.accent); tx=70; }
    int vw=r.value?g_measure(r.value,13)+12:0;
    g_text(tx,r.sub?y+10:y+20,r.title,15,th.text,FACE_UI,W-tx-28-vw);
    if(r.sub) g_text(tx,y+31,r.sub,12,th.dim,FACE_UI,W-tx-28-vw);
    if(r.value) g_text(W-16-vw,y+21,r.value,13,th.accent2,FACE_UI);
    if(hit(12,y>y0?y:y0,W-24,(y+RH<y1?y+RH:y1)-(y>y0?y:y0))) got=i;
  }
  g_noclip();
  if(in.enter&&l.sel>=0&&l.sel<n) got=l.sel;
  if(got>=0) l.sel=got;
  return got;
}
struct MenuCtx { const char* const* items; const int* icons; };
static Row menu_row(int i,void* c){ MenuCtx& m=*(MenuCtx*)c; return {m.items[i],0,0,m.icons?m.icons[i]:-1}; }
int menu(const char* title,const char* const* items,int n,const int* icons){
  MenuCtx m={items,icons}; List l; ui_reset();
  for(;;){ int top=page(title); int got=list(l,top,bottom(),n,menu_row,&m); if(got>=0){ ui_reset(); return got; } if(!frame()){ ui_reset(); return -1; } }
}
void text_block(const char* s,int x,int y,int w,int size,Col c,int& endy,int maxlines,int face){
  char line[96]; int lines=0, lh=size*3/2;
  while(*s&&lines<maxlines){
    int n=0; line[0]=0;
    for(;;){                                    // add whole words while they fit
      int e=0; while(s[e]==' ') e++; while(s[e]&&s[e]!=' '&&s[e]!='\n') e++;
      int m=n; for(int i=0;i<e&&m<95;i++) line[m++]=s[i]; line[m]=0;
      if(g_measure(line,size,face)>w){
        if(n){ line[n]=0; while(*s==' ') s++; break; }
        while(m>1&&g_measure(line,size,face)>w) line[--m]=0;      // one word wider than the line: split it
        s+=m; n=m; break; }
      s+=m-n; n=m;
      if(!*s||n>=95) break;
      if(*s=='\n'){ s++; break; }
    }
    if(y>-lh&&y<SH()) g_text(x,y,line,size,c,face);
    y+=lh; lines++;
  }
  endy=y;
}
void message(const char* title,const char* text){
  ui_reset(); beep(660,60);
  for(;;){
    int top=page(title), end, W=SW();
    card(12,top,W-24,bottom()-top-70); text_block(text,28,top+16,W-56,15,th.text,end,(bottom()-top-100)/22);
    if(button(16,bottom()-58,W-32,46,"OK",true)||in.enter) break;
    if(!frame()) break;
  }
  ui_reset();
}
bool confirm(const char* title,const char* text){
  ui_reset(); bool ok=false;
  for(;;){
    int top=page(title), end, W=SW(); card(12,top,W-24,130); text_block(text,28,top+18,W-56,15,th.text,end,4);
    if(button(16,top+146,(W-42)/2,46,"Cancel")) break;
    if(button(26+(W-42)/2,top+146,(W-42)/2,46,"Confirm",true)||in.enter){ ok=true; break; }
    if(!frame()) break;
  }
  ui_reset(); return ok;
}
// ---- on-screen keyboard (the physical keyboard works too) ----
static int kb_shift,kb_sym;
int keyboard_height(){ return SH()<500?150:206; }
static bool key_cap(int x,int y,int w,int h,const char* s,bool strong){
  bool over=in.down&&in.px>=x&&in.px<x+w&&in.py>=y&&in.py<y+h;
  g_rect(x+3,y+3,w-6,h-6,12,over||strong?th.accent:th.card);
  g_center(x+w/2,y+h/2-10,s,15,over||strong?th.onacc:th.text);
  return hit(x,y,w,h);
}
bool keyboard(char* b,int cap,int y,bool newline){
  static const char* const R[2][3]={{"qwertyuiop","asdfghjkl","zxcvbnm"},{"1234567890","-/:;()$&@","_.,?!'\""}};
  int W=SW(), kw=W/10, kh=keyboard_height()/4, n=str_len(b); bool ed=false;
  auto put=[&](char c){ if(n<cap-1){ b[n++]=c; b[n]=0; ed=true; } };
  for(int r=0;r<3;r++){
    const char* row=R[kb_sym][r]; int len=str_len(row), x=(W-len*kw)/2; if(r==2) x=(W-len*kw)/2;
    for(int i=0;i<len;i++){ char c=row[i]; if(kb_shift&&c>='a'&&c<='z') c-=32; char s[2]={c,0};
      if(key_cap(x+i*kw,y+r*kh,kw,kh,s,false)){ put(c); kb_shift=0; } } }
  int side=(W-7*kw)/2;
  if(key_cap(0,y+2*kh,side,kh,kb_sym?"#":"^",kb_shift)) kb_shift^=1;
  if(key_cap(W-side,y+2*kh,side,kh,"<x",false)&&n){ b[--n]=0; ed=true; }
  if(key_cap(0,y+3*kh,kw*2,kh,kb_sym?"abc":"123",false)) kb_sym^=1;
  if(key_cap(kw*2,y+3*kh,kw,kh,"#",false)) put('#');
  if(key_cap(kw*3,y+3*kh,W-kw*6,kh,"space",false)) put(' ');
  if(key_cap(W-kw*3,y+3*kh,kw,kh,".",false)) put('.');
  if(newline&&key_cap(W-kw*2,y+3*kh,kw*2,kh,"return",false)) put('\n');
  for(int i=0;i<in.nchars;i++) put(in.chars[i]);
  if(in.key==K_BACKSPACE&&n){ b[--n]=0; ed=true; }
  if(newline&&in.enter) put('\n');
  return ed;
}
bool prompt(const char* title,char* out,int cap,int mode){
  ui_reset(); kb_sym=0; kb_shift=0;
  for(;;){
    int top=page(title), W=SW(), n=str_len(out);
    card(12,top,W-24,54);
    char shown[128]; int k=0; for(int i=n>100?n-100:0;i<n;i++) shown[k++]=mode==2?'*':out[i]; shown[k]=0;
    const char* v=shown; while(*v&&g_measure(v,20)>W-60) v++;
    g_text(26,top+14,v,20,th.text); g_rect(27+g_measure(v,20),top+15,2,24,1,th.accent);
    bool done=false;
    if(mode){                                            // number pad
      int y=top+66, bw=(W-48)/3, bh=(bottom()-y-64)/4; if(bh>62) bh=62;
      for(int i=0;i<12;i++){ char c="123456789*0#"[i]; char s[2]={c,0};
        if(button(16+(i%3)*(bw+8),y+(i/3)*bh+3,bw,bh-6,s)&&n<cap-1){ out[n++]=c; out[n]=0; beep(500+i*40,35); } }
      int by=y+4*bh+8;
      if(button(16,by,bw,46,"",false,I_BKSP)&&n) out[--n]=0;
      done=button(24+bw,by,2*bw+8,46,"Done",true,I_CHECK);
      for(int i=0;i<in.nchars;i++) if(((in.chars[i]>='0'&&in.chars[i]<='9')||in.chars[i]=='*'||in.chars[i]=='#'||in.chars[i]=='+')&&n<cap-1){ out[n++]=in.chars[i]; out[n]=0; }
      if(in.key==K_BACKSPACE&&n) out[--n]=0;
    } else {
      int y=bottom()-keyboard_height();
      done=button(16,y-52,W-32,44,"Done",true,I_CHECK);
      keyboard(out,cap,y,false);
    }
    if(done||in.enter){ ui_reset(); return true; }
    if(!frame()){ ui_reset(); return false; }
  }
}
