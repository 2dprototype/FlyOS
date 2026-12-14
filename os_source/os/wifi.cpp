// Network drivers: Wi-Fi (scan / connect / disconnect / forget), airplane mode and Bluetooth state.
// The OS talks to the host through the virtual modem (AT+WIFI*); the emulator drives the PC's real adapter.
#include "ui.h"
struct WN { char ssid[34]; int sig; bool sec, saved, cur; };
static WN nets[24]; static int nn, scanst; static u32 last_scan; static char scanmsg[100];
static int num(const char* s){ int v=0; while(*s>='0'&&*s<='9') v=v*10+*s++-'0'; return v; }
void radio_apply(){
  static int a=-1, b=-1;
  if(a!=cfg.airplane){ a=cfg.airplane; Str s; s.s("AT+AIRPLANE=").d(a); modem(s.b); }
  if(b!=cfg.bt){ b=cfg.bt; Str s; s.s("AT+BT=").d(b); modem(s.b); }
}
static void poll_nets(){
  char* r=(char*)kalloc(3072); if(!r) return;
  if(modem("AT+WIFI?",r,3072)&&r[0]=='+'){
    char* p=r; while(*p&&*p!=':') p++; if(*p) p++; scanst=num(p); int n=0; scanmsg[0]=0;
    { char* q=p; int bars=0; while(*q&&*q!='\n'){ if(*q=='|'&&++bars==3){ str_cpy(scanmsg,q+1,100); for(char* z=scanmsg;*z;z++) if(*z=='\n'||*z=='\r'){ *z=0; break; } break; } q++; } }
    while(*p&&*p!='\n') p++; if(*p) p++;
    while(*p&&n<24){ char* e=p; while(*e&&*e!='\n') e++; char z=*e; *e=0;
      WN& w=nets[n]; int f=0; char* q=p; char* fs[5]={q,0,0,0,0};
      for(char* c=q;*c;c++) if(*c=='|'&&f<4) { *c=0; fs[++f]=c+1; }
      if(f==4){ str_cpy(w.ssid,fs[0],34); w.sig=num(fs[1]); w.sec=fs[2][0]=='1'; w.saved=fs[3][0]=='1'; w.cur=fs[4][0]=='1'; n++; }
      if(!z) break; p=e+1; }
    nn=n; }
  kfree(r);
}
static void rescan(){ modem("AT+WIFISCAN"); scanst=1; last_scan=millis(); }
static void toggle(int x,int y,bool on,bool enabled){
  g_rect(x,y,42,24,12,on&&enabled?th.accent:th.card2); g_disc(x+(on?30:12),y+12,9,enabled?(on?th.onacc:th.dim):fade(th.dim,100)); }
