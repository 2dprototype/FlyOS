// Music: library (SD card and PC folder), background player service, tags and cover art, queue, shuffle/repeat,
// playlists and favourites, spectrum visualiser, control-center media card. Decoding happens on the host (MP3, FLAC, OGG, WAV).
#include "ui.h"
struct Track { char path[152]; char title[44]; char artist[32]; char album[32]; u32 dur; u8 tagged; };
static const int MAXT=600;
static Track* lib; static int nlib; static volatile int lib_ver, tagged_n;
static int queue_[MAXT], nq, qpos=-1; static int hist_[32], nh; static int cur=-1;
static bool shuffle_; static int repeat_; static volatile bool user_playing, loading, scan_req=true, scanning; static volatile int play_req=-1, act_req, seek_req=-1;
static u32* art_px; static int art_w,art_h; static volatile bool art_ok; static int art_ver;
static int dpid=-1; static char hostrel[200]; static int vol_=80;
static int scmp(const char* a,const char* b){ for(;*a&&*b;a++,b++){ char x=*a,y=*b; if(x>='A'&&x<='Z') x+=32; if(y>='A'&&y<='Z') y+=32; if(x!=y) return x<y?-1:1; } return *a?1:*b?-1:0; }
static bool contains(const char* h,const char* n){ if(!*n) return true; for(;*h;h++){ const char* a=h; const char* b=n; while(*a&&*b){ char x=*a,y=*b; if(x>='A'&&x<='Z') x+=32; if(y>='A'&&y<='Z') y+=32; if(x!=y) break; a++; b++; } if(!*b) return true; } return false; }
static const char* leaf(const char* p){ const char* n=p; for(const char* s=p;*s;s++) if(*s=='/') n=s+1; return n; }
static void title_from_name(const char* name,char* out,int cap){
  char t[100]; str_cpy(t,name,100); int n=str_len(t); for(int i=n-1;i>0;i--) if(t[i]=='.'){ t[i]=0; break; }
  const char* s=t; int k=0; while(s[k]>='0'&&s[k]<='9') k++; if(k&&k<=3&&(s[k]=='-'||s[k]=='.'||s[k]==' '||s[k]=='_')){ s+=k; while(*s=='-'||*s=='.'||*s==' '||*s=='_') s++; }
  str_cpy(out,*s?s:t,cap); for(char* q=out;*q;q++) if(*q=='_') *q=' '; }
// ---------- library scan (service task)
static void add_track(const char* path){
  if(nlib>=MAXT) return; for(int i=0;i<nlib;i++) if(str_eq(lib[i].path,path)) return; if(str_len(path)>=150) return; Track& t=lib[nlib]; memset(&t,0,sizeof t); str_cpy(t.path,path,152); title_from_name(leaf(path),t.title,44); nlib++; lib_ver++; }
static void scan_dir(const char* dir,int depth){
  if(depth>4||nlib>=MAXT) return; struct K{ char (*nm)[96]; bool* d; int n; }; K k={(char(*)[96])kalloc(96*120),(bool*)kalloc(120),0}; if(!k.nm||!k.d){ kfree(k.nm); kfree(k.d); return; }
  fs_list_ex(dir,[](const FsInfo* f,void* x){ K* k=(K*)x; if(k->n<120&&str_len(f->name)<95&&f->name[0]!='.'){ str_cpy(k->nm[k->n],f->name,96); k->d[k->n]=f->dir; k->n++; } },&k);
  for(int i=0;i<k.n&&nlib<MAXT;i++){ char p[192]; fs_abspath_n(dir,k.nm[i],p,192); if(k.d[i]) scan_dir(p,depth+1); else if(file_type_is(k.nm[i],"audio")) add_track(p); }
  kfree(k.nm); kfree(k.d); }
static void tag_one(Track& t){
  char* b=(char*)kalloc(100000); if(!b){ return; } int n=fs_read_at(t.path,0,b,100000); t.tagged=1;
  if(n>16){ Str c; c.s("AT+TAGS=").d((int)(u32)b).c(',').d(n); char r[400]; if(modem(c.b,r,400)&&r[0]=='+'){ char* f[7]; int nf=0; char* s=r+6; f[nf++]=s; for(char* q=s;*q&&*q!='\n';q++) if(*q=='|'&&nf<7){ *q=0; f[nf++]=q+1; } else if(*q=='\n') break; for(char* q=f[nf-1];*q;q++) if(*q=='\n'){ *q=0; break; }
      if(nf>=3){ if(f[0][0]) str_cpy(t.title,f[0],44); if(f[1][0]) str_cpy(t.artist,f[1],32); if(f[2][0]) str_cpy(t.album,f[2],32); tagged_n++; lib_ver++; } } }
  kfree(b); }
