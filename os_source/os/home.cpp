// The shell: home honeycomb, app switching, notification shade, recents and lock screen.
#include "ui.h"
struct App { const char* name; void (*fn)(); int icon; Col a,b; const char* iname=0; };
static const App APPS[]={
  {"Phone",app_phone,I_PHONE,0xFF2BD99F,0xFF0E8F77},{"Messages",app_messages,I_CHAT,0xFF5AA9FF,0xFF3656D9},{"Contacts",app_contacts,I_USER,0xFFFFB45C,0xFFE0673A},
  {"Web",app_web,I_GLOBE,0xFF49D6E9,0xFF1F7FB8},{"Files",app_files,I_FOLDER,0xFFFFD05A,0xFFD98A12},{"Music",app_music,I_NOTE,0xFFFF6FB1,0xFF7B3FD6,"music-note-beamed"},{"Notes",app_notes,I_NOTE,0xFFFF8FA8,0xFFD93F6E},{"Terminal",app_terminal,I_TERM,0xFF4A4670,0xFF1C1936},
  {"Calculator",app_calc,I_CALC,0xFF9D7BFF,0xFF5B3CD6},{"Clock",app_clock,I_CLOCK,0xFFFF7A6B,0xFFD0343F},{"Calendar",app_calendar,I_CAL,0xFFC07BF5,0xFF7B35BE},
  {"Paint",app_paint,I_BRUSH,0xFFFF9A6B,0xFFE0447A},{"Fly Snack",app_game,I_GAME,0xFF9BDB4D,0xFF3F9142},{"3D Studio",app_studio,I_CUBE,0xFF7C8CFF,0xFF2EC4C6},{"Monitor",app_monitor,I_PULSE,0xFF3DDC97,0xFF1B6F8A},
  {"Settings",app_settings,I_GEAR,0xFF8E8AB5,0xFF4C4973}};
static const int NAPPS=sizeof APPS/sizeof APPS[0];
struct Running { int app,pid; u32 used; };
static Running running[5];
static void app_main(void* a){ ui_reset(); ((const App*)a)->fn(); }

static void show(int slot){
  Running& r=running[slot]; r.used=millis(); want_recents=false;
  fg_pid=r.pid; watchdog_watch(r.pid);
  while(fg_pid==r.pid&&task_alive(r.pid)) task_sleep(20);
  watchdog_watch(0); fg_pid=shell_pid;
  if(!task_alive(r.pid)){ r.pid=0; if(task_crashed()) notify(APPS[r.app].name,"The app crashed or froze and was closed."); }
  ui_reset();
}
static void launch(int app){
  for(int i=0;i<5;i++) if(running[i].pid&&running[i].app==app&&task_alive(running[i].pid)){ show(i); return; }
  int slot=0; for(int i=0;i<5;i++){ if(!running[i].pid||!task_alive(running[i].pid)){ slot=i; break; } if(running[i].used<running[slot].used) slot=i; }
  if(running[slot].pid) task_kill(running[slot].pid);              // oldest app makes room
  running[slot].pid=0; task_crashed();
  Str s; s.s("launch ").s(APPS[app].name); klog(s.b);
  int pid=task_spawn(APPS[app].name,app_main,(void*)&APPS[app],str_eq(APPS[app].name,"Web")?196608:32768);
  if(pid<0){ notify("Low memory","Close an app and try again."); return; }
  running[slot]={app,pid,0}; show(slot);
}

int ws_state(int i){ if(i<0||i>4) return 0; Running& r=running[i]; if(!r.pid||!task_alive(r.pid)) return 0; return fg_pid==r.pid?2:1; }
static bool app_running(int app){ for(int i=0;i<5;i++) if(running[i].pid&&running[i].app==app&&task_alive(running[i].pid)) return true; return false; }
static void squircle(int x,int y,int s,const App& a,bool ring){
  if(ring) g_rect(x-4,y-4,s+8,s+8,s/2+4,th.card2);
  g_rect(x,y,s,s,s/2,a.b); if(a.iname) icon_n(a.iname,x+s/2,y+s/2,s*11/20,0xFFFFFFFF); else iconf(a.icon,x+s/2,y+s/2,s*11/20,0xFFFFFFFF); }