static bool wait_job(const char* what){            // returns true on success; Back cancels
  u32 t0=millis(); char r[96]; bool ok=false;
  for(;;){
    page("Wi-Fi"); int W=SW(), H=SH();
    g_arc(W/2,H/2-30,22,4,th.accent,(millis()/4)%360,100); g_center(W/2,H/2+10,what,15,th.text,FACE_BOLD,W-40);
    g_center(W/2,H/2+34,"Tap back to cancel",12,th.dim);
    if(!frame()) return false;
    if(millis()-t0>30000){ message("Wi-Fi","The connection timed out."); return false; }
    static u32 lastq; if(millis()-lastq>350){ lastq=millis();
      if(modem("AT+WIFIJOB?",r,96)&&r[0]=='+'){ const char* p=r; while(*p&&*p!=':') p++; if(*p) p++; int st=num(p);
        if(st==2){ ok=true; break; }
        if(st==3){ while(*p&&*p!='|') p++; message("Wi-Fi",*p?p+1:"Could not connect."); return false; } } }
  }
  return ok;
}
static void connect_to(WN& w){
  char pass[66]=""; char ssid[34]; str_cpy(ssid,w.ssid,34);
  if(w.cur){ const char* it[3]={"Disconnect","Forget this network","Details"}; int a=menu(w.ssid,it,3);
    if(a==0){ modem("AT+WIFIDISC"); wait_job("Disconnecting"); net_refresh(); rescan(); }
    else if(a==1){ Str s; s.s("AT+WIFIFORGET=").s(ssid); modem(s.b); wait_job("Removing"); rescan(); }
    else if(a==2) net_details();
    return; }
  if(w.sec&&!w.saved){ Str t; t.s("Password for ").s(ssid); if(!prompt(t.b,pass,64,0)) return; }
  // Str is 96 bytes: long passwords are sent from a bigger buffer
  char big[160]; { const char* a="AT+WIFICONN="; int n=0; for(const char* p=a;*p;p++) big[n++]=*p; for(const char* p=ssid;*p&&n<150;p++) big[n++]=*p; if(pass[0]){ big[n++]=1; for(const char* p=pass;*p&&n<158;p++) big[n++]=*p; } big[n]=0; }
  if(!modem(big)){ message("Wi-Fi","Could not start connecting."); return; }
  Str what; what.s("Connecting to ").s(ssid);
  if(!wait_job(what.b)){ if(pass[0]){ Str s; s.s("AT+WIFIFORGET=").s(ssid); modem(s.b); } rescan(); return; }
  for(int i=0;i<24;i++){ net_refresh(); if(netst.type==1&&netst.ip[0]) break; page("Wi-Fi"); g_center(SW()/2,SH()/2,"Getting an address...",14,th.dim); if(!frame()) return; task_sleep(250); }
  notify("Wi-Fi",netst.type==1&&netst.ip[0]?ssid:"Connected, waiting for an IP address");
  rescan();
}
static Row net_row(int i,void*){
  static Str sub; sub=Str(); WN& w=nets[i];
  if(w.cur) sub.s("Connected").c(' ').d(w.sig).c('%'); else { if(w.saved) sub.s("Saved, "); sub.s(w.sec?"Secured":"Open").s(", ").d(w.sig).c('%'); }
  return {w.ssid,sub.b,0,-1,w.sig>66?"wifi":w.sig>33?"wifi-2":"wifi-1"}; }
void wifi_screen(){
  List l; ui_reset(); rescan(); net_refresh();
  for(;;){
    int top=page("Wi-Fi"), W=SW();
    if(millis()-last_scan>12000&&scanst!=1) rescan();
    static u32 lp; if(millis()-lp>600){ lp=millis(); poll_nets(); net_refresh(); }
    g_disc(W-36,52,18,th.card2); icon_n("arrow-clockwise",W-36,52,18,th.text); if(hit(W-56,32,40,40)) rescan();
    int y=top;
    card(12,y,W-24,52); icon_n("airplane-fill",36,y+26,18,th.accent); g_text(60,y+8,"Airplane mode",15,th.text,FACE_BOLD,W-140); g_text(60,y+29,cfg.airplane?"All radios are off":"Off",12,th.dim,FACE_UI,W-140);
    toggle(W-66,y+14,cfg.airplane,true);
    if(hit(12,y,W-24,52)){ cfg.airplane^=1; config_save(); radio_apply(); rescan(); } y+=58;
    bool btok=netst.btpresent>0&&!cfg.airplane;
    card(12,y,W-24,52); icon_n("bluetooth",36,y+26,18,btok?th.accent:th.dim); g_text(60,y+8,"Bluetooth",15,th.text,FACE_BOLD,W-140);
    g_text(60,y+29,netst.btpresent>0?(cfg.bt&&!cfg.airplane?"On, pairing not supported":"Off"):"No adapter found",12,th.dim,FACE_UI,W-140);
    toggle(W-66,y+14,cfg.bt&&!cfg.airplane,netst.btpresent>0);
    if(hit(12,y,W-24,52)&&netst.btpresent>0&&!cfg.airplane){ cfg.bt^=1; config_save(); radio_apply(); } y+=62;
    g_text(20,y,cfg.airplane?"Wi-Fi is off in airplane mode":scanst==1?"Looking for networks...":"Available networks",13,th.dim); y+=24;
    if(cfg.airplane){ g_center(W/2,y+40,"Turn off airplane mode to use Wi-Fi",14,th.dim); }
    else { int got=list(l,y,bottom(),nn,net_row,0,scanst==1?"Scanning...":scanmsg[0]?scanmsg:"No networks found");
      if(got>=0&&got<nn) connect_to(nets[got]); }
    if(!frame()) break;
  }
}