// ---------- playback (service task)
static void load_art_from(char* buf,int n){
  Str c; c.s("AT+ART=").d((int)(u32)buf).c(',').d(n).s(",320"); if(!modem(c.b)){ return; }
  for(u32 t0=millis();;){ u32 st=reg(R_NET_STATE); if(st==2) break; if(st!=1||millis()-t0>8000) return; task_sleep(20); }
  int w=(int)reg(R_NET_W), h=(int)reg(R_NET_H); u32 bytes=(u32)w*h*4; if(!bytes||bytes>320*420*4) return; if(!art_px) art_px=(u32*)kalloc(320*420*4); if(!art_px) return;
  reg(R_NET_DST)=(u32)art_px; reg(R_NET_OFF)=0; reg(R_NET_GO)=bytes; art_w=w; art_h=h; art_ok=true; art_ver++; }
static void start_track(int ti){
  if(ti<0||ti>=nlib) return; Track& t=lib[ti]; loading=true; art_ok=false; cur=ti; reg(AUD_CMD)=3;
  bool host=t.path[0]=='/'&&t.path[1]=='h'&&t.path[2]=='o'&&t.path[3]=='s'&&t.path[4]=='t'&&t.path[5]=='/'; u32 sz=0; fs_stat(t.path,&sz);
  if(!sz||sz>40u*1024*1024){ loading=false; return; }
  if(host){ str_cpy(hostrel,t.path+6,200); reg(AUD_ADDR)=(u32)hostrel; reg(AUD_ARG)=1; reg(AUD_CMD)=6; int n=sz>300000?300000:sz; char* b=(char*)kalloc(n); if(b){ int k=fs_read_at(t.path,0,b,n); if(k>0){ if(!t.tagged){ tag_one(t); } load_art_from(b,k); } kfree(b); } }
  else { char* b=(char*)kalloc(sz+16); if(!b){ loading=false; return; } int k=fs_read(t.path,b,sz); if(k>0){ reg(AUD_ADDR)=(u32)b; reg(AUD_LEN)=k; reg(AUD_ARG)=1; reg(AUD_CMD)=5; load_art_from(b,k); } kfree(b); if(!t.tagged) tag_one(t); }
  reg(AUD_VOL)=vol_; user_playing=true; loading=false; }
static void pick_and_play(int delta){
  if(nq==0) return; int np;
  if(repeat_==2&&delta==0){ np=qpos; }
  else if(delta<0){ if(nh>0){ int prev=hist_[--nh]; for(int i=0;i<nq;i++) if(queue_[i]==prev){ np=i; goto go; } } np=qpos>0?qpos-1:(repeat_==1?nq-1:0); }
  else if(shuffle_&&nq>1){ do{ np=rnd()%nq; }while(np==qpos); }
  else { np=qpos+1; if(np>=nq){ if(repeat_==1) np=0; else { user_playing=false; reg(AUD_CMD)=3; return; } } }
  go: if(delta>0&&qpos>=0){ if(nh<32) hist_[nh++]=queue_[qpos]; else { for(int i=1;i<32;i++) hist_[i-1]=hist_[i]; hist_[31]=queue_[qpos]; } }
  qpos=np; start_track(queue_[np]); }
static void daemon(void*){
  lib=(Track*)kalloc(sizeof(Track)*MAXT); if(!lib) return; nlib=0;
  for(;;){
    if(scan_req){ scan_req=false; scanning=true; nlib=0; tagged_n=0; lib_ver++; if(fs_stat("/sd")==2) scan_dir("/sd",0); if(fs_host_up()) scan_dir("/host",0); scanning=false; lib_ver++; }
    if(play_req>=0){ int p=play_req; play_req=-1; start_track(p); }
    if(act_req){ int a=act_req; act_req=0; if(a==1) pick_and_play(1); else if(a==2){ if(reg(AUD_POS)>3000&&reg(AUD_STATE)>=2){ reg(AUD_ARG)=0; reg(AUD_CMD)=4; } else pick_and_play(-1); } else if(a==3){ u32 st=reg(AUD_STATE); if(st==2){ reg(AUD_CMD)=2; } else if(st==3||st==4){ reg(AUD_CMD)=1; user_playing=true; } } }
    if(seek_req>=0){ reg(AUD_ARG)=seek_req; reg(AUD_CMD)=4; seek_req=-1; }
    u32 st=reg(AUD_STATE); if(cur>=0&&st>=2&&st<=4&&!lib[cur].dur){ u32 d=reg(AUD_DUR); if(d) lib[cur].dur=d; }
    if(user_playing&&!loading){ if(st==4){ pick_and_play(repeat_==2?0:1); } else if(st==5){ user_playing=false; notify("Music","This file could not be played."); } }
    bool busy=false; for(int i=0;i<nlib&&!busy;i++) if(!lib[i].tagged&&!loading&&!scan_req&&play_req<0){ tag_one(lib[i]); busy=true; }
    if(!busy) task_sleep(120); else task_sleep(15); } }
