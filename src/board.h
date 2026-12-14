// FlyBoard devices: GPU, touch/keys, serial, disk, simulated modem, interrupts.
#pragma once
#ifdef _WIN32
  #ifndef WIN32_LEAN_AND_MEAN
  #define WIN32_LEAN_AND_MEAN
  #endif
  #include <winsock2.h>
  #include <ws2tcpip.h>
  typedef SOCKET sock_t;
  #define BAD_SOCK INVALID_SOCKET
  inline void sock_close(sock_t s){ closesocket(s); }
  inline void sock_timeout(sock_t s){ DWORD ms=3000; setsockopt(s,SOL_SOCKET,SO_RCVTIMEO,(const char*)&ms,sizeof ms); setsockopt(s,SOL_SOCKET,SO_SNDTIMEO,(const char*)&ms,sizeof ms); }
#else
  #include <netdb.h>
  #include <sys/socket.h>
  #include <unistd.h>
  typedef int sock_t;
  #define BAD_SOCK (-1)
  inline void sock_close(sock_t s){ close(s); }
  inline void sock_timeout(sock_t s){ timeval tv{3,0}; setsockopt(s,SOL_SOCKET,SO_RCVTIMEO,&tv,sizeof tv); setsockopt(s,SOL_SOCKET,SO_SNDTIMEO,&tv,sizeof tv); }
#endif
#include <cstring>
#include <string>
#include <deque>
#include <fstream>
#include "cpu.h"
#include "hw.h"
#include "gpu.h"
#include "net.h"
#include "hostnet.h"
#include "audio.h"

static HostMon& hostmon(){ static HostMon m; static bool on=false; if(!on){ on=true; m.start(); } return m; }
static PhoneNet& phonenet(){ static PhoneNet n; static bool on=false; if(!on){ on=true; const char* f=getenv("FLYOS_NUMBER"); n.start(hostmon().get().host,f?f:""); } return n; }
static const uint64_t HZ=100000000;              // modelled CPU: 100 MHz

struct Board : Bus {
  std::vector<uint8_t> ramv=std::vector<uint8_t>(RAM_SIZE,0);
  uint8_t* ram=ramv.data();
  CPU cpu{*this};
  Gpu& gpu;
  uint32_t buttons=0, guard=0, vec[4]={0}, lba=0, daddr=0, garg[8]={0}, gres=0, bright=100;
  uint32_t clock_s=36000, clock_date=20260101;   // set by the front end
  uint64_t nexttick=HZ/100; bool power=true, reboot=false; int faults=0; uint32_t frames=0;
  std::fstream sd; std::deque<char> mrx, urc; std::deque<uint32_t> input; std::string mline, last_fault, serial, clipboard;
  std::deque<uint32_t> beeps;
  HostMon& mon=hostmon(); PhoneNet& net=phonenet();
  Fetch fetchj; Wifi wifi; Probe probe; AudioDev audio; HostFS hostfs; uint32_t aud_addr=0, aud_len=0, aud_arg=0; bool airplane=false, btOn=true; uint32_t net_dst=0, net_off=0;
  bool probed=false, sd_dirty=false;
  void service(){                                  // real devices: call every ~10 ms
    if(sd_dirty){ sd.flush(); sd_dirty=false; }
    audio.virt_advance(5); { static int tick=0; if(++tick%4==0) audio.update_bands(); }
    HostInfo h=mon.get(); net.net_up=!airplane&&(h.type[0]!='n'||getenv("FLYOS_FORCE_NET"));
    net.poll(); while(!net.urc.empty()){ feed(urc,net.urc.front()+"\n"); net.urc.pop_front(); } }

  Board(Gpu& g):gpu(g){ g.family=0; g.textScale=1; cpu.soft=[this](int v){ if(v==0x80) cpu.interrupt(vec[1]); else if(v==0x81) cpu.interrupt(vec[2]); else cpu.fault("unknown int"); }; }
  uint64_t ms() const { return cpu.cycles/(HZ/1000); }
  static void feed(std::deque<char>& q,const std::string& s){ q.insert(q.end(),s.begin(),s.end()); }
  static uint32_t pop(std::deque<char>& q){ if(q.empty()) return 0xFFFFFFFFu; uint8_t c=q.front(); q.pop_front(); return c; }
  void event(int type,uint32_t payload){ if(input.size()<256) input.push_back(((uint32_t)type<<24)|(payload&0xFFFFFF)); }
  void key(uint32_t k){ event(EV_KEY,k); }
  void pointer(int type,int x,int y){ x=std::max(0,std::min(x,4095)); y=std::max(0,std::min(y,4095)); event(type,(uint32_t)x|((uint32_t)y<<12)); }

