// Calculator, Clock, Calendar, Paint, Fly Snack, Monitor and Settings.
#include "ui.h"
// ---------------- calculator: fixed point with 4 decimals, operator precedence ----------------
typedef unsigned long long u64;
static u64 udiv(u64 n,u64 d){ u64 q=0,r=0; for(int i=63;i>=0;i--){ r=(r<<1)|((n>>i)&1); if(r>=d){ r-=d; q|=1ull<<i; } } return q; }
static const u64 LIM=10000000000000000ull;           // 10^12 with 4 decimals
struct Eval {
  const char* s; bool err;
  i64 mul(i64 a,i64 b){ u64 x=a<0?-a:a,y=b<0?-b:b; u64 xi=udiv(x,10000),xf=x-xi*10000;
    if(xi&&y>udiv(LIM,xi)){ err=true; return 0; } u64 r=xi*y+udiv(xf*udiv(y,10000)*10000+xf*(y-udiv(y,10000)*10000),10000);
    if(r>LIM){ err=true; return 0; } return (a<0)^(b<0)?-(i64)r:(i64)r; }
  i64 div(i64 a,i64 b){ if(!b){ err=true; return 0; } u64 x=a<0?-a:a,y=b<0?-b:b; u64 q=udiv(x,y), r=x-q*y;
    if(q>udiv(LIM,10000)){ err=true; return 0; } u64 v=q*10000+udiv(r*10000,y); return (a<0)^(b<0)?-(i64)v:(i64)v; }
  i64 number(){
    if(*s=='-'){ s++; return -number(); }
    u64 v=0; bool any=false; while(*s>='0'&&*s<='9'){ v=v*10+(*s++-'0'); any=true; if(v>1000000000000ull){ err=true; return 0; } }
    v*=10000; if(*s=='.'){ s++; u32 p=1000; while(*s>='0'&&*s<='9'){ v+=(u64)(*s++-'0')*p; p/=10; any=true; } }
    if(*s=='%'){ s++; v=udiv(v,100); }
    if(!any) err=true; return v; }
  i64 term(){ i64 v=number(); while(!err&&(*s=='x'||*s=='/')){ char o=*s++; i64 b=number(); v=o=='x'?mul(v,b):div(v,b); } return v; }
  i64 expr(){ i64 v=term(); while(!err&&(*s=='+'||*s=='-')){ char o=*s++; i64 b=term(); v=o=='+'?v+b:v-b; if(v>(i64)LIM||v<-(i64)LIM) err=true; } return v; }
};
static void fixed_str(i64 v,char* o){
  u64 x=v<0?-v:v, ip=udiv(x,10000); u32 f=x-ip*10000; char t[24]; int n=0,k=0;
  do{ u64 q=udiv(ip,10); t[n++]='0'+(ip-q*10); ip=q; }while(ip);
  if(v<0) o[k++]='-'; while(n) o[k++]=t[--n];
  if(f){ o[k++]='.'; for(u32 p=1000;f;p/=10){ o[k++]='0'+f/p; f%=p; } }
  o[k]=0;
}
void app_calc(){
  static char ex[40], hist[3][72]; static bool done;
  ui_reset();
  for(;;){
    bool small=SH()<500; int top=page(small?0:"Calculator"), W=SW(), H=bottom();
    int bh=(H-top-(small?50:130))/5; if(bh>64) bh=64; if(bh<30) bh=30; int y0=H-5*bh-6, bw=(W-24-18)/4;
    for(int i=0;i<3;i++) if(y0-118+i*18>=top) g_text(20,y0-118+i*18,hist[i],13,th.dim,FACE_MONO,W-40);
    card(12,y0-(small?44:58),W-24,small?40:50); const char* v=*ex?ex:"0"; while(*v&&g_measure(v,28,FACE_LIGHT)>W-52) v++;
    g_text(W-26-g_measure(v,28,FACE_LIGHT),y0-(small?43:52),v,28,th.text,FACE_LIGHT);
    static const char K[20]={'C','<','%','/', '7','8','9','x', '4','5','6','-', '1','2','3','+', 'n','0','.','='};
    char c=0;
    for(int i=0;i<20;i++){ char k=K[i]; char s[3]={k,0,0}; if(k=='<') str_cpy(s,"",3); if(k=='n') str_cpy(s,"+/-",3);
      if(button(12+(i%4)*(bw+6),y0+(i/4)*bh+2,bw,bh-5,k=='n'?"(-)":s,k=='=',k=='<'?I_BKSP:-1)) c=k; }
    for(int i=0;i<in.nchars;i++){ char k=in.chars[i]; if(k=='*') k='x'; if((k>='0'&&k<='9')||k=='.'||k=='+'||k=='-'||k=='/'||k=='x'||k=='%'||k=='='||k=='c') c=k=='c'?'C':k; }
    if(in.key==K_BACKSPACE) c='<'; if(in.enter) c='=';
    int n=str_len(ex);
    if(c){ beep(700,20);
      bool op=c=='+'||c=='-'||c=='x'||c=='/';
      if(done&&!op&&c!='='&&c!='%'){ ex[0]=0; n=0; } done=false;
      if(c=='C') ex[0]=0;
      else if(c=='<'){ if(n) ex[n-1]=0; }
      else if(c=='n'){ if(n<38&&(!n||ex[n-1]=='x'||ex[n-1]=='/'||ex[n-1]=='+')){ ex[n]='-'; ex[n+1]=0; } }
      else if(c=='='){ if(n){ Eval e={ex,false}; i64 r=e.expr(); char out[24]; fixed_str(r,out); if(*e.s) e.err=true;
            for(int i=0;i<2;i++) str_cpy(hist[i],hist[i+1],72); Str h; h.s(ex).s(" = ").s(e.err?"error":out); str_cpy(hist[2],h.b,72);
            str_cpy(ex,e.err?"":out,40); done=true; } }
      else if(n<38){ if(op&&n&&(ex[n-1]=='+'||ex[n-1]=='x'||ex[n-1]=='/'||ex[n-1]=='-')) n--; if(!(op&&!n&&c!='-')){ ex[n]=c; ex[n+1]=0; } } }
    if(!frame()) return;
  }
}