static void ensure(){ if(dpid<0||!task_alive(dpid)){ lib=0; art_ok=false; dpid=task_spawn("musicd",daemon,0,32768); } for(int i=0;i<300&&!lib;i++) task_sleep(10); }
bool music_active(){ if(dpid<0||!task_alive(dpid)||cur<0) return false; u32 s=reg(AUD_STATE); return s==2||s==3; }
// ---------- queue helpers
static void set_queue(const int* idx,int n,int start){ nq=n>MAXT?MAXT:n; for(int i=0;i<nq;i++) queue_[i]=idx[i]; nh=0; qpos=start; play_req=queue_[start]; }
static int find_track(const char* path){ for(int i=0;i<nlib;i++) if(str_eq(lib[i].path,path)) return i; return -1; }
static int cmp_title(const void*,const void*);
static void sort_idx(int* a,int n,int mode){ for(int i=1;i<n;i++){ int t=a[i]; int j=i-1; while(j>=0){ int c=mode==0?scmp(lib[t].title,lib[a[j]].title):mode==1?scmp(lib[t].artist,lib[a[j]].artist)?scmp(lib[t].artist,lib[a[j]].artist):scmp(lib[t].album,lib[a[j]].album)?scmp(lib[t].album,lib[a[j]].album):scmp(lib[t].path,lib[a[j]].path):scmp(lib[t].path,lib[a[j]].path); if(c>=0) break; a[j+1]=a[j]; j--; } a[j+1]=t; } }
void music_play_path(const char* path){
  ensure(); if(!lib) return; int ti=find_track(path); if(ti<0){ add_track(path); ti=find_track(path); } if(ti<0) return;
  char dir[192]; str_cpy(dir,path,192); int k=str_len(dir); while(k>0&&dir[k]!='/') k--; if(k>0) dir[k]=0; else dir[0]='/', dir[1]=0; int* idx=(int*)kalloc(4*MAXT); if(!idx) return; int n=0, start=0;
  for(int i=0;i<nlib&&n<MAXT;i++){ const char* p=lib[i].path; int dl=str_len(dir); bool ok=true; for(int q=0;q<dl;q++) if(p[q]!=dir[q]){ ok=false; break; } if(ok&&(p[dl]=='/')&&!strchr_(p+dl+1,'/')) idx[n++]=i; }
  sort_idx(idx,n,2); for(int i=0;i<n;i++) if(idx[i]==ti) start=i; set_queue(idx,n,start); kfree(idx); }
// ---------- playlists
static const char* PLDIR="/sd/Playlists";
static void pl_path(const char* name,char* o){ Str s; s.s(PLDIR).c('/').s(name).s(".m3u"); str_cpy(o,s.b,96); }
static int pl_names(char (*out)[40],int max){ struct K{ char (*o)[40]; int n,max; } k={out,0,max}; fs_list_ex(PLDIR,[](const FsInfo* f,void* x){ K* k=(K*)x; int L=str_len(f->name); if(!f->dir&&L>4&&L<44&&k->n<k->max&&scmp(f->name+L-4,".m3u")==0){ str_cpy(k->o[k->n],f->name,40); k->o[k->n][L-4]=0; k->n++; } },&k); return k.n; }
static int pl_load(const char* name,int* out,int max){ char p[96]; pl_path(name,p); u32 sz=0; if(fs_stat(p,&sz)!=1||!sz) return 0; char* b=(char*)kalloc(sz+1); if(!b) return 0; int k=fs_read(p,b,sz); b[k<0?0:k]=0; int n=0;
  for(char* s=b;*s&&n<max;){ char* e=s; while(*e&&*e!='\n') e++; char z=*e; *e=0; if(e>s&&e[-1]=='\r') e[-1]=0; if(s[0]=='/'){ int ti=find_track(s); if(ti>=0) out[n++]=ti; } if(!z) break; s=e+1; } kfree(b); return n; }
