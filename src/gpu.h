// FlyGPU: the display processor. Software rendered at the panel's native pixels so that
// text and shapes stay sharp at every density. The OS only ever works in dp.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <string>
#include <vector>
#define STB_TRUETYPE_IMPLEMENTATION
#include "../third_party/stb/stb_truetype.h"

struct Font { std::vector<unsigned char> data; stbtt_fontinfo info{}; bool ok=false; };
struct Family { std::string name; int regular=-1,bold=-1,light=-1; };

struct Gpu {
  int dpW=360, dpH=720; float density=2.0f;
  int W=720, H=1440;
  std::vector<uint32_t> back, front, wall;
  uint64_t wallKey=~0ull;
  int cx0=0,cy0=0,cx1=0,cy1=0, layerY=0, layerA=256;
  float textScale=1.0f; int family=0;
  std::vector<Font*> fonts; std::vector<Family> families; int mono=-1;
  struct Glyph { int w,h,ox,oy; std::vector<unsigned char> a; };
  std::map<uint64_t,Glyph> cache;
  ~Gpu(){ for(Font* f:fonts) delete f; }

  void resize(int w,int h,float d){
    dpW=std::max(160,std::min(w,2000)); dpH=std::max(160,std::min(h,2000)); density=std::max(0.75f,std::min(d,4.0f));
    W=(int)std::lround(dpW*density); H=(int)std::lround(dpH*density);
    back.assign((size_t)W*H,0xFF000000u); front=back; wallKey=~0ull; cache.clear(); masks.clear(); maskBytes=0; noclip();
  }

  // ---- fonts: every .ttf in the folder. Name-Regular / -Bold / -SemiBold / -Light form a family ----
  int addFont(const std::string& path){
    std::ifstream f(path,std::ios::binary); if(!f) return -1;
    Font* n=new Font; n->data.assign(std::istreambuf_iterator<char>(f),{});
    if(n->data.size()<64 || !stbtt_InitFont(&n->info,n->data.data(),stbtt_GetFontOffsetForIndex(n->data.data(),0))){ delete n; return -1; }
    n->ok=true; fonts.push_back(n); return (int)fonts.size()-1;
  }
  bool loadFonts(const std::string& dir){
    namespace fs=std::filesystem; std::error_code ec; std::vector<fs::path> files;
    for(auto& e:fs::directory_iterator(dir,ec)) if(e.path().extension()==".ttf") files.push_back(e.path());
    std::sort(files.begin(),files.end());
    for(auto& p:files){
      std::string stem=p.stem().string(), name=stem, style="Regular"; size_t d=stem.rfind('-');
      if(d!=std::string::npos){ name=stem.substr(0,d); style=stem.substr(d+1); }
      int id=addFont(p.string()); if(id<0) continue;
      if(name=="JetBrainsMono"){ if(style=="Regular") mono=id; continue; }
      Family* fm=nullptr; for(auto& x:families) if(x.name==name) fm=&x;
      if(!fm){ families.push_back({name}); fm=&families.back(); }
      if(style=="Bold"||style=="SemiBold") fm->bold=id; else if(style=="Light") fm->light=id; else fm->regular=id;
    }
    std::stable_sort(families.begin(),families.end(),[](const Family& a,const Family& b){ return (a.name=="Inter")>(b.name=="Inter"); });
    return !families.empty();
  }
  Font* face(int f){
    if(fonts.empty()) return nullptr;
    if(f==3 && mono>=0) return fonts[mono];
    Family& m=families[(size_t)family%families.size()];
    int id=f==1?m.bold:f==2?m.light:m.regular;
    if(id<0) id=m.regular>=0?m.regular:std::max(m.bold,m.light);
    return fonts[id<0?0:id];
  }

