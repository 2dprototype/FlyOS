// Host audio device: decodes MP3 / FLAC / OGG Vorbis / WAV (dr_libs + stb_vorbis), plays 44.1 kHz stereo through the
// emulator's audio stream (or a virtual clock in the headless runner), exposes a 16 band spectrum for visualisers,
// and extracts tags and cover art. The OS drives it through the AUD_* registers.
#pragma once
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include "hostnet.h"
#define DR_WAV_IMPLEMENTATION
#define DR_MP3_IMPLEMENTATION
#define DR_FLAC_IMPLEMENTATION
#define DR_WAV_NO_STDIO
#define DR_MP3_NO_STDIO
#define DR_FLAC_NO_STDIO
#include "../third_party/audio/dr_wav.h"
#include "../third_party/audio/dr_mp3.h"
#include "../third_party/audio/dr_flac.h"
#define STB_VORBIS_NO_STDIO
#define STB_VORBIS_NO_PUSHDATA_API
#include "../third_party/audio/stb_vorbis.c"

struct Tags { std::string title, artist, album, year, track, genre; std::vector<uint8_t> art; };
static inline void utf8_append(std::string& s,uint32_t c){ if(c<0x80) s+=(char)c; else if(c<0x800){ s+=(char)(0xC0|(c>>6)); s+=(char)(0x80|(c&63)); } else if(c<0x10000){ s+=(char)(0xE0|(c>>12)); s+=(char)(0x80|((c>>6)&63)); s+=(char)(0x80|(c&63)); } else { s+=(char)(0xF0|(c>>18)); s+=(char)(0x80|((c>>12)&63)); s+=(char)(0x80|((c>>6)&63)); s+=(char)(0x80|(c&63)); } }
static inline std::string id3_text(const uint8_t* p,size_t n){        // first byte = encoding
  std::string o; if(!n) return o; int enc=p[0]; p++; n--;
  if(enc==0){ for(size_t i=0;i<n&&p[i];i++) utf8_append(o,p[i]); }
  else if(enc==3){ for(size_t i=0;i<n&&p[i];i++) o+=(char)p[i]; }
  else { bool be=enc==2; size_t i=0; if(enc==1&&n>=2){ if(p[0]==0xFE&&p[1]==0xFF){ be=true; i=2; } else if(p[0]==0xFF&&p[1]==0xFE){ be=false; i=2; } }
    for(;i+1<n;i+=2){ uint32_t c=be?(p[i]<<8)|p[i+1]:(p[i+1]<<8)|p[i]; if(!c) break; if(c>=0xD800&&c<0xDC00&&i+3<n){ uint32_t d=be?(p[i+2]<<8)|p[i+3]:(p[i+3]<<8)|p[i+2]; c=0x10000+((c-0xD800)<<10)+(d-0xDC00); i+=2; } utf8_append(o,c); } }
  return o; }
static inline void vorbis_comments(const uint8_t* p,size_t n,Tags& t){
  if(n<8) return; size_t i=0; auto le=[&](size_t o){ return (uint32_t)(p[o]|(p[o+1]<<8)|(p[o+2]<<16)|((uint32_t)p[o+3]<<24)); };
  uint32_t vl=le(i); i+=4+vl; if(i+4>n) return; uint32_t cnt=le(i); i+=4;
  for(uint32_t k=0;k<cnt&&i+4<=n;k++){ uint32_t l=le(i); i+=4; if(i+l>n) break; std::string s((const char*)p+i,l); i+=l; size_t eq=s.find('='); if(eq==std::string::npos) continue;
    std::string key=s.substr(0,eq), val=s.substr(eq+1); for(auto& c:key) c=(char)toupper((unsigned char)c);
    if(key=="TITLE") t.title=val; else if(key=="ARTIST") t.artist=val; else if(key=="ALBUM") t.album=val; else if(key=="DATE"||key=="YEAR") t.year=val.substr(0,4); else if(key=="TRACKNUMBER") t.track=val; else if(key=="GENRE") t.genre=val; } }