static bool pl_add(const char* name,const char* trackpath){ if(!fs_stat(PLDIR)) fs_mkdir(PLDIR); char p[96]; pl_path(name,p); int idx[MAXT]; (void)idx; char line[200]; Str s; s.s(trackpath).c('\n'); str_cpy(line,s.b,200); if(!fs_stat(p)) fs_write(p,"",0); return fs_write(p,line,str_len(line),true); }
static bool in_pl(const char* name,const char* tp){ char p[96]; pl_path(name,p); u32 sz=0; if(fs_stat(p,&sz)!=1||!sz) return false; char* b=(char*)kalloc(sz+1); if(!b) return false; int k=fs_read(p,b,sz); b[k<0?0:k]=0; bool f=kstrstr((const char*)b,tp)!=0; kfree(b); return f; }
static void pl_remove(const char* name,const char* tp){ char p[96]; pl_path(name,p); u32 sz=0; if(fs_stat(p,&sz)!=1||!sz) return; char* b=(char*)kalloc(sz+1); char* o=(char*)kalloc(sz+1); if(!b||!o){ kfree(b); kfree(o); return; } int k=fs_read(p,b,sz); b[k<0?0:k]=0; int on=0;
  for(char* s=b;*s;){ char* e=s; while(*e&&*e!='\n') e++; char z=*e; *e=0; if(!str_eq(s,tp)&&*s){ for(char* q=s;*q;q++) o[on++]=*q; o[on++]='\n'; } if(!z) break; s=e+1; } fs_write(p,o,on); kfree(b); kfree(o); }
static void add_to_playlist(int ti){
  char (*names)[40]=(char(*)[40])kalloc(40*30); if(!names) return; int n=pl_names(names,29); const char* items[32]; int ni=0; for(int i=0;i<n;i++) items[ni++]=names[i]; items[ni++]="New playlist..."; int a=menu("Add to playlist",items,ni);
  if(a>=0){ char nm[40]; if(a==n){ nm[0]=0; if(!prompt("Playlist name",nm,30)||!nm[0]){ kfree(names); return; } } else str_cpy(nm,names[a],40); if(pl_add(nm,lib[ti].path)) notify("Playlist",nm); else message("Could not save","The playlist could not be written to the SD card."); }
  kfree(names); }
static bool is_fav(int ti){ return in_pl("Favorites",lib[ti].path); }
static void toggle_fav(int ti){ if(is_fav(ti)) pl_remove("Favorites",lib[ti].path); else pl_add("Favorites",lib[ti].path); }
// ---------- ui helpers
static void fmt_time(u32 ms,char* o){ u32 s=ms/1000; Str t; t.d(s/60).c(':').d(s%60,2); str_cpy(o,t.b,12); }
static const char* artist_of(int ti){ return lib[ti].artist[0]?lib[ti].artist:"Unknown artist"; }
static void draw_art(int x,int y,int s,int ti){
  g_rect(x,y,s,s,s/12,th.card2);
  if(art_ok&&art_px&&ti==cur){ int w=art_w,h=art_h; int dw=s,dh=s; if(w>h){ dh=h*s/w; } else { dw=w*s/h; } g_blit(art_px,w,h,x+(s-dw)/2,y+(s-dh)/2,dw,dh); }
  else { g_grad(x,y,s,s,s/12,fade(th.accent,150),fade(th.accent2,110)); icon_n(loading&&ti==cur?"hourglass-split":"music-note-beamed",x+s/2,y+s/2,s/3,fade(0xFFFFFFFF,220)); } }
static void play_btn(int cx,int cy,int r,bool playing){ g_disc(cx,cy,r,th.accent); icon_n(playing?"pause-fill":"play-fill",cx+(playing?0:2),cy,r+2,th.onacc); }
static int longpress_row(List& l,int y0,int y1,int n){ static u32 t0; static int row=-1, sx,sy; static bool fired;
  if(in.down&&in.y>=y0&&in.y<y1){ int r=(in.y-y0+l.scroll)/58; if(row==-1){ row=r; t0=millis(); sx=in.x; sy=in.y; fired=false; } else if(!fired){ int dx=in.x-sx, dy=in.y-sy; if(dx>10||dx<-10||dy>10||dy<-10){ row=-2; } else if(row>=0&&millis()-t0>500&&r==row&&row<n){ fired=true; return row; } } } else { row=-1; fired=false; } return -1; }
