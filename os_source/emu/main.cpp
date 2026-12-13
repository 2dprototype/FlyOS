// FlyEmu: FlyBoard emulator (CPU + GPU + serial + buttons + timer)
#include "cpu.h"
#include "../os/hw.h"
#include <cstring>
#include <string>
#include <vector>
#include <deque>
#include <fstream>
#include <sstream>
#include <chrono>
#include <thread>
#include <termios.h>
#include <unistd.h>
#include <netdb.h>
#include <sys/socket.h>
#include <ctime>

static const uint64_t HZ=100000000;                 // modelled CPU: 100 MHz, 1 instruction/cycle
struct Event { uint64_t ms; std::string cmd,arg; int dur; };

struct Board : Bus {
  uint8_t ram[RAM_SIZE]={0};
  CPU cpu{*this};
  uint32_t pal[256]={0}, palidx=0, fb=0, dst=0, gx=0,gy=0,gw=0,gh=0,col=0, buttons=0, frames=0;
  uint64_t release[6]={0}; std::deque<uint8_t> rx;
  uint64_t lastdraw=0; bool power=true, interactive=false, quiet=false;
  uint32_t guard=0, vec[4]={0}, lba=0, daddr=0; std::fstream sd; std::deque<char> keyq, mrx, urc; std::string mline;
  uint64_t nexttick=HZ/100;
  static void feed(std::deque<char>& q,const std::string& s){ q.insert(q.end(),s.begin(),s.end()); }
  static int pop(std::deque<char>& q){ if(q.empty()) return -1; int c=(uint8_t)q.front(); q.pop_front(); return c; }
  uint32_t rtc(){ if(!interactive) return 10*3600+ms()/1000; time_t t=time(0); tm* l=localtime(&t); return l->tm_hour*3600+l->tm_min*60+l->tm_sec; }
  uint32_t date(){ if(!interactive) return 20261212; time_t t=time(0); tm* l=localtime(&t); return (l->tm_year+1900)*10000+(l->tm_mon+1)*100+l->tm_mday; }
  static int dial(const std::string& host,const std::string& port){
    addrinfo h{},*res=0; h.ai_socktype=SOCK_STREAM; if(getaddrinfo(host.c_str(),port.c_str(),&h,&res)) return -1;
    int fd=socket(res->ai_family,SOCK_STREAM,0); timeval tv{3,0}; setsockopt(fd,SOL_SOCKET,SO_RCVTIMEO,&tv,sizeof tv); setsockopt(fd,SOL_SOCKET,SO_SNDTIMEO,&tv,sizeof tv);
    if(connect(fd,res->ai_addr,res->ai_addrlen)){ close(fd); fd=-1; } freeaddrinfo(res); return fd; }
  void modem(const std::string& c){                     // simulated modem with built-in TCP/IP
    if(!quiet&&!interactive) printf("[modem] %s\n",c.c_str());
    std::string rep="OK\n";
    if(c.rfind("AT+CUSD=",0)==0) rep="SIM BALANCE: 42.00 (SIMULATED)\nOK\n";
    else if(c=="AT+CSQ") rep="+CSQ: 24,0\nOK\n";
    else if(c=="AT+CBC") rep="+CBC: 0,87\nOK\n";
    else if(c.rfind("AT+PING=",0)==0){ int fd=dial(c.substr(8),"80"); if(fd<0) rep="ERROR\n"; else { close(fd); rep="reply from "+c.substr(8)+" (tcp/80)\nOK\n"; } }
    else if(c.rfind("AT+HTTPGET=",0)==0){
      std::string a=c.substr(11); size_t i=a.find(','), j=a.find(',',i+1); int fd=-1;
      if(j!=std::string::npos) fd=dial(a.substr(0,i),a.substr(i+1,j-i-1));
      if(fd<0) rep="ERROR\n"; else {
        std::string q="GET "+a.substr(j+1)+" HTTP/1.0\r\nHost: "+a.substr(0,i)+"\r\n\r\n", in; send(fd,q.data(),q.size(),0);
        char b[512]; int n; while(in.size()<3000&&(n=recv(fd,b,sizeof b,0))>0) in.append(b,n); close(fd);
        size_t body=in.find("\r\n\r\n"); rep=body==std::string::npos?"ERROR\n":in.substr(body+4,2800); } }
    else if(c.rfind("AT",0)!=0) rep="ERROR\n";
    feed(mrx,rep+"\x04"); }
  std::vector<Event> script; size_t next=0;
  std::chrono::steady_clock::time_point t0=std::chrono::steady_clock::now();