  // ---- pixels ----
  void noclip(){ cx0=cy0=0; cx1=W; cy1=H; }
  void clip(int x,int y,int w,int h){
    cx0=std::max(0,px(x)); cy0=std::max(0,px(y)+layerY); cx1=std::min(W,px(x+w)); cy1=std::min(H,px(y+h)+layerY);
  }
  int px(float dp) const { return (int)std::lround(dp*density); }
  static uint32_t mix(uint32_t d,uint32_t s,int a){        // a: 0..256
    uint32_t rb=d&0xFF00FF, g=d&0x00FF00;
    rb=(rb+((((s&0xFF00FF)-rb)*a)>>8))&0xFF00FF; g=(g+((((s&0x00FF00)-g)*a)>>8))&0x00FF00;
    return 0xFF000000u|rb|g;
  }
  static uint32_t lerp(uint32_t a,uint32_t b,int t){       // includes alpha
    uint32_t o=0; for(int s=0;s<32;s+=8){ int x=(a>>s)&255,y=(b>>s)&255; o|=(uint32_t)(x+(((y-x)*t)>>8))<<s; } return o;
  }
  int alphaOf(uint32_t c) const { int a=c>>24; return ((a+(a>>7))*layerA)>>8; }
  void put(int x,int y,uint32_t c,float cov){
    if(x<cx0||x>=cx1||y<cy0||y>=cy1||cov<=0) return;
    int a=(int)(alphaOf(c)*std::min(cov,1.0f)); if(a<=0) return;
    uint32_t& d=back[(size_t)y*W+x]; d=mix(d,c,a);
  }
  // signed-distance shapes: coverage = clamp(0.5 - distance)
  template<class D,class C> void shape(float x0,float y0,float x1,float y1,D dist,C colour){
    int ax=std::max(cx0,(int)std::floor(x0)-1), ay=std::max(cy0,(int)std::floor(y0)-1);
    int bx=std::min(cx1,(int)std::ceil(x1)+1), by=std::min(cy1,(int)std::ceil(y1)+1);
    for(int y=ay;y<by;y++) for(int x=ax;x<bx;x++){
      float cov=0.5f-dist(x+0.5f,y+0.5f); if(cov>0) put(x,y,colour(x,y),cov); }
  }
  void rect(float x,float y,float w,float h,float r,uint32_t c0,uint32_t c1,int horiz){
    if(w<=0||h<=0) return;
    float X=x*density, Y=y*density+layerY, Wd=w*density, Hd=h*density, R=std::min(r*density,std::min(Wd,Hd)/2);
    int ax=std::max(cx0,(int)std::lround(X)), ay=std::max(cy0,(int)std::lround(Y));
    int bx=std::min(cx1,(int)std::lround(X+Wd)), by=std::min(cy1,(int)std::lround(Y+Hd));
    for(int j=ay;j<by;j++){
      float qy=std::max(std::max(Y+R-(j+0.5f),(j+0.5f)-(Y+Hd-R)),0.0f);
      uint32_t row=c0; if(c0!=c1&&!horiz) row=lerp(c0,c1,std::max(0,std::min(256,(int)((j-Y)*256/Hd))));
      for(int i=ax;i<bx;i++){
        uint32_t c=row; if(c0!=c1&&horiz) c=lerp(c0,c1,std::max(0,std::min(256,(int)((i-X)*256/Wd))));
        float cov=1;
        if(qy>0){ float qx=std::max(std::max(X+R-(i+0.5f),(i+0.5f)-(X+Wd-R)),0.0f);
          if(qx>0) cov=R+0.5f-std::sqrt(qx*qx+qy*qy); }
        put(i,j,c,cov);
      }
    }
  }
  void line(float x0,float y0,float x1,float y1,float w,uint32_t c){        // round caps
    float D=density/16.0f; x0*=D;x1*=D; y0=y0*D+layerY; y1=y1*D+layerY; float r=std::max(0.6f,w*D/2);
    float dx=x1-x0,dy=y1-y0,l2=dx*dx+dy*dy;
    shape(std::min(x0,x1)-r,std::min(y0,y1)-r,std::max(x0,x1)+r,std::max(y0,y1)+r,[&](float x,float y){
      float t=l2>0?std::max(0.0f,std::min(1.0f,((x-x0)*dx+(y-y0)*dy)/l2)):0; float ex=x-x0-t*dx,ey=y-y0-t*dy;
      return std::sqrt(ex*ex+ey*ey)-r; },[&](int,int){ return c; });
  }
  void ring(float cx,float cy,float r,float w,uint32_t c,float start=0,float sweep=360){
    cx*=density; cy=cy*density+layerY; r*=density; w*=density;
    shape(cx-r,cy-r,cx+r,cy+r,[&](float x,float y){
      float dx=x-cx,dy=y-cy,d=std::sqrt(dx*dx+dy*dy);
      if(sweep<360){ float a=std::atan2(dx,-dy)*57.29578f-start; a-=360*std::floor(a/360); if(a>sweep) return 1.0f; }
      return w>0?std::fabs(d-(r-w/2))-w/2:d-r; },[&](int,int){ return c; });
  }
  void hex(float cx,float cy,float r,uint32_t c0,uint32_t c1){             // pointy-top, soft corners
    cx*=density; cy=cy*density+layerY; r*=density;
    float round=r*0.16f, ap=r*0.8660254f-round*0.8f;
    shape(cx-r,cy-r,cx+r,cy+r,[&](float x,float y){
      float a=std::fabs(x-cx), b=std::fabs(y-cy);       // flat sides left and right
      float d=std::max(a, a*0.5f+b*0.8660254f)-ap;
      return d-round*0.8f; },[&](int x,int y){
      int t=(int)(((x-cx)+(y-cy)+r*1.4f)*256/(2.8f*r)); return lerp(c0,c1,std::max(0,std::min(256,t))); });
  }