// ---------------- clock: alarm, stopwatch, timer ----------------
void app_clock(){
  static int tab; static u32 sw_start, sw_total; static bool sw_on; static int mins=5;
  ui_reset();
  for(;;){
    int top=page(SH()<500?0:"Clock"), W=SW(), H=bottom(); static const char* const T[3]={"Alarm","Stopwatch","Timer"};
    tab=chips(top,T,3,tab); int y=top+48;
    int r=(H-y-130)/2; if(r>(W-80)/2) r=(W-80)/2; if(r>130) r=130; if(r<50) r=50; int cx=W/2, cy=y+r+6;
    g_ring(cx,cy,r,8,th.card);
    char t[16]; int by=H-62, bw=(W-42)/2;
    if(tab==0){
      clock_str(t,cfg.alarm_min); g_center(cx,cy-r/3,t,r/2,cfg.alarm_on?th.text:th.dim,FACE_LIGHT);
      g_center(cx,cy+r/3,cfg.alarm_on?"Alarm on":"Alarm off",13,th.dim);
      if(cfg.alarm_on) g_arc(cx,cy,r,8,th.accent,0,cfg.alarm_min%720*360/720);
      if(button(16,by,bw,46,"Set time")){ char b[8]=""; if(prompt("Alarm time (HHMM)",b,5,1)){ int v=str_int(b),h=v/100,m=v%100;
            if(str_len(b)==4&&h<24&&m<60){ cfg.alarm_min=h*60+m; cfg.alarm_on=1; config_save(); } else message("Invalid time","Enter four digits, for example 0730."); } continue; }
      if(button(26+bw,by,bw,46,cfg.alarm_on?"Turn off":"Turn on",true)){ cfg.alarm_on^=1; config_save(); }
    } else if(tab==1){
      u32 ms=sw_total+(sw_on?millis()-sw_start:0); Str s; s.d(ms/60000,2).c(':').d(ms/1000%60,2).c('.').d(ms/10%100,2);
      g_center(cx,cy-r/5,s.b,r/3,th.text,FACE_MONO);
      g_arc(cx,cy,r,8,th.accent2,(ms%60000)*360/60000,14);
      if(button(16,by,bw,46,"Reset")){ sw_total=0; sw_on=false; }
      if(button(26+bw,by,bw,46,sw_on?"Stop":"Start",true)||in.enter){ if(sw_on) sw_total+=millis()-sw_start; else sw_start=millis(); sw_on=!sw_on; }
    } else {
      u32 left=timer_end?(timer_end-millis()+999)/1000:mins*60; if((i32)left<0) left=0;
      Str s; s.d(left/60,2).c(':').d(left%60,2); g_center(cx,cy-r/4,s.b,r/2,th.text,FACE_LIGHT);
      if(timer_end) g_arc(cx,cy,r,8,th.accent,0,left*360/(mins*60));
      if(!timer_end){ if(icon_button(cx-30,cy+r/2,I_LEFT)&&mins>1) mins--; if(icon_button(cx+30,cy+r/2,I_RIGHT)&&mins<180) mins++; }
      if(button(16,by,W-32,46,timer_end?"Cancel timer":"Start timer",true)||in.enter) timer_end=timer_end?0:millis()+mins*60000;
    }
    if(!frame()) return;
  }
}

