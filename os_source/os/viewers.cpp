// Image viewer (decoded by the host) and a scrolling text viewer for large files.
#include "ui.h"
static const char* leafname(const char* p){ const char* n=p; for(const char* s=p;*s;s++) if(*s=='/') n=s+1; return n; }
// ---------- images
struct Pic { u32* px; int w,h; };
static bool load_pic(const char* path,Pic& pic){
  u32 sz=0; if(fs_stat(path,&sz)!=1||!sz||sz>12u*1024*1024) return false; char* b=(char*)kalloc(sz+1); if(!b) return false; int k=fs_read(path,b,sz); if(k<=0){ kfree(b); return false; }
  int dpi=(int)reg(R_DPI); if(dpi<=0) dpi=320; int maxw=SW()*dpi/160; if(maxw>1400) maxw=1400; Str c; c.s("AT+IMGMEM=").d((int)(u32)b).c(',').d(k).c(',').d(maxw);
  bool ok=modem(c.b); kfree(b); if(!ok) return false;
  for(u32 t0=millis();;){ u32 st=reg(R_NET_STATE); if(st==2) break; if(st!=1||millis()-t0>20000) return false; page(leafname(path)); g_arc(SW()/2,SH()/2,20,4,th.accent,(millis()/4)%360,100); if(!frame()) return false; }
  pic.w=(int)reg(R_NET_W); pic.h=(int)reg(R_NET_H); u32 bytes=(u32)pic.w*pic.h*4; if(!bytes||bytes>heap_free()-300000) return false; pic.px=(u32*)kalloc(bytes); if(!pic.px) return false;
  reg(R_NET_DST)=(u32)pic.px; reg(R_NET_OFF)=0; reg(R_NET_GO)=bytes; return true; }
void view_image(const char* path){
  char cur[192]; str_cpy(cur,path,192); Pic pic={0,0,0}; int zoom=100, panx=0, pany=0; bool failed=false; bool info=false; ui_reset();
  if(!load_pic(cur,pic)) failed=true;
  bool drag=false; int lx=0,ly=0;
  for(;;){
    int top=page(leafname(cur)), W=SW(), bot=bottom(); int vy=top, vh=bot-top-56; g_rect(0,vy,W,vh,0,0xFF0B0B10);
    if(failed||!pic.px) g_center(W/2,vy+vh/2-10,failed?"This image could not be opened":"Loading...",15,th.dim);
    else { int fw=W, fh=pic.h*W/pic.w; if(fh>vh){ fh=vh; fw=pic.w*vh/pic.h; } int dw=fw*zoom/100, dh=fh*zoom/100;
      if(in.down&&in.y>=vy&&in.y<vy+vh){ if(drag){ panx+=in.x-lx; pany+=in.y-ly; } drag=true; lx=in.x; ly=in.y; } else drag=false;
      int maxx=dw>W?(dw-W)/2:0, maxy=dh>vh?(dh-vh)/2:0; if(panx>maxx) panx=maxx; if(panx<-maxx) panx=-maxx; if(pany>maxy) pany=maxy; if(pany<-maxy) pany=-maxy; if(zoom==100){ panx=0; pany=0; }
      g_clip(0,vy,W,vh); g_blita(pic.px,pic.w,pic.h,(W-dw)/2+panx,vy+(vh-dh)/2+pany,dw,dh); g_noclip(); }
    // toolbar
    int by=bot-56; g_rect(0,by,W,56,0,fade(th.bg,240)); int bw=W/5; static const char* const IC[5]={"chevron-left","zoom-out","arrows-fullscreen","zoom-in","chevron-right"};
    for(int i=0;i<5;i++){ icon_n(IC[i],bw*i+bw/2,by+28,20,th.text); if(hit(bw*i,by,bw,56)){
        if(i==2){ zoom=100; panx=pany=0; } else if(i==1){ zoom=zoom>150?zoom-50:100; } else if(i==3){ zoom=zoom<400?zoom+50:400; }
        else { // previous / next image in the same folder
          char dir[192]; str_cpy(dir,cur,192); int k=str_len(dir); while(k>0&&dir[k]!='/') k--; if(k>0) dir[k]=0; else str_cpy(dir,"/",192);
          struct Q{ char (*nm)[112]; int n; } q={(char(*)[112])kalloc(112*300),0}; if(q.nm){ fs_list_ex(dir,[](const FsInfo* f,void* x){ Q* q=(Q*)x; if(!f->dir&&q->n<300&&str_len(f->name)<110&&file_type_is(f->name,"image")){ str_cpy(q->nm[q->n++],f->name,112); } },&q);
            for(int a=1;a<q.n;a++){ char t[112]; str_cpy(t,q.nm[a],112); int j=a-1; auto cmp=[&](const char* x,const char* y){ for(;*x&&*y;x++,y++){ char p=*x,r=*y; if(p>='A'&&p<='Z') p+=32; if(r>='A'&&r<='Z') r+=32; if(p!=r) return p<r; } return !*x&&*y; }; while(j>=0&&cmp(t,q.nm[j])){ str_cpy(q.nm[j+1],q.nm[j],112); j--; } str_cpy(q.nm[j+1],t,112); }
            int at=-1; const char* me=leafname(cur); for(int a=0;a<q.n;a++) if(str_eq(q.nm[a],me)) at=a; if(at>=0&&q.n>1){ int nx=(at+(i==4?1:q.n-1))%q.n; char np[192]; fs_abspath_n(dir,q.nm[nx],np,192); kfree(pic.px); pic.px=0; failed=false; str_cpy(cur,np,192); zoom=100; panx=pany=0; if(!load_pic(cur,pic)) failed=true; }
            kfree(q.nm); } } in={}; } }
    if(in.key==K_RIGHT||in.key==K_LEFT){ /* keyboard arrows handled like the buttons */ }
    if(pic.px){ Str s; s.d(pic.w).c('x').d(pic.h).s("  ").d(zoom).c('%'); g_text(12,vy+8,s.b,11,fade(0xFFFFFFFF,150)); }
    (void)info;
    if(!frame()) break; }
  kfree(pic.px); ui_reset(); }