static inline bool parse_tags(const uint8_t* d,size_t n,Tags& t){
  if(n>=10&&!memcmp(d,"ID3",3)){
    int ver=d[3]; size_t sz=((d[6]&0x7F)<<21)|((d[7]&0x7F)<<14)|((d[8]&0x7F)<<7)|(d[9]&0x7F); size_t i=10, end=std::min(n,sz+10);
    if(d[5]&0x40&&i+4<=end){ size_t es=ver==4?((d[i]&0x7F)<<21)|((d[i+1]&0x7F)<<14)|((d[i+2]&0x7F)<<7)|(d[i+3]&0x7F):((size_t)d[i]<<24)|(d[i+1]<<16)|(d[i+2]<<8)|d[i+3]; i+=ver==4?es:es+4; }
    while(ver>=3&&i+10<=end&&d[i]){ char id[5]={(char)d[i],(char)d[i+1],(char)d[i+2],(char)d[i+3],0}; size_t fs=ver==4?((d[i+4]&0x7F)<<21)|((d[i+5]&0x7F)<<14)|((d[i+6]&0x7F)<<7)|(d[i+7]&0x7F):((size_t)d[i+4]<<24)|(d[i+5]<<16)|(d[i+6]<<8)|d[i+7];
      const uint8_t* fp=d+i+10; if(i+10+fs>end||!fs) break; std::string s(id);
      if(s=="TIT2") t.title=id3_text(fp,fs); else if(s=="TPE1") t.artist=id3_text(fp,fs); else if(s=="TALB") t.album=id3_text(fp,fs); else if(s=="TYER"||s=="TDRC") t.year=id3_text(fp,fs).substr(0,4);
      else if(s=="TRCK") t.track=id3_text(fp,fs); else if(s=="TCON") t.genre=id3_text(fp,fs);
      else if(s=="APIC"&&fs>12&&t.art.empty()){ size_t k=1; while(k<fs&&fp[k]) k++; k+=2; int enc=fp[0]; if(k<fs){ if(enc==1||enc==2){ while(k+1<fs&&(fp[k]||fp[k+1])) k+=2; k+=2; } else { while(k<fs&&fp[k]) k++; k++; } } if(k<fs) t.art.assign(fp+k,fp+fs); }
      i+=10+fs; }
    return true; }
  if(n>=4&&!memcmp(d,"fLaC",4)){ size_t i=4; while(i+4<=n){ bool last=d[i]&0x80; int ty=d[i]&0x7F; size_t l=((size_t)d[i+1]<<16)|(d[i+2]<<8)|d[i+3]; i+=4; if(i+l>n) break;
      if(ty==4) vorbis_comments(d+i,l,t);
      else if(ty==6&&t.art.empty()&&l>32){ const uint8_t* p=d+i; auto be=[&](size_t o){ return (size_t)((uint32_t)p[o]<<24|p[o+1]<<16|p[o+2]<<8|p[o+3]); }; size_t o=4; size_t ml=be(o); o+=4+ml; if(o+4>l) { i+=l; if(last) break; continue; } size_t dl=be(o); o+=4+dl+16; if(o+4<=l){ size_t al=be(o); o+=4; if(o+al<=l) t.art.assign(p+o,p+o+al); } }
      i+=l; if(last) break; } return true; }
  if(n>=4&&!memcmp(d,"OggS",4)){ size_t lim=std::min<size_t>(n,200000); for(size_t i=0;i+7<lim;i++) if(d[i]==3&&!memcmp(d+i+1,"vorbis",6)){ vorbis_comments(d+i+7,lim-i-7,t); break; } return true; }
  if(n>=128&&!memcmp(d+n-128,"TAG",3)){ auto f=[&](int o,int l){ std::string s((const char*)d+n-128+o,l); while(!s.empty()&&(s.back()==0||s.back()==' ')) s.pop_back(); std::string u; for(unsigned char c:s) utf8_append(u,c); return u; }; t.title=f(3,30); t.artist=f(33,30); t.album=f(63,30); t.year=f(93,4); return true; }
  return false; }

