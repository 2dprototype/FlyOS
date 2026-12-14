// Headless runner for tests and screenshots.  usage: flyemu-headless flyos.bin sd.img fontdir script outdir
#include "board.h"
#include <cstdio>
#include <memory>
#include <sstream>

static uint32_t crc(const uint8_t* p,size_t n){ uint32_t c=~0u; while(n--){ c^=*p++; for(int k=0;k<8;k++) c=(c>>1)^(0xEDB88320u&-(c&1)); } return ~c; }
static void png(const std::string& path,const Gpu& g){
  std::vector<uint8_t> raw; for(int y=0;y<g.H;y++){ raw.push_back(0); for(int x=0;x<g.W;x++){ uint32_t c=g.front[(size_t)y*g.W+x];
      raw.push_back(c>>16); raw.push_back(c>>8); raw.push_back(c); } }
  std::vector<uint8_t> z={0x78,0x01};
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
  std::vector<uint8_t> h; be(h,g.W); be(h,g.H); h.insert(h.end(),{8,2,0,0,0});
  chunk("IHDR",h); chunk("IDAT",z); chunk("IEND",{}); fclose(f);
}

int main(int argc,char** argv){
  if(argc<6){ fprintf(stderr,"usage: %s flyos.bin sd.img fontdir script outdir\n",argv[0]); return 1; }
  static Gpu gpu; if(!gpu.loadFonts(argv[3])){ fprintf(stderr,"no fonts\n"); return 1; }
  gpu.resize(360,720,2);
  auto bd=std::make_unique<Board>(gpu); if(!bd->load(argv[1],argv[2])) return 1; bd->audio.virt=true; if(const char* sh=getenv("FLYOS_SHARE")) bd->hostfs.root=sh;
  std::ifstream s(argv[4]); std::string line; size_t logged=0;
  auto run=[&](int ms){ for(int i=0;i<ms/5&&bd->power;i++){ bd->run(bd->cpu.cycles+HZ/200); bd->service();
      if(bd->serial.size()>logged){ fputs(bd->serial.c_str()+logged,stdout); logged=bd->serial.size(); } } };
  while(std::getline(s,line)){
    std::istringstream in(line); std::string c; if(!(in>>c)||c[0]=='#') continue;
    if(c=="wait"){ int ms; in>>ms; run(ms); }
    else if(c=="tap"){ int x,y; in>>x>>y; bd->pointer(EV_DOWN,x,y); run(60); bd->pointer(EV_UP,x,y); run(440); }
    else if(c=="drag"){ int x,y,x2,y2; in>>x>>y>>x2>>y2; bd->pointer(EV_DOWN,x,y); run(40);
      for(int i=1;i<=8;i++){ bd->pointer(EV_MOVE,x+(x2-x)*i/8,y+(y2-y)*i/8); run(30); } bd->pointer(EV_UP,x2,y2); run(300); }
    else if(c=="key"){ std::string k; in>>k;
      if(k=="back") bd->event(EV_BACK,0);
      else bd->key(k=="home"?(uint32_t)K_HOME:k=="recents"?(uint32_t)K_RECENTS:k=="enter"?(uint32_t)K_ENTER:k=="up"?(uint32_t)K_UP:
                   k=="down"?(uint32_t)K_DOWN:k=="left"?(uint32_t)K_LEFT:k=="right"?(uint32_t)K_RIGHT:k=="bksp"?(uint32_t)K_BACKSPACE:(uint32_t)k[0]);
      run(400); }
    else if(c=="type"){ std::string t; std::getline(in>>std::ws,t); for(unsigned char ch:t){ bd->key(ch); run(20); } run(200); }
    else if(c=="event"){ std::string t; std::getline(in>>std::ws,t); Board::feed(bd->urc,t+"\n"); run(600); }
    else if(c=="screen"){ int w,h; float d; in>>w>>h>>d; gpu.resize(w,h,d); run(600); }
    else if(c=="shot"){ std::string n; in>>n; png(std::string(argv[5])+"/"+n+".png",gpu); printf("[shot] %s\n",n.c_str()); }
  }
  printf("[end] power=%d frames=%u ms=%llu fault=%s\n",bd->power,bd->frames,(unsigned long long)bd->ms(),bd->last_fault.c_str());
}