static void track_menu(int ti){
  static const char* const A[6]={"Play next","Add to queue","Add to playlist","Favourite","Delete from device","Details"}; static const char* const IC[6]={"skip-forward-fill","list-ul","music-note-list","heart","trash3","info-circle"};
  static const char* items[6]; for(int i=0;i<6;i++) items[i]=A[i]; items[3]=is_fav(ti)?"Remove from favourites":"Add to favourites"; int a=menu(lib[ti].title,items,6,0); (void)IC;
  if(a==0){ if(nq<MAXT){ int at=qpos+1<=nq?qpos+1:nq; for(int i=nq;i>at;i--) queue_[i]=queue_[i-1]; queue_[at]=ti; nq++; notify("Queue","Plays next"); } }
  else if(a==1){ if(nq<MAXT){ queue_[nq++]=ti; notify("Queue","Added to the queue"); } } else if(a==2) add_to_playlist(ti); else if(a==3) toggle_fav(ti);
  else if(a==4){ if(confirm("Delete song",lib[ti].title)&&fs_remove(lib[ti].path)){ if(ti==cur){ reg(AUD_CMD)=3; user_playing=false; } scan_req=true; } }
  else if(a==5){ Str s; s.s(lib[ti].path); static char t[400]; int n=0; auto add=[&](const char* x){ while(*x&&n<390) t[n++]=*x++; }; add(lib[ti].title); add("\n\nArtist: "); add(artist_of(ti)); add("\nAlbum: "); add(lib[ti].album[0]?lib[ti].album:"Unknown album"); add("\nFile: "); add(lib[ti].path); if(lib[ti].dur){ char tm[12]; fmt_time(lib[ti].dur,tm); add("\nLength: "); add(tm); } t[n]=0; message("Details",t); } }
// ---------- now playing / queue
static void queue_screen(){
  List l; ui_reset();
  for(;;){ int top=page("Up next"), W=SW(); if(icon_button(W-36,52,I_TRASH)){ if(confirm("Clear queue","Playback continues with the current song.")){ int c=qpos>=0&&qpos<nq?queue_[qpos]:-1; nq=c>=0?1:0; if(c>=0){ queue_[0]=c; qpos=0; } } continue; }
    int got=list(l,top,bottom(),nq,[](int i,void*)->Row{ int ti=queue_[i]; return {lib[ti].title,artist_of(ti),i==qpos?"playing":0,-1,i==qpos?"soundwave":"music-note-beamed"}; },0,"The queue is empty");
    if(got>=0){ qpos=got; play_req=queue_[got]; }
    int lp=longpress_row(l,top,bottom(),nq); if(lp>=0){ static const char* const A[2]={"Remove from queue","Cancel"}; int a=menu(lib[queue_[lp]].title,A,2); if(a==0&&lp!=qpos){ for(int i=lp;i<nq-1;i++) queue_[i]=queue_[i+1]; nq--; if(lp<qpos) qpos--; } in={}; }
    if(!frame()) break; } ui_reset(); }