  uint64_t ms() const { return cpu.cycles/(HZ/1000); }
  uint32_t read(uint32_t a,int n) override {
    if(a<RAM_SIZE && a+n<=RAM_SIZE){ uint32_t v=0; memcpy(&v,ram+a,n); return v; }
    if(a>=MMIO) switch(a-MMIO){
      case R_UART_RX: if(rx.empty()) return 0xFFFFFFFFu; else { uint8_t c=rx.front(); rx.pop_front(); return c; }
      case R_TIMER_MS: return ms();
      case R_BUTTONS: return buttons;
      case R_KEY: return pop(keyq); case R_MODEM_RX: return pop(mrx); case R_EVENT_RX: return pop(urc);
      case R_RTC: return rtc(); case R_DATE: return date();
      default: return 0; }
    cpu.fault("bad memory read");
  }
  void write(uint32_t a,uint32_t v,int n) override {
    if(a<RAM_SIZE && a+n<=RAM_SIZE){ if(a<guard) cpu.fault("write to protected memory"); memcpy(ram+a,&v,n); return; }
    if(a<MMIO) cpu.fault("bad memory write");
    switch(a-MMIO){
      case R_UART_TX: if(!quiet&&!interactive) putchar(v); break;
      case R_POWER: power=false; break;
      case R_GUARD: guard=v; break;
      case R_VEC_TIMER: vec[0]=v; break; case R_VEC_SYS: vec[1]=v; break; case R_VEC_YIELD: vec[2]=v; break; case R_VEC_FAULT: vec[3]=v; break;
      case R_DISK_LBA: lba=v; break; case R_DISK_ADDR: daddr=v; break;
      case R_DISK_CMD:
        if(daddr>RAM_SIZE-512||daddr<guard) cpu.fault("disk dma out of range");
        sd.clear();
        if(v==1){ memset(ram+daddr,0,512); sd.seekg((uint64_t)lba*512); sd.read((char*)ram+daddr,512); }
        else { sd.seekp((uint64_t)lba*512); sd.write((char*)ram+daddr,512); sd.flush(); }
        cpu.cycles+=2000; break;
      case R_MODEM_TX: if(v=='\n'){ modem(mline); mline.clear(); } else if(mline.size()<300) mline+=(char)v; break;
      case G_FB: fb=v; break;
      case G_PAL_IDX: palidx=v&255; break;
      case G_PAL_RGB: pal[palidx]=v; break;
      case G_PRESENT: frames++; break;
      case G_DST: dst=v; break; case G_X: gx=v; break; case G_Y: gy=v; break;
      case G_W: gw=v; break; case G_H: gh=v; break; case G_COLOR: col=v; break;
      case G_FILL:
        if(dst>RAM_SIZE-SCR_W*SCR_H || gx>=SCR_W || gy>=SCR_H || gw>SCR_W-gx || gh>SCR_H-gy) cpu.fault("blitter out of range");
        for(uint32_t y=0;y<gh;y++) memset(ram+dst+(gy+y)*SCR_W+gx,col,gw);
        cpu.cycles+=gw*gh/4; break;
    }
  }
  static uint32_t crc(const uint8_t* p,size_t n){ uint32_t c=~0u; while(n--){ c^=*p++; for(int k=0;k<8;k++) c=(c>>1)^(0xEDB88320u&-(c&1)); } return ~c; }
  void png(const std::string& path,int s=4){
    int W=SCR_W*s,H=SCR_H*s; std::vector<uint8_t> raw;
    for(int y=0;y<H;y++){ raw.push_back(0); for(int x=0;x<W;x++){ uint32_t c=pal[ram[fb+(y/s)*SCR_W+x/s]];
        raw.push_back(c>>16); raw.push_back(c>>8); raw.push_back(c); } }
    std::vector<uint8_t> z={0x78,0x01};               // zlib stream with stored blocks
    for(size_t o=0;o<raw.size();){ size_t n=std::min<size_t>(65535,raw.size()-o);
      z.push_back(o+n==raw.size()); z.push_back(n); z.push_back(n>>8); z.push_back(~n); z.push_back((~n)>>8);
      z.insert(z.end(),raw.begin()+o,raw.begin()+o+n); o+=n; }
    uint32_t a=1,b=0; for(uint8_t c:raw){ a=(a+c)%65521; b=(b+a)%65521; }
    auto be=[](std::vector<uint8_t>& v,uint32_t x){ for(int i=24;i>=0;i-=8) v.push_back(x>>i); };
    be(z,(b<<16)|a);
    FILE* f=fopen(path.c_str(),"wb"); if(!f){ perror(path.c_str()); return; }
    fwrite("\x89PNG\r\n\x1a\n",1,8,f);
    auto chunk=[&](const char* t,const std::vector<uint8_t>& d){ std::vector<uint8_t> c; be(c,d.size()); c.insert(c.end(),t,t+4);
      c.insert(c.end(),d.begin(),d.end()); be(c,crc(c.data()+4,c.size()-4)); fwrite(c.data(),1,c.size(),f); };
    std::vector<uint8_t> h; be(h,W); be(h,H); h.insert(h.end(),{8,2,0,0,0});
    chunk("IHDR",h); chunk("IDAT",z); chunk("IEND",{}); fclose(f);
  }
  void press(int b,int dur){ buttons|=1<<b; release[b]=ms()+dur; }
  void tick(){                                       // runs on every 10 ms timer tick
    for(int b=0;b<6;b++) if(release[b]&&ms()>=release[b]){ buttons&=~(1u<<b); release[b]=0; }
    while(next<script.size() && script[next].ms<=ms()){
      Event& e=script[next++];
      if(e.cmd=="press"){ const char* nm[6]={"up","down","left","right","a","b"}; for(int b=0;b<6;b++) if(e.arg==nm[b]) press(b,e.dur); }
      else if(e.cmd=="type"){ for(char c:e.arg) rx.push_back(c); rx.push_back('\n'); }
      else if(e.cmd=="key"){ for(char c:e.arg) keyq.push_back(c); }
      else if(e.cmd=="event") feed(urc,e.arg+"\n");
      else if(e.cmd=="shot"){ png("screenshots/"+e.arg+".png"); printf("[emu] screenshot %s at %llu ms\n",e.arg.c_str(),(unsigned long long)ms()); }
      else if(e.cmd=="quit") power=false;
    }
    if(interactive){ keys(); if(ms()>=lastdraw+50){ lastdraw=ms(); draw(); } std::this_thread::sleep_until(t0+std::chrono::milliseconds(ms())); }
  }
  void keys(){
    char b[64]; int n=::read(0,b,sizeof b);
    for(int i=0;i<n;i++){
      if(b[i]==27){
        if(i+2<n&&b[i+1]=='['){ char k=b[i+2]; i+=2; if(k=='A')press(0,120); if(k=='B')press(1,120); if(k=='D')press(2,120); if(k=='C')press(3,120); }
        else press(5,120); }
      else if(b[i]=='\t') press(5,120);
      else if(b[i]==17) power=false;               // Ctrl-Q
      else { if((b[i]>='0'&&b[i]<='9')||b[i]=='*'||b[i]=='#') keyq.push_back(b[i]);
        if(b[i]==18) feed(urc,"+CLIP:01700000001\n"); else if(b[i]==20) feed(urc,"+CMT:01800000002| Are you there?\n"); else
        if(b[i]=='\r'||b[i]=='\n'||b[i]==' ') press(4,120); rx.push_back(b[i]); }
    }
  }
  void draw(){                                       // repaints only the cells that changed
    static std::vector<uint64_t> shown(SCR_W*SCR_H/2,~0ull);
    std::string o; char t[64]; uint64_t color=~0ull; int at=-1;
    for(int y=0;y<SCR_H/2;y++) for(int x=0;x<SCR_W;x++){
      uint32_t a=pal[ram[fb+2*y*SCR_W+x]], c=pal[ram[fb+(2*y+1)*SCR_W+x]]; uint64_t k=(uint64_t)a<<32|c; int i=y*SCR_W+x;
      if(shown[i]==k) continue;
      shown[i]=k;
      if(at!=i){ snprintf(t,sizeof t,"\x1b[%d;%dH",y+1,x+1); o+=t; }
      if(k!=color){ color=k; snprintf(t,sizeof t,"\x1b[38;2;%u;%u;%u;48;2;%u;%u;%um",a>>16,(a>>8)&255,a&255,c>>16,(c>>8)&255,c&255); o+=t; }
      o+="\u2580"; at=x==SCR_W-1?-1:i+1; }
    snprintf(t,sizeof t,"\x1b[0m\x1b[%d;1H",SCR_H/2+1); o+=t;
    o+="arrows Enter=A Tab=back 0-9=keypad Ctrl-R=ring Ctrl-T=sms Ctrl-Q=off";
    fwrite(o.data(),1,o.size(),stdout); fflush(stdout);
  }
};