  // ---- text ----
  static uint32_t utf8(const char*& s){
    unsigned char c=*s++; if(c<0x80) return c;
    int n=c>=0xF0?3:c>=0xE0?2:c>=0xC0?1:0; uint32_t u=c&(0x3F>>n);
    while(n-- && (*s&0xC0)==0x80) u=(u<<6)|(*s++&0x3F); return u;
  }
  const Glyph& glyph(Font* f,int fontKey,int size,uint32_t cp){
    uint64_t k=((uint64_t)fontKey<<48)|((uint64_t)size<<32)|cp; auto it=cache.find(k); if(it!=cache.end()) return it->second;
    if(cache.size()>4000) cache.clear();
    Glyph g{0,0,0,0,{}}; float sc=stbtt_ScaleForMappingEmToPixels(&f->info,(float)size);
    unsigned char* b=stbtt_GetCodepointBitmap(&f->info,sc,sc,(int)cp,&g.w,&g.h,&g.ox,&g.oy);
    if(b){ g.a.assign(b,b+g.w*g.h); stbtt_FreeBitmap(b,nullptr); } else g.w=g.h=0;
    return cache.emplace(k,std::move(g)).first->second;
  }
  // advance width in pixels
  float advance(Font* f,float sc,uint32_t cp,uint32_t next){
    int a,l; stbtt_GetCodepointHMetrics(&f->info,(int)cp,&a,&l);
    return (a+(next?stbtt_GetCodepointKernAdvance(&f->info,(int)cp,(int)next):0))*sc;
  }
  int sizePx(int dp) const { return std::max(6,(int)std::lround(dp*density*textScale)); }
  float widthPx(const std::string& s,int dp,int fc){
    Font* f=face(fc); if(!f) return 0; int size=sizePx(dp); float sc=stbtt_ScaleForMappingEmToPixels(&f->info,(float)size),w=0;
    for(const char* p=s.c_str();*p;){ uint32_t c=utf8(p); const char* q=p; uint32_t n=*q?utf8(q):0; w+=advance(f,sc,c,n); }
    return w;
  }
  int measure(const std::string& s,int dp,int fc){ return (int)std::ceil(widthPx(s,dp,fc)/density); }
  // y is the top of the line box; a line box is 1.25 x size tall
  void text(int x,int y,int dp,uint32_t col,int fc,std::string s,int maxw){
    Font* f=face(fc); if(!f) return;
    if(maxw>0 && widthPx(s,dp,fc)>maxw*density){
      while(!s.empty() && widthPx(s+"\xE2\x80\xA6",dp,fc)>maxw*density){
        while(!s.empty() && (s.back()&0xC0)==0x80) s.pop_back(); if(!s.empty()) s.pop_back(); }
      s+="\xE2\x80\xA6";
    }
    int size=sizePx(dp); float sc=stbtt_ScaleForMappingEmToPixels(&f->info,(float)size);
    int asc,desc,gap; stbtt_GetFontVMetrics(&f->info,&asc,&desc,&gap);
    float pen=x*density; int base=(int)std::lround(y*density + dp*density*0.625f + (asc+desc)*sc/2)+layerY;
    int key=0; for(size_t i=0;i<fonts.size();i++) if(fonts[i]==f) key=(int)i;
    for(const char* p=s.c_str();*p;){
      uint32_t c=utf8(p); const char* q=p; uint32_t n=*q?utf8(q):0;
      const Glyph& g=glyph(f,key,size,c); int gx=(int)std::lround(pen)+g.ox, gy=base+g.oy;
      for(int j=0;j<g.h;j++) for(int i=0;i<g.w;i++) if(g.a[j*g.w+i]) put(gx+i,gy+j,col,g.a[j*g.w+i]/255.0f);
      pen+=advance(f,sc,c,n);
    }
  }