static void np_screen(){
  ui_reset(); int dragms=-1; bool vdrag=false;
  for(;;){
    int W=SW(), H=SH(); page(0); bool land=W>H*11/10; int ti=cur; u32 st=reg(AUD_STATE); u32 pos=reg(AUD_POS), dur=reg(AUD_DUR);
    int ax,ay,as_,cx0,cw; int top=36;
    if(land){ as_=H-top-90; if(as_>W/2-40) as_=W/2-40; ax=24; ay=top+20; cx0=W/2+8; cw=W/2-32; } else { as_=W-72; if(as_>H*40/100) as_=H*40/100; ax=(W-as_)/2; ay=top+46; cx0=24; cw=W-48; }
    g_text(56,top+4,"Now playing",14,th.dim,FACE_UI); bool back=icon_button(22,top+14,I_LEFT); icon_n("music-note-list",W-60,top+14,20,th.text); bool qb=hit(W-80,top-4,40,36); icon_n("three-dots-vertical",W-24,top+14,20,th.text); bool mb=hit(W-44,top-4,40,36);
    if(back){ break; } if(qb){ queue_screen(); continue; }
    if(ti<0){ g_center(W/2,H/2,"Nothing is playing",16,th.dim); if(!frame()) break; continue; }
    draw_art(ax,ay,as_,ti);
    // visualiser under the art
    { int vx=land?ax:cx0, vw=land?as_:cw, vy=land?ay+as_+10:ay+as_+14, vh=land?44:38; u32 b[4]={reg(AUD_BANDS),reg(AUD_BANDS+4),reg(AUD_BANDS+8),reg(AUD_BANDS+12)}; int bw=vw/16;
      for(int i=0;i<16;i++){ int v=(b[i/4]>>((i%4)*8))&255; int h=2+v*vh/255; g_rect(vx+i*bw+1,vy+vh-h,bw-3,h,2,fade(th.accent,st==2?200:90)); } }
    int y=land?ay:ay+as_+60; int x=cx0;
    g_text(x,y,lib[ti].title,20,th.text,FACE_BOLD,cw-40); icon_n(is_fav(ti)?"heart-fill":"heart",x+cw-14,y+10,20,is_fav(ti)?th.danger:th.dim); if(hit(x+cw-34,y-6,40,36)){ toggle_fav(ti); in={}; }
    g_text(x,y+28,artist_of(ti),14,th.dim,FACE_UI,cw); if(lib[ti].album[0]) g_text(x,y+48,lib[ti].album,12,fade(th.dim,200),FACE_UI,cw);
    y+=76;
    // seek bar
    int sx=x, sw=cw; u32 shown=dragms>=0?(u32)dragms:pos; int fillw=dur?(int)((u64_mul(shown,sw))/dur):0; g_rect(sx,y+6,sw,5,2,th.card2); g_rect(sx,y+6,fillw<5?5:fillw,5,2,th.accent); g_disc(sx+fillw,y+8,8,th.accent);
    if(in.down&&in.y>=y-10&&in.y<y+28&&in.x>=sx-8&&in.x<=sx+sw+8&&dur){ int px=in.x-sx; if(px<0) px=0; if(px>sw) px=sw; dragms=(int)(u64_mul(px,dur)/sw); } else if(dragms>=0){ seek_req=dragms; dragms=-1; }
    { char a[12],b2[12]; fmt_time(shown,a); fmt_time(dur,b2); g_text(sx,y+20,a,12,th.dim); int tw=g_measure(b2,12); g_text(sx+sw-tw,y+20,b2,12,th.dim); }
    y+=48;
    // transport
    int cx=cx0+cw/2; int step=cw/5; Col on=th.accent;
    icon_n("shuffle",cx-step*2,y+24,22,shuffle_?on:th.dim); if(hit(cx-step*2-22,y,44,48)) shuffle_=!shuffle_;
    icon_n("skip-backward-fill",cx-step,y+24,26,th.text); if(hit(cx-step-24,y,48,48)) act_req=2;
    play_btn(cx,y+24,28,st==2); if(hit(cx-30,y-4,60,56)){ if(st==2||st==3||st==4) act_req=3; }
    icon_n("skip-forward-fill",cx+step,y+24,26,th.text); if(hit(cx+step-24,y,48,48)) act_req=1;
    icon_n(repeat_==2?"repeat-1":"repeat",cx+step*2,y+24,22,repeat_?on:th.dim); if(hit(cx+step*2-22,y,44,48)) repeat_=(repeat_+1)%3;
    y+=66;
    // volume
    icon_n("volume-mute-fill",cx0+10,y+10,16,th.dim); icon_n("volume-up-fill",cx0+cw-10,y+10,16,th.dim); int vx0=cx0+30, vw0=cw-60; g_rect(vx0,y+8,vw0,4,2,th.card2); g_rect(vx0,y+8,vw0*vol_/100+2,4,2,th.accent2); g_disc(vx0+vw0*vol_/100,y+10,7,th.accent2);
    if(in.down&&in.y>=y-8&&in.y<y+28&&in.x>=vx0-10&&in.x<=vx0+vw0+10){ vdrag=true; } if(vdrag){ if(in.down){ int p=(in.x-vx0)*100/vw0; vol_=p<0?0:p>100?100:p; reg(AUD_VOL)=vol_; } else vdrag=false; }
    if(st==5) g_center(cx0+cw/2,y+40,"This file could not be played",13,th.danger);
    if(mb){ static const char* const A[4]={"Add to playlist","Details","Rescan library","Close"}; int a=menu("Music",A,4); if(a==0) add_to_playlist(ti); else if(a==1) track_menu(ti); else if(a==2) scan_req=true; in={}; continue; }
    if(!frame()) break; }
  ui_reset(); }
// ---------- library screens
static int songs_order[MAXT]; static int order_ver=-1;
static char gname[200][40]; static int gcount[200], gkind[200]; static int ng; static int group_ver=-1, group_kind=-1;
static void build_groups(int kind){ ng=0; group_ver=lib_ver; group_kind=kind;
  for(int i=0;i<nlib;i++){ char key[40]; if(kind==0) str_cpy(key,artist_of(i),40); else if(kind==1) str_cpy(key,lib[i].album[0]?lib[i].album:"Unknown album",40); else { char d[152]; str_cpy(d,lib[i].path,152); int k=str_len(d); while(k>0&&d[k]!='/') k--; d[k]=0; str_cpy(key,k>0?leaf(d):"/",40); }
    int g=-1; for(int j=0;j<ng;j++) if(str_eq(gname[j],key)){ g=j; break; } if(g<0&&ng<200){ g=ng++; str_cpy(gname[g],key,40); gcount[g]=0; } if(g>=0) gcount[g]++; }
  for(int i=1;i<ng;i++){ char t[40]; str_cpy(t,gname[i],40); int c=gcount[i]; int j=i-1; while(j>=0&&scmp(t,gname[j])<0){ str_cpy(gname[j+1],gname[j],40); gcount[j+1]=gcount[j]; j--; } str_cpy(gname[j+1],t,40); gcount[j+1]=c; } }