static const char* const MONTHS[12]={"January","February","March","April","May","June","July","August","September","October","November","December"};
static const char* const DAYS[7]={"Sunday","Monday","Tuesday","Wednesday","Thursday","Friday","Saturday"};
static void date_str(char* out){
  u32 d=reg(R_DATE); int y=d/10000,m=d/100%100,day=d%100; static const int t[12]={0,3,2,5,0,3,5,1,4,6,2,4};
  int yy=y-(m<3), w=(yy+yy/4-yy/100+yy/400+t[m-1]+day)%7;
  Str s; s.s(DAYS[w]).s(", ").d(day).c(' ').s(MONTHS[m-1]); str_cpy(out,s.b,40);
}

void lockscreen(){
  char pin[12]=""; bool entering=false; const char* hint="Tap to unlock"; ui_reset();
  for(;;){
    int W=SW(),H=SH(); g_layer(0,256); g_noclip(); g_wall(cfg.wall%NWALLS,th.bg,th.accent,th.accent2);
    char t[8],d[40]; clock_str(t,rtc()/60); date_str(d);
    if(!entering){
      icon(I_LOCK,W/2,H/9,22,th.text);
      g_center(W/2,H/6,t,W<300?64:88,th.text,FACE_LIGHT); g_center(W/2,H/6+(W<300?88:118),d,16,th.dim);
      if(unread){ Str s; s.d(unread).s(" new notification").s(unread>1?"s":""); card(W/2-110,H*3/5,220,44); g_center(W/2,H*3/5+12,s.b,14,th.text); }
      g_center(W/2,H-90,hint,14,th.dim);
      if(in.tap||in.enter||in.nchars){ if(!cfg.pinhash) break; entering=true; ui_reset(); }
    } else {
      int bw=(W-64)/3; if(bw>100) bw=100; int bh=H<500?38:58, x0=(W-bw*3-16)/2, y0=H-44-4*bh-16;
      g_center(W/2,y0-84,"Enter PIN",18,th.text,FACE_BOLD);
      int n=str_len(pin); for(int i=0;i<n;i++) g_disc(W/2-(n-1)*9+i*18,y0-36,6,th.accent);
      for(int i=0;i<12;i++){ const char* k[12]={"1","2","3","4","5","6","7","8","9","<","0","OK"};
        if(button(x0+(i%3)*(bw+8),y0+(i/3)*bh+2,bw,bh-6,k[i])){ if(i==9){ if(n) pin[n-1]=0; } else if(i==11) in.enter=true; else if(n<8){ pin[n]=k[i][0]; pin[n+1]=0; } } }
      for(int i=0;i<in.nchars;i++){ int m=str_len(pin); if(in.chars[i]>='0'&&in.chars[i]<='9'&&m<8){ pin[m]=in.chars[i]; pin[m+1]=0; } }
      if(in.key==K_BACKSPACE&&*pin) pin[str_len(pin)-1]=0;
      if(in.enter){ if(pin_hash(pin)==cfg.pinhash) break; pin[0]=0; hint="Wrong PIN. Try again."; beep(220,200); entering=false; task_sleep(600); ui_reset(); }
    }
    bool keep=frame(); if(!keep) entering=false; shade_open=false; want_lock=false; in.key=0;
  }
  shade_open=false; want_lock=false; ui_reset();
}

static const char* tile_iname;
static void tile(int x,int y,int w,int h,int ic,const char* l1,const char* l2,bool on,bool dis){
  g_rect(x,y,w,h,22,on?th.accent:th.card);
  Col c=on?th.onacc:dis?fade(th.dim,150):th.text; if(tile_iname){ icon_n(tile_iname,x+w/2,y+h/2-9,20,c); tile_iname=0; } else icon(ic,x+w/2,y+h/2-9,20,c);
  g_center(x+w/2,y+h-26,l1,11,c,FACE_BOLD,w-6); g_center(x+w/2,y+h-13,l2,10,on?th.onacc:th.dim,FACE_UI,w-6); }