// ---------- text
void view_text(const char* path){
  u32 sz=0; if(fs_stat(path,&sz)!=1){ message("Could not open","The file is missing."); return; } u32 cap=sz>262144?262144:sz; char* b=(char*)kalloc(cap+2); if(!b){ message("Out of memory","The file is too large."); return; }
  int n=cap?fs_read(path,b,cap):0; if(n<0) n=0; b[n]=0; bool trunc=sz>cap; for(int i=0;i<n;i++) if(b[i]==0) b[i]=' ';
  int fsz=13; int cw=(g_measure("00000000000000000000",fsz,FACE_MONO)+19)/20; if(cw<5) cw=7; u32* lines=(u32*)kalloc(4*20000); int nl=0; bool lnums=false; int scroll=0; ui_reset();
  int lastW=0, lastNums=-1;
  for(;;){
    int top=page(leafname(path)), W=SW(), bot=bottom(); int gut=lnums?34:0; int cols=(W-24-gut)/cw; if(cols<8) cols=8;
    if(W!=lastW||lastNums!=lnums){ lastW=W; lastNums=lnums; nl=0; int i=0; while(i<=n&&nl<19999){ lines[nl++]=i; int c=0; while(i<n&&b[i]!='\n'&&c<cols){ if(b[i]=='\t') c+=4; else c++; i++; } if(i>=n) break; if(b[i]=='\n') i++; } }
    int lh=fsz+5; int vh=bot-top-44; int maxs=nl*lh-vh; if(maxs<0) maxs=0; scroll-=in.scroll; if(in.key==K_DOWN) scroll+=lh*3; if(in.key==K_UP) scroll-=lh*3; if(scroll>maxs) scroll=maxs; if(scroll<0) scroll=0;
    card(8,top,W-16,vh); g_clip(8,top+2,W-16,vh-4);
    char tmp[200]; for(int l=scroll/lh;l<nl&&l*lh-scroll<vh;l++){ int s=lines[l], e=l+1<nl?lines[l+1]:n; int k=0; for(int q=s;q<e&&k<198&&b[q]!='\n'&&b[q]!='\r';q++){ if(b[q]=='\t'){ for(int t=0;t<4&&k<198;t++) tmp[k++]=' '; } else tmp[k++]=b[q]; } tmp[k]=0; int yy=top+6+l*lh-scroll;
      if(lnums){ Str s2; s2.d(l+1); g_text(14,yy,s2.b,fsz-2,th.dim,FACE_MONO); } g_text(14+gut,yy,tmp,fsz,th.text,FACE_MONO); }
    g_noclip();
    if(maxs>0) g_rect(W-6,top+(vh-24)*scroll/maxs,3,24,1,fade(th.dim,140));
    int by=bot-40; { Str s; s.d(nl).s(" lines"); if(trunc) s.s("  (first 256 KB)"); g_text(16,by+10,s.b,12,th.dim); }
    int bx=W-24; icon_n("clipboard",bx,by+20,18,th.text); if(hit(bx-18,by,36,40)){ reg(R_CLIP_SET)=(u32)b; notify("Copied","Text copied to the clipboard."); } bx-=40;
    icon_n("list-ol",bx,by+20,18,lnums?th.accent:th.text); if(hit(bx-18,by,36,40)) lnums=!lnums; bx-=40;
    if(sz<1999&&!trunc){ icon_n("pencil",bx,by+20,18,th.text); if(hit(bx-18,by,36,40)){ edit_file(path); n=fs_read(path,b,cap); if(n<0) n=0; b[n]=0; lastNums=-1; } }
    if(!frame()) break; }
  kfree(b); kfree(lines); ui_reset(); }