// ---------------- calendar with events ----------------
void app_calendar(){
  u32 d=reg(R_DATE); int y=d/10000,m=d/100%100,sel=d%100;
  static const int dim[12]={31,28,31,30,31,30,31,31,30,31,30,31}, t[12]={0,3,2,5,0,3,5,1,4,6,2,4};
  static const char* const MN[12]={"January","February","March","April","May","June","July","August","September","October","November","December"};
  char* ev=(char*)kalloc(2048); if(!ev) return; ui_reset();
  for(;;){
    int k=fs_read("/sd/events.txt",ev,2047); ev[k<0?0:k]=0;
    bool small=SH()<500; int top=page(small?0:"Calendar"), W=SW(), H=bottom();
    int days=dim[m-1]+(m==2&&y%4==0&&(y%100||y%400==0)), yy=y-(m<3), first=(yy+yy/4-yy/100+yy/400+t[m-1]+1)%7; if(sel>days) sel=days;
    Str h; if(small){ for(int i=0;i<3;i++) h.c(MN[m-1][i]); } else h.s(MN[m-1]); h.c(' ').d(y); g_text(20,top+6,h.b,17,th.text,FACE_BOLD);
    int step=0; if(icon_button(W-80,top+17,I_LEFT)) step=-1; if(icon_button(W-36,top+17,I_RIGHT)) step=1;
    int cw=(W-24)/7, gy=top+(small?36:44), rh=(H-gy-(small?60:140))/6; if(rh>44) rh=44; if(rh<20) rh=20;
    for(int i=0;i<7;i++){ char c[2]={"SMTWTFS"[i],0}; g_center(12+cw*i+cw/2,gy,c,12,th.dim,FACE_BOLD); }
    gy+=small?18:22;
    for(int i=1;i<=days;i++){ int p=first+i-1, cx=12+cw*(p%7)+cw/2, cy=gy+rh*(p/7)+rh/2;
      int key=y*10000+m*100+i; Str ks; ks.d(key); bool has=false;
      for(const char* s=ev;*s;){ int j=0; while(j<8&&s[j]==ks.b[j]) j++; if(j==8) has=true; while(*s&&*s!='\n') s++; if(*s) s++; }
      if(i==sel) g_hex(cx,cy,rh/2+1,th.accent,th.accent2); else if(key==(int)d) g_hex(cx,cy,rh/2+1,th.card,th.card);
      Str n; n.d(i); g_center(cx,cy-9,n.b,14,i==sel?0xFFFFFFFF:th.text);
      if(has) g_disc(cx,cy+rh/2-5,2,i==sel?0xFFFFFFFF:th.accent2);
      if(hit(cx-cw/2,cy-rh/2,cw,rh)) sel=i; }
    int ly=gy+rh*6+4; Str ks; ks.d(y*10000+m*100+sel); int shown=0;
    for(const char* s=ev;*s&&ly+20<H-(small?0:56);){ int j=0; while(j<8&&s[j]==ks.b[j]) j++; const char* e=s; while(*e&&*e!='\n') e++;
      if(j==8){ char line[48]; int n=0; for(const char* c=s+9;c<e&&n<47;) line[n++]=*c++; line[n]=0; g_disc(24,ly+10,3,th.accent2); g_text(36,ly,line,14,th.text,FACE_UI,W-52); ly+=22; shown++; }
      s=*e?e+1:e; }
    if(!shown) g_text(20,ly,"No events on this day",13,th.dim);
    if(small?icon_button(W-124,top+17,I_PLUS):button(16,H-52,W-32,44,"Add event",true,I_PLUS)){ char text[40]=""; if(prompt("Event",text,40)&&*text){ Str l; l.d(y*10000+m*100+sel).c(' ').s(text).c('\n'); fs_write("/sd/events.txt",l.b,l.n,true); } continue; }
    if(in.key==K_LEFT) sel--; if(in.key==K_RIGHT) sel++; if(in.key==K_UP) sel-=7; if(in.key==K_DOWN) sel+=7;
    if(sel<1) step=-1; if(sel>days) step=1;
    if(step){ m+=step; if(m<1){ m=12; y--; } if(m>12){ m=1; y++; } sel=step<0&&sel<1?28:1; }
    if(!frame()) break;
  }
  kfree(ev);
}