void net_details(){
  Str s; if(netst.type==0) s.s("No network.\nConnect this computer to Wi-Fi or Ethernet. Calls, SMS and Web need it.");
  else { s.s(netst.type==1?"Wi-Fi: ":"Ethernet: ").s(netst.name).s("\nIP: ").s(netst.ip); if(netst.type==1) s.s("\nSignal: ").d(netst.sig).c('%'); }
  s.s("\n\nMy number: ").s(netst.number).s("\nOther handsets online: ").d(netst.peers).s("\nTest line: 600");
  message("Network",s.b); }
static void shade(){
  ui_reset(); shade_open=false; unread=0;
  for(;;){
    int W=SW(),H=SH(); g_layer(0,256); g_noclip(); g_wall(cfg.wall%NWALLS,th.bg,th.accent,th.accent2);
    g_rect(0,0,W,H,0,fade(th.bg,170));
    char t[8],d[40]; clock_str(t,rtc()/60); date_str(d); g_text(20,40,t,34,th.text,FACE_LIGHT); g_text(20,86,d,13,th.dim);
    if(icon_button(W-38,66,I_CLOSE)) break;
    int gap=8, tw=(W-24-gap*3)/4, th_=66, y0=112;
    const char* nl=netst.type==1?netst.name:netst.type==2?"LAN":"Offline"; Str sg; if(netst.type==1) sg.d(netst.sig).c('%'); else sg.s(netst.type==2?"wired":"no signal");
    Str ph; ph.d(netst.peers).s(" online");
    tile(12,y0,tw,th_,I_GLOBE,nl,sg.b,netst.type!=0,false);
    tile(12+(tw+gap),y0,tw,th_,I_PHONE,"Phone",ph.b,netst.type!=0,false);
    tile(12+(tw+gap)*2,y0,tw,th_,I_PULSE,"Bluetooth",netst.btpresent>0?(cfg.bt&&!cfg.airplane?"on":"off"):"no adapter",cfg.bt&&!cfg.airplane&&netst.btpresent>0,netst.btpresent<=0);
    tile(12+(tw+gap)*3,y0,tw,th_,I_MOON,"Dark",cfg.dark?"on":"off",cfg.dark!=0,false);
    int y1=y0+th_+gap;
    tile(12,y1,tw,th_,I_BELL,"Quiet",cfg.dnd?"on":"off",cfg.dnd!=0,false);
    tile(12+(tw+gap),y1,tw,th_,I_BRUSH,"Theme",ACCENT_NAMES[cfg.accent%NTHEMES],false,false);
    tile(12+(tw+gap)*2,y1,tw,th_,I_LOCK,"Lock","",false,false);
    tile(12+(tw+gap)*3,y1,tw,th_,I_POWER,"Power","",false,false);
    for(int i=0;i<8;i++){ int cx=12+(tw+gap)*(i%4), cy=i<4?y0:y1; if(hit(cx,cy,tw,th_)){
      if(i==0){ wifi_screen(); return; } if(i==1){ net_details(); }
      if(i==2&&netst.btpresent>0){ cfg.bt^=1; config_save(); radio_apply(); }
      if(i==3){ cfg.dark^=1; config_apply(); config_save(); } if(i==4){ cfg.dnd^=1; config_save(); }
      if(i==5){ cfg.accent=(cfg.accent+1)%NTHEMES; config_apply(); config_save(); }
      if(i==6){ want_lock=true; return; }
      if(i==7){ const char* it[2]={"Restart","Shut down"}; int a=menu("Power",it,2); if(a==0) reg(R_POWER)=2; if(a==1) reg(R_POWER)=1; } } }
    int y2=y1+th_+gap; tile_iname="airplane-fill"; tile(12,y2,tw,th_,I_SEND,"Airplane",cfg.airplane?"on":"off",cfg.airplane!=0,false);
    if(hit(12,y2,tw,th_)){ cfg.airplane^=1; config_save(); radio_apply(); }
    int y=y2+th_+16;
    if(music_active()){ music_media_card(12,y,W-24); y+=60; }
    card(12,y,W-24,44); g_text(26,y+6,"Brightness",12,th.dim);
    int sx=26, sw=W-52, sy=y+28;
    g_rect(sx,sy-3,sw,6,3,th.card2); g_rect(sx,sy-3,sw*(cfg.bright-20)/80,6,3,th.accent); g_disc(sx+sw*(cfg.bright-20)/80,sy,8,th.text);
    static bool sliding;
    if(in.down&&in.py>y&&in.py<y+44){ sliding=true; int v=20+(in.px-sx)*80/sw; cfg.bright=v<20?20:v>100?100:v; config_apply(); }
    else if(sliding&&!in.down){ sliding=false; config_save(); }
    y+=56; g_text(20,y,"Notifications",13,th.dim);
    if(notes_count&&button(W-92,y-8,76,30,"Clear")) notes_count=0;
    y+=28;
    if(!notes_count) g_center(W/2,y+16,"All caught up",13,th.dim);
    for(int i=0;i<notes_count&&y+60<bottom();i++,y+=66){
      card(12,y,W-24,60); char tm[8]; clock_str(tm,notes_log[i].minute);
      g_text(28,y+9,notes_log[i].title,14,th.text,FACE_BOLD,W-110); g_text(W-64,y+10,tm,11,th.dim); g_text(28,y+32,notes_log[i].body,12,th.dim,FACE_UI,W-56); }
    if(!frame()||in.key==K_HOME) break;
    shade_open=false; unread=0; if(want_lock) return;
  }
  ui_reset();
}