int main(int argc,char** argv){
  if(argc<2){ fprintf(stderr,"usage: flyemu flyos.bin [--script file]\n"); return 1; }
  static Board bd;
  std::ifstream img(argv[1],std::ios::binary); if(!img){ perror(argv[1]); return 1; }
  img.read((char*)bd.ram+LOAD_ADDR,APP_ADDR-LOAD_ADDR);
  bd.sd.open("sd.img",std::ios::in|std::ios::out|std::ios::binary);
  printf("[emu] loaded %ld bytes, RAM %u KB\n",(long)img.gcount(),RAM_SIZE/1024);
  if(argc>3&&std::string(argv[2])=="--script"){
    std::ifstream s(argv[3]); if(!s){ perror(argv[3]); return 1; }
    std::string line; while(std::getline(s,line)){ std::istringstream in(line); Event e{0,"","",100};
      if(!(in>>e.ms>>e.cmd)) continue;
      if(e.cmd=="type"||e.cmd=="event"){ std::getline(in>>std::ws,e.arg); } else { in>>e.arg; int d; if(in>>d) e.dur=d; }
      bd.script.push_back(e); }
  } else bd.interactive=isatty(0);
  termios old{};
  if(bd.interactive){ tcgetattr(0,&old); termios r=old; cfmakeraw(&r); r.c_cc[VMIN]=0; r.c_cc[VTIME]=0; tcsetattr(0,TCSANOW,&r); printf("\x1b[2J\x1b[?25l"); }
  static termios saved; saved=old; static bool raw; raw=bd.interactive;
  atexit([]{ if(raw){ tcsetattr(0,TCSANOW,&saved); printf("\x1b[0m\x1b[?25h\n"); } });
  bd.cpu.eip=LOAD_ADDR;
  CPU& c=bd.cpu; c.soft=[&](int v){ if(v==0x80) c.interrupt(bd.vec[1]); else if(v==0x81) c.interrupt(bd.vec[2]); else c.fault("unknown int"); };
  int faults=0;
  while(bd.power){
    if(c.cycles>=bd.nexttick){ bd.tick(); if(c.ifl){ bd.nexttick=c.cycles+HZ/100; c.interrupt(bd.vec[0]); } }
    if(c.halted){ if(!c.ifl) break; c.cycles=bd.nexttick; continue; }     // idle: sleep to next tick
    uint32_t at=c.eip;
    try{ c.step(); }
    catch(CPU::Fault& f){
      fprintf(stderr,"[cpu] fault: %s at eip=%08x\n",f.why,at);
      if(!bd.vec[3]||++faults>20) break;
      c.eip=at; c.interrupt(bd.vec[3]); }
  }
  if(!bd.interactive) printf("[emu] power off: %llu instructions, %u frames, %llu ms virtual\n",(unsigned long long)bd.cpu.cycles,bd.frames,(unsigned long long)bd.ms());
}