  bool load(const std::string& bin,const std::string& disk){
    std::ifstream img(bin,std::ios::binary); if(!img) return false;
    img.read((char*)ram+LOAD_ADDR,APP_ADDR-LOAD_ADDR);
    sd.open(disk,std::ios::in|std::ios::out|std::ios::binary);
    cpu.eip=LOAD_ADDR; return true;
  }
  // run until the given cycle count, delivering a timer interrupt every 10 ms
  void run(uint64_t until){
    while(power && cpu.cycles<until){
      if(cpu.cycles>=nexttick && cpu.ifl){ nexttick=cpu.cycles+HZ/100; cpu.interrupt(vec[0]); }
      if(cpu.halted){ if(!cpu.ifl){ power=false; break; } cpu.cycles=std::max(cpu.cycles+1,nexttick); continue; }
      uint32_t at=cpu.eip;
      try{ cpu.step(); }
      catch(CPU::Fault& f){
        last_fault=f.why;
        if(!vec[3]||++faults>20){ power=false; break; }
        cpu.eip=at; cpu.interrupt(vec[3]); }
    }
  }
  std::string cstr(uint32_t a){ std::string s; while(a<RAM_SIZE && ram[a] && s.size()<512) s+=(char)ram[a++]; return s; }
  void draw(uint32_t cmd){
    int a[8]; for(int i=0;i<8;i++) a[i]=(int32_t)garg[i];
    auto lim=[](int v){ return std::max(-20000,std::min(v,20000)); };
    if(cmd!=GC_WALL && cmd!=GC_TEXT && cmd!=GC_MEASURE && cmd!=GC_BLIT) for(int i=0;i<4;i++) a[i]=lim(a[i]);
    switch(cmd){
      case GC_RECT: gpu.rect(a[0],a[1],a[2],a[3],a[4],garg[5],garg[5],0); break;
      case GC_GRAD: gpu.rect(a[0],a[1],a[2],a[3],a[4],garg[5],garg[6],a[7]); break;
      case GC_LINE: gpu.line(a[0],a[1],a[2],a[3],a[4],garg[5]); break;
      case GC_RING: gpu.ring(a[0],a[1],a[2],a[3],garg[4]); break;
      case GC_ARC:  gpu.ring(a[0],a[1],a[2],a[3],garg[4],(float)a[5],(float)a[6]); break;
      case GC_HEX:  gpu.hex(a[0],a[1],a[2],garg[3],garg[4]); break;
      case GC_TEXT: gpu.text(lim(a[0]),lim(a[1]),std::max(6,std::min(a[2],160)),garg[3],a[4]&3,cstr(garg[5]),a[6]); break;
      case GC_MEASURE: gres=gpu.measure(cstr(garg[2]),std::max(6,std::min(a[0],160)),a[1]&3); break;
      case GC_BLUR: gpu.blur(a[0],a[1],a[2],a[3],std::min(a[4],40)); cpu.cycles+=2000; break;
      case GC_CLIP: gpu.clip(a[0],a[1],a[2],a[3]); break;
      case GC_NOCLIP: gpu.noclip(); break;
      case GC_WALL: gpu.wallpaper(a[0],garg[1],garg[2],garg[3]); break;
      case GC_BLIT:{ uint32_t src=garg[0]; uint64_t n=(uint64_t)garg[1]*garg[2];
        if(!n || garg[1]>1024 || garg[2]>1024 || (src&3) || src+n*4>RAM_SIZE) cpu.fault("blit out of range");
        gpu.blit((const uint32_t*)(ram+src),a[1],a[2],lim(a[3]),lim(a[4]),lim(a[5]),lim(a[6]),a[7]!=0); break; }
      case GC_PATH:{ uint32_t ad=garg[0]; if(ad<LOAD_ADDR||ad+8>RAM_SIZE) cpu.fault("icon out of range");
        gpu.path(ram+ad,ad,ram+RAM_SIZE,a[1]/16.0f,a[2]/16.0f,a[3]/16.0f,garg[4]); break; }
      case GC_LAYER: gpu.layerY=gpu.px((float)a[0]); gpu.layerA=std::max(0,std::min(a[1],256)); break;
      case GC_FONTNAME:{ uint32_t d=garg[1]; if(d<guard||d>RAM_SIZE-24) cpu.fault("font name out of range");
        std::string n=gpu.families.empty()?"":gpu.families[garg[0]%gpu.families.size()].name;
        memset(ram+d,0,24); memcpy(ram+d,n.data(),std::min<size_t>(23,n.size())); break; }
      case GC_PRESENT: gpu.present(); frames++; break;
    }
    cpu.cycles+=20;
  }
  uint32_t read(uint32_t a,int n) override {
    if(a<RAM_SIZE && a+n<=RAM_SIZE){ uint32_t v=0; memcpy(&v,ram+a,n); return v; }
    if(a>=MMIO) switch(a-MMIO){
      case R_INPUT:{ if(input.empty()) return 0; uint32_t v=input.front(); input.pop_front(); return v; }
      case R_MODEM_RX: return pop(mrx);
      case R_EVENT_RX: return pop(urc);
      case R_TIMER_MS: return (uint32_t)ms();
      case R_BUTTONS: return buttons;
      case R_RTC: return clock_s;
      case R_DATE: return clock_date;
      case R_SCR_W: return gpu.dpW; case R_SCR_H: return gpu.dpH;
      case R_DPI: return (uint32_t)std::lround(160*gpu.density);
      case R_FONTS: return (uint32_t)gpu.families.size();
      case G_RESULT: return gres;
      case AUD_STATE: return (uint32_t)audio.state.load(); case AUD_POS: return audio.pos_ms(); case AUD_DUR: return audio.dur_ms(); case AUD_VOL: return (uint32_t)audio.vol.load();
      case AUD_BANDS: case AUD_BANDS+4: case AUD_BANDS+8: case AUD_BANDS+12: { int b=(int)(a-MMIO-AUD_BANDS); return audio.bands[b]|(audio.bands[b+1]<<8)|(audio.bands[b+2]<<16)|((uint32_t)audio.bands[b+3]<<24); }
      case R_NET_STATE: return (uint32_t)fetchj.state.load();
      case R_NET_SIZE: return fetchj.state==2?fetchj.size():0;
      case R_NET_KIND: return (uint32_t)fetchj.kind; case R_NET_W: return (uint32_t)fetchj.w; case R_NET_H: return (uint32_t)fetchj.h;
      default: return 0; }
    cpu.fault("bad memory read");
  }
  void write(uint32_t a,uint32_t v,int n) override {
    if(a<RAM_SIZE && a+n<=RAM_SIZE){ if(a<guard) cpu.fault("write to protected memory"); memcpy(ram+a,&v,n); return; }
    if(a<MMIO) cpu.fault("bad memory write");
    uint32_t r=a-MMIO;
    if(r>=G_ARG && r<G_ARG+32){ garg[(r-G_ARG)/4]=v; return; }
    switch(r){
      case R_UART_TX: if(serial.size()<65536) serial+=(char)v; break;
      case R_POWER: power=false; reboot=v==2; break;
      case R_GUARD: guard=v; break;
      case R_BRIGHT: bright=std::max(20u,std::min(v,100u)); break;
      case R_TEXTSCALE: gpu.textScale=std::max(80u,std::min(v,140u))/100.0f; break;
      case R_FONT: gpu.family=(int)(v%16); break;
      case R_BEEP: if(beeps.size()<8) beeps.push_back(v); break;
      case R_CLIP_SET: clipboard=cstr(v); break;
      case R_VEC_TIMER: vec[0]=v; break; case R_VEC_SYS: vec[1]=v; break; case R_VEC_YIELD: vec[2]=v; break; case R_VEC_FAULT: vec[3]=v; break;
      case R_DISK_LBA: lba=v; break; case R_DISK_ADDR: daddr=v; break;
      case R_DISK_CMD:
        if(daddr>RAM_SIZE-512||daddr<guard) cpu.fault("disk dma out of range");
        sd.clear();
        if(v==1){ memset(ram+daddr,0,512); sd.seekg((std::streamoff)lba*512); sd.read((char*)ram+daddr,512); }
        else { sd.seekp((std::streamoff)lba*512); sd.write((char*)ram+daddr,512); sd_dirty=true; }
        cpu.cycles+=2000; break;
      case R_MODEM_TX: if(v=='\n'){ modem(mline); mline.clear(); } else if(mline.size()<1500) mline+=(char)v; break;
      case AUD_ADDR: aud_addr=v; break; case AUD_LEN: aud_len=v; break; case AUD_ARG: aud_arg=v; break; case AUD_VOL: audio.vol=std::min(v,100u); break;
      case AUD_CMD:
        if(v==5){ if(aud_addr>=guard&&(uint64_t)aud_addr+aud_len<=RAM_SIZE&&aud_len) audio.start(std::vector<uint8_t>(ram+aud_addr,ram+aud_addr+aud_len),aud_arg&1); else audio.state=AudioDev::ERR; }
        else if(v==6){ std::string full; std::string rel=cstr(aud_addr); std::vector<uint8_t> b; bool ok=hostfs.full(rel,full); if(ok){ FILE* f=fopen(full.c_str(),"rb"); if(f){ fseek(f,0,SEEK_END); long sz=ftell(f); fseek(f,0,SEEK_SET); if(sz>0&&sz<(64l<<20)){ b.resize(sz); ok=fread(b.data(),1,sz,f)==(size_t)sz; } else ok=false; fclose(f); } else ok=false; }
          if(ok) audio.start(std::move(b),aud_arg&1); else audio.state=AudioDev::ERR; }
        else audio.command(v,aud_arg); break;
      case R_NET_DST: net_dst=v; break; case R_NET_OFF: net_off=v; break;
      case R_NET_GO:{ if(fetchj.state!=2||net_dst<guard||(uint64_t)net_dst+v>RAM_SIZE) break; uint32_t sz=fetchj.size();
        if(net_off<sz){ uint32_t n=std::min(v,sz-net_off); memcpy(ram+net_dst,fetchj.data()+net_off,n); } break; }
      case G_CMD: draw(v); break;
    }
  }
  static sock_t dial(const std::string& host,const std::string& port){
    addrinfo hints{}, *res=nullptr; hints.ai_family=AF_INET; hints.ai_socktype=SOCK_STREAM;
    if(getaddrinfo(host.c_str(),port.c_str(),&hints,&res)) return BAD_SOCK;
    sock_t s=socket(res->ai_family,res->ai_socktype,res->ai_protocol);
    if(s!=BAD_SOCK){ sock_timeout(s); if(connect(s,res->ai_addr,(int)res->ai_addrlen)){ sock_close(s); s=BAD_SOCK; } }
    freeaddrinfo(res); return s;
  }
  void modem(const std::string& c){                  // modem backed by the host: real network, UDP phone network
    std::string rep="OK\n"; HostInfo h=mon.get(); bool up=!airplane&&(h.type[0]!='n'||getenv("FLYOS_FORCE_NET")); if(!probed){ probed=true; probe.start(); }
    if(c.rfind("AT+CUSD=",0)==0) rep="+CME: NO SIM CARD\nERROR\n";
    else if(c=="AT+CSQ"){ int q=!up?99:h.type[0]=='w'?h.signal*31/100:31; rep="+CSQ: "+std::to_string(q)+",0\nOK\n"; }
    else if(c=="AT+CBC") rep="+CBC: "+std::to_string(h.charging)+","+std::to_string(h.battery)+"\nOK\n";
    else if(c=="AT+NET?") rep=std::string("+NET:")+(up&&h.type[0]=='n'?"eth":h.type)+"|"+h.name+"|"+h.ip+"|"+std::to_string(h.signal)+"|"+std::to_string(net.peers.size())+"\nOK\n";
    else if(c=="AT+CNUM") rep="+CNUM: "+net.number+"\nOK\n";
    else if(c=="AT+HOST") rep=std::string("+HOST: ")+h.host+"\nOK\n";
    else if(c.rfind("ATD",0)==0){ std::string n=c.substr(3); if(!n.empty()&&n.back()==';') n.pop_back(); std::string why=net.dial(n); if(!why.empty()) rep="+CME: "+why+"\nERROR\n"; }
    else if(c=="ATA") net.answer();
    else if(c=="ATH") net.hangup();
    else if(c.rfind("AT+CMGS=",0)==0){ std::string a=c.substr(8); size_t i=a.find(','); if(i==std::string::npos||!net.sms(a.substr(0,i),a.substr(i+1))) rep="+CME: NOT DELIVERED\nERROR\n"; }
    else if(c=="AT+WIFISCAN"){ wifi.do_scan(h.type[0]=='w'?h.name:""); }
    else if(c=="AT+WIFI?"){ std::string r="+WIFI:"+std::to_string(wifi.scan.load())+"|"+(airplane?"0":wifi.radio?"1":"0")+"|"+(h.type[0]=='w'?h.name:"")+"|"+(wifi.scan==2?wifi.scanmsg:"")+"\n";
      if(wifi.scan==2) for(auto& n:wifi.nets) r+=n.ssid+"|"+std::to_string(n.sig)+"|"+(n.open?"0":"1")+"|"+(n.saved?"1":"0")+"|"+(h.type[0]=='w'&&n.ssid==h.name?"1":"0")+"\n"; rep=r+"OK\n"; }
    else if(c.rfind("AT+WIFICONN=",0)==0){ std::string a=c.substr(12); size_t i=a.find('\x01'); std::string ss=a.substr(0,i), pw=i==std::string::npos?"":a.substr(i+1), sec="WPA2-Personal";
      for(auto& n:wifi.nets) if(n.ssid==ss) sec=n.sec; if(pw.empty()&&sec!="Open"){ bool sv=false; for(auto& n:wifi.nets) if(n.ssid==ss&&n.saved) sv=true; if(!sv) sec="Open"; }
      if(airplane){ wifi.msg="Airplane mode is on"; wifi.job=3; } else wifi.connect(ss,pw,sec); }
    else if(c=="AT+WIFIDISC") wifi.disconnect();
    else if(c.rfind("AT+WIFIFORGET=",0)==0) wifi.forget(c.substr(14));
    else if(c=="AT+WIFIJOB?"){ int j=wifi.job; rep="+WIFIJOB:"+std::to_string(j)+"|"+wifi.msg+"\nOK\n"; if(j>=2) wifi.job=0; }
    else if(c.rfind("AT+AIRPLANE=",0)==0){ airplane=c[12]=='1'; if(airplane) wifi.nets.clear(); }
    else if(c.rfind("AT+BT=",0)==0) btOn=c[6]=='1';
    else if(c=="AT+BT?") rep=std::string("+BT:")+std::to_string(probe.bt.load())+"|"+(btOn&&!airplane?"1":"0")+"|"+probe.btname+"\nOK\n";
    else if(c.rfind("AT+DNS=",0)==0){ std::string ip=up?dns_lookup(c.substr(7)):""; rep=ip.empty()?"ERROR\n":"+DNS: "+ip+"\nOK\n"; }
    else if(c.rfind("AT+FETCH=",0)==0||c.rfind("AT+IMG=",0)==0){ bool img=c[3]=='I'; std::string a=c.substr(img?7:9); int mw=0;
      if(img){ size_t i=a.find(','); mw=atoi(a.c_str()); a=i==std::string::npos?"":a.substr(i+1); }
      if(!up||a.empty()) rep="ERROR\n"; else fetchj.start(a,mw); }
    else if(c=="AT+FETCHCANCEL"){ fetchj.gen++; fetchj.state=0; }
    else if(c.rfind("AT+PING=",0)==0){ auto t0=std::chrono::steady_clock::now(); sock_t s=up?dial(c.substr(8),"80"):BAD_SOCK; if(s==BAD_SOCK) rep="ERROR\n"; else { sock_close(s);
      long ms=(long)std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now()-t0).count(); rep="reply from "+c.substr(8)+" time="+std::to_string(ms)+"ms (tcp/80)\nOK\n"; } }
    else if(c.rfind("AT+HLS=",0)==0) rep=hostfs.ls(c.substr(7));
    else if(c.rfind("AT+HSTAT=",0)==0) rep=hostfs.stat(c.substr(9));
    else if(c=="AT+HINFO") rep=std::string("+HINFO:")+(hostfs.root.empty()?"0":"1")+"|"+hostfs.root+"\nOK\n";
    else if(c.rfind("AT+HGET=",0)==0){ std::string a=c.substr(8), rel=a; uint64_t off=0,len=0; size_t k=a.find(','); if(k!=std::string::npos){ rel=a.substr(0,k); off=strtoull(a.c_str()+k+1,0,10); size_t k2=a.find(',',k+1); if(k2!=std::string::npos) len=strtoull(a.c_str()+k2+1,0,10); }
      std::string full; if(!hostfs.full(rel,full)) rep="ERROR\n"; else fetchj.start_file(full,off,len); }
    else if(c.rfind("AT+HPUT=",0)==0){ std::string a=c.substr(8); size_t k1=a.find(','), k2=k1==std::string::npos?k1:a.find(',',k1+1), k3=k2==std::string::npos?k2:a.find(',',k2+1);
      if(k3==std::string::npos) rep="ERROR\n"; else { uint32_t ad=(uint32_t)strtoul(a.c_str(),0,10), ln=(uint32_t)strtoul(a.c_str()+k1+1,0,10); bool app=a[k2+1]=='1';
        if(ln&&(ad<guard||(uint64_t)ad+ln>RAM_SIZE)) rep="ERROR\n"; else if(!hostfs.put(a.substr(k3+1),ln?ram+ad:nullptr,ln,app)) rep="ERROR\n"; } }
    else if(c.rfind("AT+HMKDIR=",0)==0){ if(!hostfs.mkdir(c.substr(10))) rep="ERROR\n"; }
    else if(c.rfind("AT+HDEL=",0)==0){ if(!hostfs.del(c.substr(8))) rep="ERROR\n"; }
    else if(c.rfind("AT+HREN=",0)==0){ std::string a=c.substr(8); size_t k=a.find('|'); if(k==std::string::npos||!hostfs.ren(a.substr(0,k),a.substr(k+1))) rep="ERROR\n"; }
    else if(c.rfind("AT+TAGS=",0)==0||c.rfind("AT+ART=",0)==0||c.rfind("AT+IMGMEM=",0)==0){ bool art=c[3]=='A', raw=c[3]=='I'; std::string a=c.substr(art?7:raw?10:8); uint32_t ad=(uint32_t)strtoul(a.c_str(),0,10); size_t k=a.find(','); uint32_t ln=k==std::string::npos?0:(uint32_t)strtoul(a.c_str()+k+1,0,10); size_t k2=k==std::string::npos?k:a.find(',',k+1); int mw=k2==std::string::npos?256:atoi(a.c_str()+k2+1);
      if(!ln||ad<guard||(uint64_t)ad+ln>RAM_SIZE) rep="ERROR\n"; else { Tags t; bool ok=raw?false:parse_tags(ram+ad,ln,t);
        auto clean=[](std::string s){ for(auto& ch:s) if(ch=='|'||ch=='\n'||ch=='\r') ch=' '; return s; };
        if(raw){ fetchj.start_image_bytes(std::vector<uint8_t>(ram+ad,ram+ad+ln),mw); }
        else if(art){ if(!ok||t.art.empty()) rep="ERROR\n"; else fetchj.start_image_bytes(std::move(t.art),mw); }
        else rep="+TAGS:"+clean(t.title)+"|"+clean(t.artist)+"|"+clean(t.album)+"|"+clean(t.year)+"|"+clean(t.track)+"|"+clean(t.genre)+"|"+(t.art.empty()?"0":"1")+"\nOK\n"; } }
    else if(c.rfind("AT+HTTPGET=",0)==0&&up){
      std::string a=c.substr(11); size_t i=a.find(','), j=i==std::string::npos?i:a.find(',',i+1); sock_t s=BAD_SOCK;
      if(j!=std::string::npos) s=dial(a.substr(0,i),a.substr(i+1,j-i-1));
      if(s==BAD_SOCK) rep="ERROR\n"; else {
        std::string q="GET "+a.substr(j+1)+" HTTP/1.0\r\nHost: "+a.substr(0,i)+"\r\n\r\n", in; send(s,q.data(),(int)q.size(),0);
        char b[512]; int n; while(in.size()<3000 && (n=(int)recv(s,b,sizeof b,0))>0) in.append(b,n); sock_close(s);
        size_t body=in.find("\r\n\r\n"); rep=body==std::string::npos?"ERROR\n":in.substr(body+4,2800); } }
    else if(c.rfind("AT",0)!=0) rep="ERROR\n";
    feed(mrx,rep+"\x04");
  }
};