// ---------------- paint ----------------
struct Dot { short x,y; u8 c,start; };
void app_paint(){
  static Dot dots[1200]; static int n, color=1; static bool was;
  const Col pal[7]={0xFF17142E,0xFF7C5CFF,0xFF2EC4B6,0xFFFF5A68,0xFFFFB020,0xFF34C759,0xFF2F7DF6};
  ui_reset(); was=false;
  for(;;){
    int top=page("Paint"), W=SW(), H=bottom();
    if(icon_button(W-36,52,I_TRASH)) n=0;
    if(icon_button(W-80,52,I_BACK)&&n){ while(n&&!dots[--n].start){} }
    int ch=H-top-56; g_rect(12,top,W-24,ch,18,0xFFFFFFFF);
    bool inside=in.down&&in.px>16&&in.px<W-16&&in.py>top+4&&in.py<top+ch-4;
    if(inside&&n<1200&&(!was||dots[n-1].x!=in.px||dots[n-1].y!=in.py)) dots[n++]={(short)in.px,(short)in.py,(u8)color,(u8)!was};
    was=inside;
    g_clip(12,top,W-24,ch);
    for(int i=0;i<n;i++){ const Dot& a=dots[i]; const Dot& b=(i&&!a.start)?dots[i-1]:a; g_line(b.x,b.y,a.x,a.y,pal[a.c],80); }
    g_noclip();
    for(int i=0;i<7;i++){ int cx=W/2+(i-3)*42; if(W<300) cx=W/2+(i-3)*32; g_hex(cx,H-26,i==color?19:14,pal[i],pal[i]); if(hit(cx-18,H-46,36,40)) color=i; }
    if(!frame()) return;
  }
}

// ---------------- Fly Snack ----------------
static void draw_fly(int x,int y,int flap){
  int w=flap?11:7;
  g_disc(x-9,y-4,w,0xA0CDEBFF); g_disc(x+9,y-4,w,0xA0CDEBFF);
  g_disc(x,y+2,8,0xFF231F3A); g_disc(x,y-6,6,0xFF231F3A); g_disc(x-4,y-9,3,0xFFFF5A68); g_disc(x+4,y-9,3,0xFFFF5A68);
}
static void spider(int x,int y){
  for(int i=-1;i<=1;i++){ g_line(x-6,y+i*3,x-16,y+i*8+4,0xFFFF5A68,32); g_line(x+6,y+i*3,x+16,y+i*8+4,0xFFFF5A68,32); }
  g_disc(x,y,9,0xFF140F22); g_disc(x-3,y-2,2,0xFFFF5A68); g_disc(x+3,y-2,2,0xFFFF5A68);
}
void app_game(){
  int x,y,cx,cy,sx,sy,score; bool over=true, started=false; u32 tick=0; x=y=cx=cy=sx=sy=score=0; ui_reset();
  for(;;){
    int W=SW(), top=page("Fly Snack"), H=bottom(), ah=H-top-12;
    Str s; s.d(score).s("  best ").d(cfg.highscore); g_text(W-20-g_measure(s.b,14),52,s.b,14,th.dim);
    g_grad(12,top,W-24,ah,18,0xFF1B4A3C,0xFF0D2430);
    for(int i=0;i<12;i++) g_hex(40+(i*83)%(W-80),top+30+(i*131)%(ah-60),16,0x18FFFFFF,0x08FFFFFF);
    if(!over){
      tick++;
      int dx=0,dy=0; u32 b=reg(R_BUTTONS);
      if(b&BTN_LEFT) dx=-7; if(b&BTN_RIGHT) dx=7; if(b&BTN_UP) dy=-7; if(b&BTN_DOWN) dy=7;
      if(in.down){ int tx=in.px-x, ty=in.py-y; dx=tx>7?7:tx<-7?-7:tx; dy=ty>7?7:ty<-7?-7:ty; }
      x+=dx; y+=dy; x=x<28?28:x>W-28?W-28:x; y=y<top+18?top+18:y>top+ah-18?top+ah-18:y;
      int sp=1+score/4; if(sp>5) sp=5;
      if(tick>30){ sx+=sx<x?sp:-sp; sy+=sy<y?sp:-sp; }
      if((x-cx)*(x-cx)+(y-cy)*(y-cy)<280){ score++; beep(900+score*20,40); cx=30+rnd()%(W-60); cy=top+24+rnd()%(ah-48); }
      if((x-sx)*(x-sx)+(y-sy)*(y-sy)<260){ over=true; beep(160,300); if(score>cfg.highscore){ cfg.highscore=score; config_save(); notify("Fly Snack","New best score!"); } }
      g_hex(cx,cy,9,0xFFFFD36A,0xFFE08A2B); spider(sx,sy); draw_fly(x,y,tick&2);
    } else {
      draw_fly(W/2,top+ah/5,1);
      g_center(W/2,top+ah/5+28,started?"The spider got you":"Eat crumbs, dodge the spider",W<300?13:16,0xFFFFFFFF,FACE_BOLD);
      g_center(W/2,top+ah/5+52,"Drag or use arrow keys",13,0xFFB8D8CC);
      if(button(W/2-80,top+ah-58,160,46,started?"Play again":"Play",true)||in.enter){ over=false; started=true; score=0; tick=0; x=W/2; y=top+ah/2; sx=40; sy=top+30; cx=W-60; cy=top+ah-60; }
    }
    if(!frame()) return;
  }
}