static void recents(){
  ui_reset(); want_recents=false; int sel=-1;
  for(;;){
    int top=page("Open apps"), W=SW(), n=0, pick=-1;
    int y=top;
    for(int i=0;i<5;i++){ Running& r=running[i]; if(!r.pid||!task_alive(r.pid)) continue;
      const App& a=APPS[r.app]; card(12,y,W-24,64); squircle(24,y+12,40,a,false);
      g_text(84,y+14,a.name,16,th.text,FACE_BOLD); Str s; s.s("Paused, task ").d(r.pid); g_text(84,y+36,s.b,12,th.dim);
      if(sel==n) g_rect(12,y,W-24,64,12,fade(th.accent,60));
      if(icon_button(W-44,y+32,I_CLOSE)){ task_kill(r.pid); r.pid=0; }
      else if(hit(12,y,W-80,64)||(in.enter&&sel==n)) pick=i;
      y+=72; n++; }
    if(!n) g_center(W/2,top+40,"No apps are open",15,th.dim);
    else { if(in.key==K_DOWN) sel=(sel+1)%n; if(in.key==K_UP) sel=sel<=0?n-1:sel-1;
      if(button(16,bottom()-56,W-32,44,"Close all",false,I_TRASH)) for(auto& r:running) if(r.pid){ task_kill(r.pid); r.pid=0; } }
    if(pick>=0){ show(pick); return; }
    if(!frame()||in.key==K_HOME||shade_open||want_lock) return;
  }
}