static int group_tracks(int kind,const char* key,int* out){ int n=0; for(int i=0;i<nlib;i++){ char k2[40]; if(kind==0) str_cpy(k2,artist_of(i),40); else if(kind==1) str_cpy(k2,lib[i].album[0]?lib[i].album:"Unknown album",40); else { char d[152]; str_cpy(d,lib[i].path,152); int k=str_len(d); while(k>0&&d[k]!='/') k--; d[k]=0; str_cpy(k2,k>0?leaf(d):"/",40); } if(str_eq(k2,key)) out[n++]=i; } sort_idx(out,n,kind==2?2:1); return n; }
static void mini_player(int y0){
  if(cur<0||dpid<0) return; int W=SW(); u32 st=reg(AUD_STATE), pos=reg(AUD_POS), dur=reg(AUD_DUR); card(8,y0,W-16,52); draw_art(14,y0+6,40,cur);
  g_text(64,y0+8,lib[cur].title,14,th.text,FACE_BOLD,W-170); g_text(64,y0+28,artist_of(cur),12,th.dim,FACE_UI,W-170);
  if(dur){ g_rect(16,y0+49,W-32,2,1,th.card2); g_rect(16,y0+49,(W-32)*(int)(pos>dur?dur:pos)/(int)dur+2,2,1,th.accent); }
  icon_n(st==2?"pause-fill":"play-fill",W-70,y0+26,22,th.text); icon_n("skip-forward-fill",W-34,y0+26,20,th.text);
  if(hit(W-90,y0,40,52)) act_req=3; else if(hit(W-54,y0,40,52)) act_req=1; else if(hit(8,y0,W-100,52)) np_screen(); }
static void tracks_screen(const char* title,int* idx,int n,const char* plname){
  List l; ui_reset(); struct C{ int* idx; } c={idx};
  for(;;){ int top=page(title), W=SW(); int by=bottom(); int mp=cur>=0?58:0; (void)W;
    if(n>1&&button(W-112,top-46,100,34,"Shuffle",false,-1)){ shuffle_=true; int s=rnd()%n; set_queue(idx,n,s); }
    int got=list(l,top,by-mp,n,[](int i,void* x)->Row{ C* c=(C*)x; int ti=c->idx[i]; char* v=0; static char tm[12]; if(lib[ti].dur){ fmt_time(lib[ti].dur,tm); v=tm; } return {lib[ti].title,artist_of(ti),v,-1,ti==cur&&reg(AUD_STATE)==2?"soundwave":"music-note-beamed"}; },&c,"No songs here");
    if(got>=0){ set_queue(idx,n,got); }
    int lp=longpress_row(l,top,by-mp,n); if(lp>=0){ if(plname){ static const char* const A[3]={"Remove from playlist","Track options","Cancel"}; int a=menu(lib[idx[lp]].title,A,3); if(a==0){ pl_remove(plname,lib[idx[lp]].path); for(int i=lp;i<n-1;i++) idx[i]=idx[i+1]; n--; } else if(a==1) track_menu(idx[lp]); } else track_menu(idx[lp]); in={}; }
    mini_player(by-54); if(!frame()) break; }
  ui_reset(); }