// ---------------- system monitor ----------------
void app_monitor(){
  static int hist[48]; static u32 prev[64]; TaskInfo ti[MAX_TASKS]; int cpu[MAX_TASKS]={0}; u32 last=0; List l; int n=0; ui_reset();
  for(;;){
    u32 used=heap_total()-heap_free();
    if(millis()-last>=1000||!last){ last=millis(); for(int i=0;i<47;i++) hist[i]=hist[i+1]; hist[47]=used/1024;
      n=task_list(ti,MAX_TASKS); for(int i=0;i<n;i++){ u32 p=prev[ti[i].pid&63]; cpu[i]=ti[i].ticks>=p?ti[i].ticks-p:0; prev[ti[i].pid&63]=ti[i].ticks; if(cpu[i]>100) cpu[i]=100; } }
    int top=page("Monitor"), W=SW(), H=bottom();
    card(12,top,W-24,112); Str s; s.d(used/1024).s(" KB of ").d(heap_total()/1024).s(" KB used"); g_text(28,top+12,s.b,15,th.text,FACE_BOLD);
    int gw=(W-56)/48; if(gw<2) gw=2;
    for(int i=0;i<48;i++){ int h=hist[i]*62/(int)(heap_total()/1024); if(hist[i]&&h<2) h=2; g_rect(28+i*gw,top+102-h,gw-1,h,1,th.accent); }
    static TaskInfo* T; static int* C; T=ti; C=cpu;
    int got=list(l,top+120,H,n,[](int i,void*)->Row{ static Str sub,val; sub=Str(); val=Str();
        sub.s("Task ").d(T[i].pid).s(T[i].sleeping?", sleeping":", running"); val.d(C[i]).c('%'); return {T[i].name,sub.b,val.b,I_PULSE}; });
    if(got>=0&&ti[got].pid!=task_pid()){
      if(ti[got].pid==shell_pid||str_eq(ti[got].name,"idle")||str_eq(ti[got].name,"phoned")) message("System task","FlyOS needs this task to run.");
      else if(confirm("End task",ti[got].name)) task_kill(ti[got].pid);
      last=0; continue; }
    if(!frame()) return;
  }
}