struct AudioDev {
  enum { IDLE=0, LOADING, PLAYING, PAUSED, ENDED, ERR };
  static const int RATE=44100;
  std::atomic<int> state{IDLE}, gen{0}, vol{80}, latency{0}; std::atomic<uint64_t> pos{0}; std::atomic<bool> flush{false}, busy{false}; bool virt=false;
  std::vector<int16_t> pcm; uint8_t bands[16]={0}; float sm[16]={0};
  uint64_t total() const { return pcm.size()/2; }
  static bool decode(const std::vector<uint8_t>& d,std::vector<int16_t>& out){
    unsigned ch=0, sr=0; uint64_t frames=0; int16_t* p=nullptr; int kind=0;
    if(d.size()>12&&!memcmp(d.data(),"RIFF",4)){ drwav_uint64 f; unsigned c,s; p=drwav_open_memory_and_read_pcm_frames_s16(d.data(),d.size(),&c,&s,&f,nullptr); ch=c; sr=s; frames=f; kind=1; }
    else if(d.size()>4&&!memcmp(d.data(),"fLaC",4)){ drflac_uint64 f; unsigned c,s; p=drflac_open_memory_and_read_pcm_frames_s16(d.data(),d.size(),&c,&s,&f,nullptr); ch=c; sr=s; frames=f; kind=2; }
    else if(d.size()>4&&!memcmp(d.data(),"OggS",4)){ int c,s; short* o=nullptr; int n=stb_vorbis_decode_memory(d.data(),(int)d.size(),&c,&s,&o); if(n>0&&o){ p=o; ch=c; sr=s; frames=n; kind=3; } }
    else { drmp3_config cfg; drmp3_uint64 f; p=drmp3_open_memory_and_read_pcm_frames_s16(d.data(),d.size(),&cfg,&f,nullptr); ch=cfg.channels; sr=cfg.sampleRate; frames=f; kind=4; }
    if(!p||!frames||!ch||!sr){ return false; }
    uint64_t maxf=(uint64_t)sr*60*20; if(frames>maxf) frames=maxf;                 // 20 minutes at most
    uint64_t outf=frames*RATE/sr; out.assign(outf*2,0);
    for(uint64_t i=0;i<outf;i++){ uint64_t si=sr==(unsigned)RATE?i:i*sr/RATE; if(si>=frames) si=frames-1; const int16_t* s=p+si*ch; int16_t l=s[0], r=ch>1?s[1]:s[0]; out[i*2]=l; out[i*2+1]=r; }
    if(kind==1) drwav_free(p,nullptr); else if(kind==2) drflac_free(p,nullptr); else if(kind==3) free(p); else drmp3_free(p,nullptr);
    return true; }
  void start(std::vector<uint8_t> data,bool autoplay){
    int g=++gen; state=LOADING; pos=0; flush=true;
    spawn_job([this,g,d=std::move(data),autoplay]{
      std::vector<int16_t> out; bool ok=decode(d,out); if(g!=gen) return;
      while(busy) {} if(g!=gen) return;
      if(ok){ pcm=std::move(out); pos=0; state=autoplay?PLAYING:PAUSED; } else { pcm.clear(); state=ERR; } }); }
  void command(uint32_t cmd,uint32_t arg){
    if(cmd==1){ if(state==ENDED){ pos=0; } if(state==PAUSED||state==ENDED) state=PLAYING; }
    else if(cmd==2){ if(state==PLAYING){ state=PAUSED; flush=true; } }
    else if(cmd==3){ ++gen; state=IDLE; pos=0; flush=true; }
    else if(cmd==4){ uint64_t t=total(); uint64_t p=(uint64_t)arg*RATE/1000; if(p>=t) p=t?t-1:0; pos=p; flush=true; if(state==ENDED) state=PAUSED; } }
  int pull(int16_t* out,int frames){
    if(state!=PLAYING){ memset(out,0,frames*4); return 0; }
    busy=true; uint64_t p=pos, t=total(); int g=vol*vol*256/10000; int n=0;
    for(;n<frames&&p<t;n++,p++){ out[n*2]=(int16_t)((pcm[p*2]*g)>>8); out[n*2+1]=(int16_t)((pcm[p*2+1]*g)>>8); }
    if(n<frames) memset(out+n*2,0,(frames-n)*4); pos=p; if(p>=t&&t) state=ENDED; busy=false; return n; }
  void virt_advance(int ms){ if(!virt||state!=PLAYING) return; uint64_t p=pos+(uint64_t)ms*RATE/1000, t=total(); if(p>=t){ p=t; state=ENDED; } pos=p; }
  uint32_t pos_ms() const { int64_t p=(int64_t)pos-latency; if(p<0) p=0; return (uint32_t)(p*1000/RATE); }
  uint32_t dur_ms() const { return (uint32_t)(total()*1000/RATE); }
  void update_bands(){                                   // 16 log spaced Goertzel bins over the last 512 samples
    static const int N=512; float x[N]; bool live=state==PLAYING&&pos>N&&pos<=total();
    if(live){ busy=true; uint64_t p=pos; if(p>total()) p=total(); if(p>=(uint64_t)N){ for(int i=0;i<N;i++){ uint64_t k=p-N+i; x[i]=(pcm[k*2]+pcm[k*2+1])*0.5f/32768.0f*(0.5f-0.5f*cosf(6.2831853f*i/N)); } } else live=false; busy=false; }
    for(int b=0;b<16;b++){ float v=0; if(live){ float f=50.0f*powf(12000.0f/50.0f,b/15.0f); float w=2*cosf(6.2831853f*f/RATE), s0=0,s1=0,s2=0; for(int i=0;i<N;i++){ s0=x[i]+w*s1-s2; s2=s1; s1=s0; }
        float pw=s1*s1+s2*s2-w*s1*s2; float m=sqrtf(pw>0?pw:0)/N*8.0f; v=log10f(1.0f+m*60.0f)*0.55f; if(v>1) v=1; }
      sm[b]=v>sm[b]?v:sm[b]*0.86f; bands[b]=(uint8_t)(sm[b]*255); } }
};