void app_music(){
  ensure(); if(!lib){ message("Music","The music service could not start (out of memory)."); return; }
  static int tab=0; List l; int* tmp=(int*)kalloc(4*MAXT); char filt[30]=""; ui_reset(); if(!tmp) return;
  for(;;){
    int top=page("Music"), W=SW(), H=SH(); (void)H; int by=bottom(); int mp=cur>=0?58:0;
    if(icon_button(W-36,52,I_SEARCH)){ prompt("Search songs",filt,28); tab=0; l=List(); }
    static const char* const TN[5]={"Songs","Artists","Albums","Lists","Folders"}; int nt=chips(top,TN,5,tab); if(nt!=tab){ tab=nt; l=List(); } int y=top+46;
    if(order_ver!=lib_ver){ order_ver=lib_ver; for(int i=0;i<nlib;i++) songs_order[i]=i; sort_idx(songs_order,nlib,0); }
    if(scanning||nlib==0){ g_text(20,y,scanning?"Scanning for music...":"No music found",13,th.dim); y+=22; }
    if(tab==0){ int n=0; for(int i=0;i<nlib;i++){ int ti=songs_order[i]; if(!filt[0]||contains(lib[ti].title,filt)||contains(lib[ti].artist,filt)||contains(lib[ti].album,filt)) tmp[n++]=ti; }
      int got=list(l,y,by-mp,n,[](int i,void* x)->Row{ int* t=(int*)x; int ti=t[i]; static char tm[12]; char* v=0; if(lib[ti].dur){ fmt_time(lib[ti].dur,tm); v=tm; } return {lib[ti].title,artist_of(ti),v,-1,ti==cur&&reg(AUD_STATE)==2?"soundwave":"music-note-beamed"}; },tmp,nlib?"No matches":"Put .mp3 .flac .ogg .wav files on the SD card or in the PC shared folder (FlyOS-Share/Music)");
      if(got>=0) set_queue(tmp,n,got); int lp=longpress_row(l,y,by-mp,n); if(lp>=0){ track_menu(tmp[lp]); in={}; }
      if(filt[0]&&button(W-96,top-46,84,34,"Clear",false)){ filt[0]=0; } }
    else if(tab<=2||tab==4){ int kind=tab==4?2:tab-1; if(group_ver!=lib_ver||group_kind!=kind) build_groups(kind);
      int got=list(l,y,by-mp,ng,[](int i,void*)->Row{ static char c[16]; Str s; s.d(gcount[i]).s(gcount[i]==1?" song":" songs"); str_cpy(c,s.b,16); return {gname[i],c,0,-1,group_kind==0?"person-fill":group_kind==1?"vinyl":"folder-fill"}; },0,"Nothing here yet");
      if(got>=0){ int n=group_tracks(kind,gname[got],tmp); char title[40]; str_cpy(title,gname[got],40); tracks_screen(title,tmp,n,0); build_groups(kind); l=List(); } }
    else { char (*names)[40]=(char(*)[40])kalloc(40*32); int n=names?pl_names(names,30):0; int total=n+1; static char subs[32][16]; for(int i=0;i<n;i++){ int c=pl_load(names[i],tmp,MAXT); Str s; s.d(c).s(" songs"); str_cpy(subs[i],s.b,16); }
      struct P{ char (*nm)[40]; int n; } p={names,n}; int got=list(l,y,by-mp,total,[](int i,void* x)->Row{ P* p=(P*)x; if(i==p->n) return {"New playlist...","Create an empty playlist",0,-1,"plus-circle"}; return {p->nm[i],subs[i],0,-1,str_eq(p->nm[i],"Favorites")?"heart-fill":"music-note-list"}; },&p);
      if(got==n&&names){ char nm[40]=""; if(prompt("Playlist name",nm,30)&&nm[0]){ if(!fs_stat(PLDIR)) fs_mkdir(PLDIR); char pp[96]; pl_path(nm,pp); fs_write(pp,"",0); } }
      else if(got>=0&&names){ int c=pl_load(names[got],tmp,MAXT); char nm[40]; str_cpy(nm,names[got],40); tracks_screen(nm,tmp,c,nm); l=List(); }
      int lp=longpress_row(l,y,by-mp,n); if(lp>=0&&names){ static const char* const A[3]={"Play","Delete playlist","Cancel"}; int a=menu(names[lp],A,3); if(a==0){ int c=pl_load(names[lp],tmp,MAXT); if(c) set_queue(tmp,c,0); } else if(a==1&&confirm("Delete playlist",names[lp])){ char pp[96]; pl_path(names[lp],pp); fs_remove(pp); } in={}; }
      kfree(names); }
    mini_player(by-54);
    if(!frame()) break; }
  kfree(tmp); ui_reset(); }
// ---------- control center card
void music_media_card(int x,int y,int w){
  if(cur<0) return; u32 st=reg(AUD_STATE); card(x,y,w,52); draw_art(x+6,y+6,40,cur); g_text(x+54,y+8,lib[cur].title,14,th.text,FACE_BOLD,w-160); g_text(x+54,y+28,artist_of(cur),12,th.dim,FACE_UI,w-160);
  icon_n("skip-backward-fill",x+w-100,y+26,18,th.text); icon_n(st==2?"pause-fill":"play-fill",x+w-64,y+26,22,th.text); icon_n("skip-forward-fill",x+w-28,y+26,18,th.text);
  if(hit(x+w-116,y,34,52)) act_req=2; else if(hit(x+w-82,y,34,52)) act_req=3; else if(hit(x+w-46,y,34,52)) act_req=1; }