// ---------------- settings ----------------
static char fontname[24];
static Row setting_row(int i,void*){
  static const char* const WALLS[4]={"Aurora","Grid","Cells","Minimal"}; static Str v;  v=Str();
  switch(i){
    case 0: return {"Dark theme",0,cfg.dark?"On":"Off",I_MOON};
    case 1: return {"Theme",0,ACCENT_NAMES[cfg.accent%NTHEMES],I_BRUSH};
    case 2: return {"Wallpaper",0,WALLS[cfg.wall%4],I_CUBE};
    case 3: gpu(GC_FONTNAME,cfg.family,(u32)fontname); return {"Font",0,fontname,I_NOTE};
    case 4: v.d(cfg.textscale).c('%'); return {"Text size",0,v.b,I_SEARCH};
    case 5: v.d(cfg.bright).c('%'); return {"Brightness",0,v.b,I_BULB};
    case 6: if(cfg.autolock) v.d(cfg.autolock/60).s(" min"); else v.s("Never"); return {"Auto-lock",0,v.b,I_CLOCK};
    case 7: return {"Sounds",0,cfg.sound?"On":"Off",I_BELL};
    case 8: return {"Do not disturb",0,cfg.dnd?"On":"Off",I_MOON};
    case 9: return {"PIN lock",0,cfg.pinhash?"On":"Off",I_LOCK};
    case 10: return {"Display",0,0,I_FILE};
    case 11: return {"Storage",0,0,I_FOLDER};
    case 12: return {"About FlyOS",0,0,I_GEAR};
    case 13: return {"Power",0,0,I_POWER};
    case 14: return {"Network and phone",0,netst.type==1?netst.name:netst.type==2?"LAN":"Offline",I_GLOBE};
    default: return {"Bluetooth",0,"Not supported",I_PULSE};
  }
}
void app_settings(){
  List l; ui_reset();
  for(;;){
    int top=page("Settings");
    int got=list(l,top,bottom(),16,setting_row);
    if(got>=0){
      if(got==0) cfg.dark^=1; if(got==1) cfg.accent=(cfg.accent+1)%NTHEMES; if(got==2) cfg.wall=(cfg.wall+1)%NWALLS;
      if(got==3){ int n=reg(R_FONTS); cfg.family=(cfg.family+1)%(n?n:1); }
      if(got==4) cfg.textscale=cfg.textscale>=130?85:cfg.textscale+15;
      if(got==5) cfg.bright=cfg.bright>=100?40:cfg.bright+20;
      if(got==6) cfg.autolock=cfg.autolock==0?60:cfg.autolock==60?120:cfg.autolock==120?600:0;
      if(got==7) cfg.sound^=1; if(got==8) cfg.dnd^=1;
      if(got==9){
        char p[12]="", q[12]="";
        if(cfg.pinhash){ if(prompt("Current PIN",p,9,2)){ if(pin_hash(p)==cfg.pinhash){ cfg.pinhash=0; config_save(); message("PIN removed","The lock screen no longer asks for a PIN."); } else message("Wrong PIN","Nothing was changed."); } }
        else if(prompt("New PIN",p,9,2)&&str_len(p)>=4){ if(prompt("Repeat PIN",q,9,2)&&str_eq(p,q)){ cfg.pinhash=pin_hash(p); config_save(); message("PIN set","It is asked for every time the screen locks."); } else message("PINs did not match","Nothing was changed."); }
        else if(*p) message("PIN too short","Use at least four digits."); }
      if(got==10){ Str s; s.s("Screen ").d(SW()).s(" x ").d(SH()).s(" dp\nDensity ").d(reg(R_DPI)).s(" dpi\nPixels ").d(SW()*reg(R_DPI)/160).s(" x ").d(SH()*reg(R_DPI)/160).s("\n\nIn the emulator, F6 switches device and F7 switches density."); message("Display",s.b); }
      if(got==11){ Str s; if(*fs_mountpoint()) s.s("SD card: ").d(fat_free_kb()).s(" KB free"); else s.s("No SD card"); s.s("\nMemory: ").d(heap_free()/1024).s(" KB free"); message("Storage",s.b); }
      if(got==12){ Str s; s.s("FlyOS 3.0\nKernel image ").d(kernel_bytes()/1024).s(" KB\nUptime ").d(millis()/1000).s(" s\n\nFonts: Inter and JetBrains Mono, SIL OFL."); message("About",s.b); }
      if(got==13){ static const char* const P[3]={"Lock","Restart","Shut down"}; static const int IC[3]={I_LOCK,I_BACK,I_POWER}; int a=menu("Power",P,3,IC);
        if(a==0){ want_lock=true; go_home(); } if(a==1) reg(R_POWER)=2; if(a==2) reg(R_POWER)=1; }
      if(got==14) net_details();
      if(got==15) message("Bluetooth","This emulator exposes no Bluetooth adapter, so Bluetooth does not work here.");
      config_apply(); config_save(); in={}; }
    if(!frame()) return;
  }
}