  // ---- effects ----
  void blur(int x,int y,int w,int h,int r){          // frosted glass: three-pass box blur inside a rect
    int ax=std::max(cx0,px(x)), ay=std::max(cy0,px(y)+layerY), bx=std::min(cx1,px(x+w)), by=std::min(cy1,px(y+h)+layerY);
    int R=std::max(1,px(r)/2); if(bx-ax<2||by-ay<2) return;
    std::vector<uint32_t> line(std::max(bx-ax,by-ay));
    auto pass=[&](uint32_t* p,int n,int step){
      for(int i=0;i<n;i++) line[i]=p[(size_t)i*step];
      uint32_t sr=0,sg=0,sb=0; int win=2*R+1;
      auto add=[&](int i,int s){ uint32_t c=line[std::max(0,std::min(n-1,i))]; sr+=s*((c>>16)&255); sg+=s*((c>>8)&255); sb+=s*(c&255); };
      for(int i=-R;i<=R;i++) add(i,1);
      for(int i=0;i<n;i++){ p[(size_t)i*step]=0xFF000000u|((sr/win)<<16)|((sg/win)<<8)|(sb/win); add(i+R+1,1); add(i-R,-1); }
    };
    for(int k=0;k<2;k++){
      for(int j=ay;j<by;j++) pass(&back[(size_t)j*W+ax],bx-ax,1);
      for(int i=ax;i<bx;i++) pass(&back[(size_t)ay*W+i],by-ay,W);
    }
  }
  // generative wallpapers: 0 aurora, 1 grid, 2 cells, 3 minimal. Colours come from the theme.
  void wallpaper(int style,uint32_t base,uint32_t accent,uint32_t accent2){
    uint64_t key=((uint64_t)style<<56)^((uint64_t)base<<24)^((uint64_t)accent*2654435761u)^((uint64_t)accent2<<8);
    if(key!=wallKey){
      wallKey=key; wall.assign((size_t)W*H,0);
      int lum=(((base>>16)&255)*3+((base>>8)&255)*6+(base&255))/10; bool dark=lum<128;
      for(int y=0;y<H;y++) for(int x=0;x<W;x++){
        float u=(float)x/W, v=(float)y/H; uint32_t c=base;
        auto glow=[&](float gx,float gy,float rad,uint32_t col,float k){
          float dx=(u-gx)*W/H*1.6f, dy=v-gy, d=(dx*dx+dy*dy)/(rad*rad); if(d<1) c=mix(c,col,(int)((1-d)*(1-d)*k*256)); };
        if(style==0){ glow(0.95f,0.08f,0.65f,accent,0.55f); glow(0.0f,0.6f,0.55f,accent2,0.35f); glow(0.7f,1.0f,0.5f,accent,0.3f); }
        else if(style==1){
          glow(0.5f,1.15f,0.9f,accent,0.5f); glow(0.5f,-0.2f,0.7f,accent2,0.25f);
          float s=24*density; float fx=std::fmod((float)x,s), fy=std::fmod((float)y,s);
          float lx=std::min(fx,s-fx), ly=std::min(fy,s-fy);
          if(std::min(lx,ly)<std::max(1.0f,density*0.6f)) c=mix(c,accent,dark?18:26);
          if(lx<density*1.4f&&ly<density*1.4f) c=mix(c,accent2,dark?110:140); }
        else if(style==2){ glow(0.5f,0.3f,0.9f,accent,0.4f);
          float s=26*density, row=std::floor(y/(s*0.866f)), ox=((int)row&1)*s/2, col=std::floor((x-ox)/s);
          float dx=x-ox-(col+0.5f)*s, dy=y-(row+0.5f)*s*0.866f, d=std::sqrt(dx*dx+dy*dy);
          float cov=std::max(0.0f,std::min(1.0f,s*0.34f-d)); if(cov>0) c=mix(c,dark?0xFFFFFFFF:accent,(int)(cov*14+(1-v)*10)); }
        else glow(0.5f,-0.1f,1.0f,accent,0.18f);
        static const int by4[16]={0,8,2,10,12,4,14,6,3,11,1,9,15,7,13,5};
        int n=by4[((y&3)<<2)|(x&3)]/8;
        int rr=std::min(255,(int)((c>>16)&255)+n), gg=std::min(255,(int)((c>>8)&255)+n), bb=std::min(255,(int)(c&255)+n);
        wall[(size_t)y*W+x]=0xFF000000u|(rr<<16)|(gg<<8)|bb;
      }
    }
    for(int y=cy0;y<cy1;y++) memcpy(&back[(size_t)y*W+cx0],&wall[(size_t)y*W+cx0],(size_t)std::max(0,cx1-cx0)*4);
  }
  void blit(const uint32_t* src,int sw,int sh,int x,int y,int w,int h,bool alpha=false){
    int X=px(x),Y=px(y)+layerY,Wd=px(w),Hd=px(h); if(Wd<1||Hd<1) return;
    for(int j=std::max(0,cy0-Y);j<Hd&&Y+j<cy1;j++) for(int i=std::max(0,cx0-X);i<Wd&&X+i<cx1;i++)
      { uint32_t c=src[(j*sh/Hd)*sw+i*sw/Wd]; put(X+i,Y+j,alpha?c:(c|0xFF000000u),1); }
  }