static void fetch_line(int x,int y,const char* k,const char* v,int maxw){ g_text(x,y,k,11,th.accent,FACE_MONO); g_text(x+58,y,v,11,th.text,FACE_MONO,maxw); }
static void neofetch(int x,int y,int w){
  card(x,y,w,152);
  static const int cx[7]={0,-1,1,-2,0,2,0}, cy[7]={0,-1,-1,0,-2,0,2};                 // logo
  for(int i=0;i<7;i++) g_hex(x+48+cx[i]*13,y+70+cy[i]*11,11,i?th.accent:th.accent2,i?th.accent2:th.accent);
  int tx=x+92, mw=w-102; Str u; u.s("user@").s(netst.host); g_text(tx,y+10,u.b,12,th.accent2,FACE_MONO,mw);
  g_rect(tx,y+27,mw>150?150:mw,1,0,th.line);
  Str up; u32 sec=millis()/1000; up.d(sec/60).c('m').d(sec%60,2).c('s');
  Str mem; mem.d((heap_total()-heap_free())/1024).s("K/").d(heap_total()/1024).c('K');
  Str net; if(netst.type==0) net.s("offline"); else { net.s(netst.type==1?"wifi ":"lan ").s(netst.name); if(netst.type==1) net.c(' ').d(netst.sig).c('%'); }
  Str pw; if(netst.bat<0) pw.s("AC power"); else { pw.d(netst.bat).c('%'); if(netst.chg) pw.s(" charging"); }
  int ly=y+34, lh=14;
  fetch_line(tx,ly,"OS","FlyOS 3 rice",mw-58); ly+=lh; fetch_line(tx,ly,"Kernel","flyk i386",mw-58); ly+=lh;
  fetch_line(tx,ly,"Uptime",up.b,mw-58); ly+=lh; fetch_line(tx,ly,"Memory",mem.b,mw-58); ly+=lh;
  fetch_line(tx,ly,"Net",net.b,mw-58); ly+=lh; fetch_line(tx,ly,"Power",pw.b,mw-58); ly+=lh;
  fetch_line(tx,ly,"Theme",ACCENT_NAMES[cfg.accent%NTHEMES],mw-58);
  for(int i=0;i<8;i++){ static const Col pal[8]={0xFFF38BA8,0xFFFAB387,0xFFF9E2AF,0xFFA6E3A1,0xFF94E2D5,0xFF89B4FA,0xFFCBA6F7,0xFFCDD6F4}; g_rect(x+14+i*10,y+136,8,8,2,pal[i]); }
}
static void home(){
  int sel=-1, scroll=0; char query[20]=""; ui_reset();
  static const int PINS[5]={0,1,3,6,14};
  for(;;){
    int W=SW(),H=SH(); page(0);
    bool wide=W>H&&W>=600, small=H<500;
    int hw=wide?W*2/5:W, dockH=small?44:60, dockTop=bottom()-dockH-6;
    char t[8],d[40]; clock_str(t,rtc()/60); date_str(d);
    int cy=36-(wide?0:scroll), big=small?40:58;
    g_clip(0,32,W,dockTop-32);
    g_text(20,cy,t,big,th.text,FACE_LIGHT); g_text(24,cy+big*5/4,d,14,th.dim);
    int ny=cy+big*5/4+28;
    
    int sy=ny, sw=hw-24>380?380:hw-24;
    g_rect(12,sy,sw,40,20,th.card); icon(I_SEARCH,36,sy+20,16,th.dim);
    g_text(56,sy+10,*query?query:"Search apps",15,*query?th.text:th.dim,FACE_UI,sw-70);
    int q=str_len(query); for(int i=0;i<in.nchars&&q<18;i++){ query[q++]=in.chars[i]; query[q]=0; sel=0; }
    if(in.key==K_BACKSPACE&&q) query[--q]=0;
    int match[NAPPS], n=0;
    for(int i=0;i<NAPPS;i++){ const char* s=APPS[i].name; bool ok=!q;
      for(;*s&&!ok;s++){ int k=0; while(query[k]&&(s[k]|32)==(query[k]|32)) k++; ok=!query[k]; }
      if(ok) match[n++]=i; }
    int gx=wide?hw:0, gw=W-gx, IS=small?44:52, cw=IS+24, cols=(gw-8)/cw; if(cols>8) cols=8; if(cols<3) cols=3;
    int rh=IS+30, gy=(wide?44-scroll:sy+60), x0=gx+(gw-cols*cw)/2;
    int pick=-1, lasty=gy, gridbot=gy;
    for(int i=0;i<n;i++){
      int col=i%cols,row=i/cols, x=x0+col*cw+(cw-IS)/2, y=gy+row*rh; const App& a=APPS[match[i]];
      bool over=(in.down&&in.px>=x-6&&in.px<x+IS+6&&in.py>=y-4&&in.py<y+rh-8&&in.py<dockTop)||sel==i;
      squircle(x,y,IS,a,over); g_center(x+IS/2,y+IS+6,a.name,11,th.dim,FACE_UI,cw);
      if(in.tap&&in.y<dockTop&&in.x>=x-6&&in.x<x+IS+6&&in.y>=y-4&&in.y<y+rh-8) pick=match[i];
      if(sel==i) lasty=y; gridbot=y+rh; }
    if(!n) g_center(gx+gw/2,gy,"No match",14,th.dim);
    g_noclip();
    // dock (macOS style): pinned apps, dot = running
    { int ds=small?30:40, dg=small?14:18, dw=5*ds+4*dg+28, dx=(W-dw)/2;
      g_rect(dx,dockTop,dw,dockH,dockH/2,th.card);
      for(int i=0;i<5;i++){ int ix=dx+14+i*(ds+dg), iy=dockTop+(dockH-ds)/2-(small?0:3); const App& a=APPS[PINS[i]];
        bool over=in.down&&in.px>=ix-4&&in.px<ix+ds+4&&in.py>=dockTop&&in.py<dockTop+dockH;
        squircle(ix,over?iy-2:iy,ds,a,false);
        if(app_running(PINS[i])) g_disc(ix+ds/2,dockTop+dockH-(small?4:6),2,th.accent);
        if(hit(ix-4,dockTop,ds+8,dockH)) pick=PINS[i]; } }
    if(n){ if(in.key==K_RIGHT) sel=(sel+1)%n; if(in.key==K_LEFT) sel=sel<=0?n-1:sel-1;
      if(in.key==K_DOWN) sel=sel<0?0:(sel+cols<n?sel+cols:sel); if(in.key==K_UP) sel=sel-cols>=0?sel-cols:sel;
      if(in.enter) pick=match[sel>=0&&sel<n?sel:0]; }
    int over=gridbot+scroll+8-dockTop; if(over<0) over=0;
    scroll-=in.scroll; if((in.key==K_UP||in.key==K_DOWN)&&sel>=0){ if(lasty+rh>dockTop) scroll+=rh; if(lasty<36) scroll-=rh; }
    if(scroll>over) scroll=over; if(scroll<0) scroll=0;
    if(pick>=0){ query[0]=0; sel=-1; launch(pick); }
    else { frame(); if(in.back){ query[0]=0; sel=-1; scroll=0; } if(in.key==K_HOME){ query[0]=0; sel=-1; scroll=0; } }
    if(want_lock) lockscreen();
    if(shade_open){ shade(); if(want_lock) lockscreen(); }
    if(want_recents||in.key==K_RECENTS){ in.key=0; recents(); if(want_lock) lockscreen(); if(shade_open) shade(); }
  }
}

