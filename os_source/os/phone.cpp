// Telephony service. The modem (simulated) speaks a line protocol; replies end with 0x04.
#include "ui.h"
volatile int ringing, alarm_ring, call_remote; char caller[24]; volatile u32 timer_end;
bool modem(const char* cmd,char* reply,int max){
  Lock l; while(*cmd) reg(R_MODEM_TX)=(u8)*cmd++; reg(R_MODEM_TX)='\n';
  int n=0; char tail[3]={0};
  for(;;){ int c=(int)reg(R_MODEM_RX); if(c<0||c==4) break; if(reply&&n<max-1) reply[n++]=c; tail[0]=tail[1]; tail[1]=c=='\n'?tail[1]:c; }
  if(reply) reply[n]=0; return tail[0]!='R'; // "ERROR" ends in 'R'
}
NetStat netst={0,"","",0,-1,0,0,"","host"};
static int num_at(const char* s){ while(*s&&*s!='-'&&(*s<'0'||*s>'9')) s++; int neg=*s=='-'; if(neg) s++; int v=0; while(*s>='0'&&*s<='9') v=v*10+*s++-'0'; return neg?-v:v; }
static bool starts(const char* s,const char* p){ while(*p) if(*s++!=*p++) return false; return true; }
void contact_name(const char* num,char* out,int cap){
  str_cpy(out,num,cap); char* buf=(char*)kalloc(1024); if(!buf) return;
  int k=fs_read("/sd/contacts.txt",buf,1023); buf[k<0?0:k]=0;
  for(char* s=buf;*s;){ char* e=s; while(*e&&*e!='\n') e++; char z=*e; *e=0; char* c=s; while(*c&&*c!=',') c++;
    if(*c&&str_eq(c+1,num)){ *c=0; str_cpy(out,s,cap); break; } s=z?e+1:e; }
  kfree(buf);
}
void net_refresh(){
  char r[160];
  if(modem("AT+NET?",r,160)&&r[0]=='+'&&r[1]=='N'){ char f[5][48]; int fi=0,k=0; for(const char* q=r+5;*q&&*q!='\n'&&fi<5;q++){ if(*q=='|'){ f[fi][k]=0; fi++; k=0; } else if(k<47) f[fi][k++]=*q; } f[fi][k]=0;
    if(fi>=4){ netst.type=f[0][0]=='w'?1:f[0][0]=='e'?2:0; str_cpy(netst.name,f[1],32); str_cpy(netst.ip,f[2],24); netst.sig=num_at(f[3]); netst.peers=num_at(f[4]); } }
  if(modem("AT+CBC",r,160)&&starts(r,"+CBC:")){ const char* c=r+5; netst.chg=num_at(c); while(*c&&*c!=',') c++; netst.bat=*c?num_at(c+1):-1; }
  if(modem("AT+BT?",r,160)&&starts(r,"+BT:")){ const char* c=r+4; netst.btpresent=num_at(c); while(*c&&*c!='|') c++; netst.bton=*c?num_at(c+1):0; }
  if(!netst.number[0]&&modem("AT+CNUM",r,160)&&starts(r,"+CNUM:")){ const char* c=r+6; while(*c==' ') c++; int i=0; while(*c>='0'&&*c<='9'&&i<23) netst.number[i++]=*c++; netst.number[i]=0; }
  if(!netst.host[1]||str_eq(netst.host,"host")){ if(modem("AT+HOST",r,160)&&starts(r,"+HOST:")){ const char* c=r+6; while(*c==' ') c++; int i=0; while(*c&&*c!='\n'&&i<39) netst.host[i++]=*c++; netst.host[i]=0; } }
}
static void urc(const char* l){
  if(starts(l,"+CLIP:")){ str_cpy(caller,l+6,24); ringing=1; }
  else if(starts(l,"+CMT:")){ Str s; s.s(l+5).c('\n'); fs_write("/sd/sms.txt",s.b,s.n,true);
    char num[24]; int i=0; const char* p=l+5; while(*p&&*p!='|'&&i<23) num[i++]=*p++; num[i]=0;
    char name[24]; contact_name(num,name,24); notify(name,*p?p+2:""); klog("phone: sms received"); }
  else if(starts(l,"+ANSWER")) call_remote=1;
  else if(starts(l,"+HANGUP")) call_remote=2;
  else if(starts(l,"+NOANSWER")) call_remote=3;
  else if(starts(l,"NOCARRIER")){ ringing=0; call_remote=2; }
}
void phone_service(void*){
  char line[96]; int n=0, fired=-1; u32 lastnet=0; net_refresh();
  for(;;){
    int c;
    while((c=(int)reg(R_EVENT_RX))>=0){ if(c=='\n'){ line[n]=0; urc(line); n=0; } else if(n<95) line[n++]=c; }
    if(millis()-lastnet>3000){ lastnet=millis(); net_refresh(); }
    int m=rtc()/60; if(cfg.alarm_on&&m==cfg.alarm_min&&m!=fired){ fired=m; alarm_ring=1; notify("Alarm","Alarm is ringing"); klog("clock: alarm"); }
    if(timer_end&&(i32)(millis()-timer_end)>=0){ timer_end=0; alarm_ring=2; notify("Timer","Time is up"); }
    if(alarm_ring||ringing==2) reg(R_BEEP)=cfg.dnd?0:((ringing?740u:990u)<<16)|180;
    task_sleep(ringing==2||alarm_ring?500:100);
  }
}
static void calllog(const char* kind,const char* num){ Str s; s.s(kind).c(' ').s(num).c('\n'); fs_write("/sd/calls.txt",s.b,s.n,true); }
void call_screen(const char* num,bool incoming){
  bool active=false; u32 t0=millis(); ui_reset(); char name[24]; contact_name(num,name,24); call_remote=0;
  if(!incoming){ Str c; c.s("ATD").s(num).c(';'); char r[96]; r[0]=0;
    if(!modem(c.b,r,96)){ char w[64]; const char* y=r; if(starts(r,"+CME: ")) y=r+6; int k=0; while(y[k]&&y[k]!='\n'&&k<63){ w[k]=y[k]; k++; } w[k]=0;
      calllog("MISSED",num); message("Call failed",w[0]?w:"No service"); ringing=0; ui_reset(); return; }
    calllog("OUT",num); }
  for(;;){
    int W=SW(),H=SH(), cy=H*32/100, r=H<500?36:58;
    g_layer(0,256); g_noclip(); g_wall(cfg.wall%NWALLS,th.bg,th.accent,th.accent2); g_rect(0,0,W,H,0,fade(active?th.ok:th.accent,active?46:34));
    g_center(W/2,40,active?"On call":incoming?"Incoming call":"Calling...",14,th.dim,FACE_UI);
    int pulse=(millis()/40)%40;
    g_ring(W/2,cy,r+pulse,2,fade(th.accent2,150-pulse*3)); g_disc(W/2,cy,r,th.accent); icon(I_USER,W/2,cy,r,th.onacc);
    g_center(W/2,cy+r+24,name,26,th.text,FACE_BOLD,W-32);
    Str t; if(active){ u32 s=(millis()-t0)/1000; t.d(s/60,2).c(':').d(s%60,2); } else t.s(num);
    g_center(W/2,cy+r+62,t.b,18,th.dim,FACE_UI);
    Str via; via.s("via ").s(netst.type==1?"Wi-Fi ":netst.type==2?"LAN ":"(no network) ").s(netst.name); g_center(W/2,cy+r+92,via.b,12,th.dim,FACE_UI,W-24);
    int by=bottom()-84; bool end=false, answer=false;
    if(incoming&&!active){ g_disc(W/2-70,by,32,th.ok); icon(I_PHONE,W/2-70,by,28,th.bg); answer=hit(W/2-104,by-34,68,68)||in.enter; }
    int ex=(incoming&&!active)?W/2+70:W/2; g_disc(ex,by,32,th.danger); icon(I_CLOSE,ex,by,28,th.bg); end=hit(ex-34,by-34,68,68);
    bool keep=frame();
    if(!incoming&&!active&&call_remote==1){ active=true; t0=millis(); call_remote=0; }
    if(answer){ modem("ATA"); calllog("IN",num); active=true; t0=millis(); ringing=3; }
    if(end||!keep){ modem("ATH"); if(!active&&incoming) calllog("MISSED",num); break; }
    if(incoming&&!active&&!ringing){ calllog("MISSED",num); notify("Missed call",name); break; }
    if(call_remote==3&&!active){ modem("ATH"); message("No answer",name); break; }
    if(call_remote==2){ if(active) notify("Call ended",name); else if(!incoming) message("Call ended","The other side declined or is busy."); break; }
  }
  ringing=0; ui_reset();
}
void send_sms(const char* num,const char* text){
  Str c; c.s("AT+CMGS=").s(num).c(',').s(text);
  if(modem(c.b)){ Str l; l.s(">").s(num).s("| ").s(text).c('\n'); fs_write("/sd/sms.txt",l.b,l.n,true); beep(1200,60); }
  else message("Message not sent",netst.type==0?"No network. Connect this computer to Wi-Fi or LAN.":"That number is not reachable on the FlyOS phone network right now.");
}