  // ---- icon engine: filled polygon icons (compiled from SVG by tools/mkicons.py), cached as coverage masks ----
  struct Mask { int S=0; std::vector<uint8_t> a; };
  std::map<uint64_t,Mask> masks; size_t maskBytes=0;
  const Mask& iconMask(const uint8_t* rec,uint32_t addr,int S,const uint8_t* end){
    uint64_t k=((uint64_t)addr<<20)^(uint64_t)S; auto it=masks.find(k); if(it!=masks.end()) return it->second;
    if(maskBytes>(4u<<20)){ masks.clear(); maskBytes=0; }
    Mask m; m.S=S; m.a.assign((size_t)S*S,0);
    struct E{ float x0,y0,x1,y1; int dir; }; std::vector<E> es; bool eo=rec[0]&1; int ns=rec[1]; const uint8_t* p=rec+2;
    float sc=S/16.0f;
    for(int s=0;s<ns&&p+2<=end;s++){
      int n=p[0]|(p[1]<<8); p+=2; if(p+n*2>end) break; std::vector<std::pair<float,float>> v(n);
      for(int i=0;i<n;i++) v[i]={((p[i*2]/15.0f)-0.5f)*sc,((p[i*2+1]/15.0f)-0.5f)*sc};
      p+=n*2;
      for(int i=0;i<n;i++){ auto a=v[i],b=v[(i+1)%n]; if(a.second==b.second) continue;
        if(a.second<b.second) es.push_back({a.first,a.second,b.first,b.second,1}); else es.push_back({b.first,b.second,a.first,a.second,-1}); }
    }
    const int SUB=8; std::vector<std::pair<float,int>> xs; std::vector<float> acc(S);
    for(int y=0;y<S;y++){
      std::fill(acc.begin(),acc.end(),0.0f);
      for(int sy=0;sy<SUB;sy++){
        float yy=y+(sy+0.5f)/SUB; xs.clear();
        for(auto& e:es) if(yy>=e.y0&&yy<e.y1) xs.push_back({e.x0+(yy-e.y0)*(e.x1-e.x0)/(e.y1-e.y0),e.dir});
        std::sort(xs.begin(),xs.end()); int w=0;
        for(size_t i=0;i+1<xs.size();i++){
          w+=xs[i].second; bool in=eo?(i&1)==0:w!=0; if(!in) continue;
          float xa=std::max(0.0f,xs[i].first), xb=std::min((float)S,xs[i+1].first); if(xb<=xa) continue;
          int ia=(int)xa, ib=(int)xb;
          if(ia==ib) acc[ia]+=xb-xa; else { acc[ia]+=ia+1-xa; for(int x=ia+1;x<ib;x++) acc[x]+=1; if(ib<S) acc[ib]+=xb-ib; }
        }
      }
      for(int x=0;x<S;x++) m.a[(size_t)y*S+x]=(uint8_t)std::min(255.0f,acc[x]*255.0f/SUB+0.5f);
    }
    maskBytes+=m.a.size(); return masks.emplace(k,std::move(m)).first->second;
  }
  void path(const uint8_t* rec,uint32_t addr,const uint8_t* end,float cx,float cy,float size,uint32_t col){
    int S=std::max(4,(int)std::lround(size*density)); if(S>512) return;
    const Mask& m=iconMask(rec,addr,S,end);
    int ox=(int)std::lround(cx*density-S/2.0f), oy=(int)std::lround(cy*density-S/2.0f)+layerY;
    for(int j=0;j<S;j++){ int y=oy+j; if(y<cy0||y>=cy1) continue;
      for(int i=0;i<S;i++){ uint8_t a=m.a[(size_t)j*S+i]; if(a) put(ox+i,y,col,a/255.0f); } }
  }
  void present(){ front.swap(back); back=front; noclip(); layerY=0; layerA=256; }
};