static void splash(){
  u32 t0=millis(); ui_reset();
  for(;;){
    int W=SW(),H=SH(), p=(millis()-t0)*256/1300; if(p>256) p=256;
    g_layer(0,256); g_grad(0,0,W,H,0,0xFF17123A,0xFF07060F);
    // the logo assembles cell by cell
    static const int cx[7]={0,-1,1,-2,0,2,0}, cy[7]={0,-1,-1,0,-2,0,2};
    for(int i=0;i<7;i++) if(p>i*26) g_hex(W/2+cx[i]*24,H*2/5+cy[i]*21,23,i?fade(0xFF7C5CFF,210):0xFFFF5A68,i?fade(0xFF2EE6C5,210):0xFFFF9A6B);
    g_center(W/2,H*2/5+84,"FlyOS",36,0xFFFFFFFF,FACE_BOLD);
    g_rect(W/2-60,H-90,120,4,2,0x30FFFFFF); g_rect(W/2-60,H-90,120*p/256,4,2,0xFF2EE6C5);
    frame(); if(p>=256) break; }
}
void apps_main(){
  shell_pid=fg_pid=task_pid();
  config_load(); fs_mkdir("/sd/notes"); splash(); shade_open=false;
  task_spawn("phoned",phone_service,0,8192);
  if(cfg.pinhash) lockscreen();
  notify("Welcome to FlyOS 3 rice","Tap the bar up top for the control center."); unread=0;
  home();
}
