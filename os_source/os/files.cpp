// Files: browse the phone, the SD card and the PC shared folder. Select, copy, move, rename, delete (with a recycle bin),
// search, sort, grid and list views, places, properties, and open with the music player, image viewer or text viewer.
#include "ui.h"
static bool ext_in(const char* e,const char* list){ int n=str_len(e); if(!n||n>5) return false; for(const char* p=list;*p;){ const char* q=p; while(*q&&*q!=' ') q++; if(q-p==n){ bool m=true; for(int i=0;i<n;i++){ char a=e[i], b=p[i]; if(a>='A'&&a<='Z') a+=32; if(a!=b){ m=false; break; } } if(m) return true; } p=*q?q+1:q; } return false; }
static const char* ext_of(const char* n){ const char* e=0; for(;*n;n++) if(*n=='.') e=n+1; return e?e:""; }
enum { FT_DIR,FT_TEXT,FT_IMAGE,FT_AUDIO,FT_APP,FT_WEB,FT_ARCH,FT_OTHER };
static int ftype(const char* name,bool dir){ if(dir) return FT_DIR; const char* e=ext_of(name);
  if(ext_in(e,"mp3 wav flac ogg")) return FT_AUDIO; if(ext_in(e,"png jpg jpeg gif bmp tga psd pnm")) return FT_IMAGE;
  if(ext_in(e,"txt md log csv json xml sh c cpp h py js css ini cfg conf m3u yml toml tsv srt")) return FT_TEXT; if(ext_in(e,"fly")) return FT_APP; if(ext_in(e,"html htm")) return FT_WEB; if(ext_in(e,"zip gz tar 7z rar")) return FT_ARCH; return FT_OTHER; }
bool file_type_is(const char* name,const char* kind){ int t=ftype(name,false); return (kind[0]=='a'&&t==FT_AUDIO)||(kind[0]=='i'&&t==FT_IMAGE)||(kind[0]=='t'&&t==FT_TEXT); }
static const char* const TICON[]={"folder-fill","file-earmark-text","image","music-note-beamed","box-seam","globe2","file-earmark-zip","file-earmark"};
static const Col TCOL[]={0xFFFFC857,0xFF8FB4FF,0xFF6FD3A3,0xFFE58AD4,0xFFFF8A5C,0xFF5CC8F2,0xFFC9A66B,0xFFA9ACC4};
static void fmt_size(u32 b,char* o){ Str s; if(b<1024) s.d(b).s(" B"); else if(b<1024*1024) s.d(b/1024).c('.').d(b%1024*10/1024).s(" KB"); else if(b<1024u*1024*1024) s.d(b>>20).c('.').d((b&0xFFFFF)*10>>20).s(" MB"); else s.d(b>>30).c('.').d((b&0x3FFFFFFF)*10>>30).s(" GB"); str_cpy(o,s.b,24); }
static void fmt_date(u16 d,u16 t,char* o){ static const char* M[]={"Jan","Feb","Mar","Apr","May","Jun","Jul","Aug","Sep","Oct","Nov","Dec"}; if(!d){ o[0]=0; return; } int day=d&31, mo=((d>>5)&15), y=1980+(d>>9); if(mo<1||mo>12) mo=1; Str s; s.d(day).c(' ').s(M[mo-1]).c(' ').d(y).c(' ').d(t>>11).c(':').d((t>>5)&63,2); str_cpy(o,s.b,24); }
// ---------- state
struct Fe { char name[112]; u32 size; u16 md,mt; u8 type; bool dir,sel; };
static const int MAXE=500; static Fe* ents; static int nents;
static char cwd[192]="/sd"; static bool gridv, showhid, selmode, searching; static int sortm, sorta=1;   // sortm 0 name 1 size 2 date 3 type
struct Clip { int n; bool cut; char p[48][160]; }; static Clip clip;
static void join(const char* dir,const char* name,char* o,int cap){ fs_abspath_n(dir,name,o,cap); }
static bool same_vol(const char* a,const char* b){ auto v=[](const char* p){ return (p[0]=='/'&&p[1]=='s'&&p[2]=='d'&&(!p[3]||p[3]=='/'))?1:(p[0]=='/'&&p[1]=='h'&&p[2]=='o'&&p[3]=='s'&&p[4]=='t'&&(!p[5]||p[5]=='/'))?2:0; }; return v(a)==v(b); }
static bool lt(const Fe& a,const Fe& b){ if(a.dir!=b.dir) return a.dir; int c=0;
  if(sortm==1) c=a.size<b.size?-1:a.size>b.size?1:0; else if(sortm==2){ u32 x=((u32)a.md<<16)|a.mt, y=((u32)b.md<<16)|b.mt; c=x<y?-1:x>y?1:0; } else if(sortm==3) c=(int)a.type-(int)b.type;
  if(!c){ const char* x=a.name; const char* y=b.name; for(;*x&&*y;x++,y++){ char p=*x,q=*y; if(p>='A'&&p<='Z') p+=32; if(q>='A'&&q<='Z') q+=32; if(p!=q){ c=p<q?-1:1; break; } } if(!c) c=*x?1:*y?-1:0; return sorta?c<0:c>0; }
  return sorta?c<0:c>0; }
static void sort_ents(){ for(int i=1;i<nents;i++){ Fe t=ents[i]; int j=i-1; while(j>=0&&lt(t,ents[j])){ ents[j+1]=ents[j]; j--; } ents[j+1]=t; } }
static void ent_cb(const FsInfo* f,void*){ if(nents>=MAXE||str_len(f->name)>110) return; bool hid=f->name[0]=='.'||(f->attr&2); if(hid&&!showhid) return;
  Fe& e=ents[nents++]; str_cpy(e.name,f->name,112); e.size=f->size; e.md=f->mdate; e.mt=f->mtime; e.dir=f->dir; e.type=ftype(f->name,f->dir); e.sel=false; }
static void refresh(){ nents=0; searching=false; fs_list_ex(cwd,ent_cb,0); sort_ents(); }
static bool exists(const char* p){ return fs_stat(p)!=0; }
static void unique_path(const char* dir,const char* name,char* out,int cap){
  join(dir,name,out,cap); if(!exists(out)) return; char base[112]; str_cpy(base,name,112); char ext[24]=""; int bl=str_len(base); for(int i=bl-1;i>0;i--) if(base[i]=='.'){ str_cpy(ext,base+i,24); base[i]=0; break; }
  for(int n=2;n<1000;n++){ Str s; s.s(" (").d(n).c(')'); char nm[150]; int k=0; for(const char* p=base;*p&&k<100;) nm[k++]=*p++; for(const char* p=s.b;*p;) nm[k++]=*p++; for(const char* p=ext;*p;) nm[k++]=*p++; nm[k]=0; join(dir,nm,out,cap); if(!exists(out)) return; } }
// ---------- progress and recursive operations
struct Prog { const char* verb; int files; u32 bytes; bool cancel; };
static bool progress(Prog& p,const char* name){
  int top=page("Files"), W=SW(), H=SH(); (void)top; g_arc(W/2,H/2-40,22,4,th.accent,(millis()/4)%360,100);
  Str s; s.s(p.verb); g_center(W/2,H/2,s.b,16,th.text,FACE_BOLD,W-40); g_center(W/2,H/2+26,name,13,th.dim,FACE_UI,W-40);
  Str c; c.d(p.files).s(" files"); g_center(W/2,H/2+48,c.b,12,th.dim); g_center(W/2,H/2+84,"Back to cancel",12,th.dim);
  if(!frame()) p.cancel=true; return !p.cancel; }
static bool copy_file(const char* from,const char* to,Prog& pg){
  u32 sz=0; fs_stat(from,&sz); if(sz>heap_free()-400000){ return false; }
  char* b=(char*)kalloc(sz+1); if(!b) return false; int k=sz?fs_read(from,b,sz):0; bool ok=k>=0&&fs_write(to,b,k<0?0:k); kfree(b); pg.files++; pg.bytes+=sz; return ok; }
static bool copy_tree(const char* from,const char* to,Prog& pg,int depth){
  const char* nm=from; for(const char* s=from;*s;s++) if(*s=='/') nm=s+1; if(!progress(pg,nm)) return false;
  if(fs_stat(from)!=2) return copy_file(from,to,pg);
  if(depth>8||!fs_mkdir(to)&&fs_stat(to)!=2) return false;
  struct L{ char (*names)[112]; bool* dirs; int n; }; static char (*nb)[112]; char (*names)[112]=(char(*)[112])kalloc(112*200); if(!names) return false; int n=0;
  struct C{ char (*nm)[112]; int* n; } c={names,&n}; fs_list_ex(from,[](const FsInfo* f,void* x){ C* k=(C*)x; if(*k->n<200&&str_len(f->name)<110) str_cpy(k->nm[(*k->n)++],f->name,112); },&c); (void)nb;
  bool ok=true; for(int i=0;i<n&&ok;i++){ char a[192],b[192]; join(from,names[i],a,192); join(to,names[i],b,192); ok=copy_tree(a,b,pg,depth+1); } kfree(names); return ok; }
static bool remove_tree(const char* p,Prog& pg,int depth){
  const char* nm=p; for(const char* s=p;*s;s++) if(*s=='/') nm=s+1; if(!progress(pg,nm)) return false;
  if(fs_stat(p)==2&&depth<10){ char (*names)[112]=(char(*)[112])kalloc(112*200); if(!names) return false; int n=0; struct C{ char (*nm)[112]; int* n; } c={names,&n}; fs_list_ex(p,[](const FsInfo* f,void* x){ C* k=(C*)x; if(*k->n<200&&str_len(f->name)<110) str_cpy(k->nm[(*k->n)++],f->name,112); },&c);
    bool again=true; int rounds=0; while(again&&rounds++<10){ for(int i=0;i<n;i++){ char a[192]; join(p,names[i],a,192); if(!remove_tree(a,pg,depth+1)){ kfree(names); return false; } } n=0; fs_list_ex(p,[](const FsInfo* f,void* x){ C* k=(C*)x; if(*k->n<200&&str_len(f->name)<110) str_cpy(k->nm[(*k->n)++],f->name,112); },&c); again=n>0; } kfree(names); }
  pg.files++; return fs_remove(p); }
struct Sz { u32 bytes; int files, dirs; };
static void size_tree(const char* p,Sz& z,int depth){ if(z.files+z.dirs>3000||depth>8) return; char (*names)[112]=(char(*)[112])kalloc(112*150); bool* dirs=(bool*)kalloc(150); if(!names||!dirs){ kfree(names); kfree(dirs); return; }
  struct K{ char (*nm)[112]; bool* d; int n; Sz* z; } k={names,dirs,0,&z};
  fs_list_ex(p,[](const FsInfo* f,void* x){ K* k=(K*)x; if(k->n<150&&str_len(f->name)<110){ str_cpy(k->nm[k->n],f->name,112); k->d[k->n]=f->dir; k->n++; if(f->dir) k->z->dirs++; else { k->z->files++; k->z->bytes+=f->size; } } },&k);
  for(int i=0;i<k.n;i++) if(dirs[i]){ char a[192]; join(p,names[i],a,192); size_tree(a,z,depth+1); } kfree(names); kfree(dirs); }
// ---------- recycle bin
static const char* TRASH="/sd/.trash";
static bool in_trash(const char* p){ int n=str_len(TRASH); for(int i=0;i<n;i++) if(p[i]!=TRASH[i]) return false; return !p[n]||p[n]=='/'; }
static bool trash_put(const char* p){
  if(!fs_stat(TRASH)) fs_mkdir(TRASH); const char* nm=p; for(const char* s=p;*s;s++) if(*s=='/') nm=s+1; char to[192]; unique_path(TRASH,nm,to,192);
  if(!fs_rename(p,to)) return false; const char* tn=to; for(const char* s=to;*s;s++) if(*s=='/') tn=s+1; char line[400]; int k=0; for(const char* s=tn;*s&&k<150;) line[k++]=*s++; line[k++]='\t'; for(const char* s=p;*s&&k<390;) line[k++]=*s++; line[k++]='\n'; line[k]=0;
  char idx[64]; Str ix; ix.s(TRASH).s("/.index"); str_cpy(idx,ix.b,64); fs_write(idx,line,k,true); return true; }
static bool trash_restore(const char* tname){
  char idx[64]; Str ix; ix.s(TRASH).s("/.index"); str_cpy(idx,ix.b,64); u32 sz=0; if(fs_stat(idx,&sz)!=1||!sz) return false; char* b=(char*)kalloc(sz+1); if(!b) return false; int k=fs_read(idx,b,sz); b[k<0?0:k]=0; bool done=false; char orig[192]=""; 
  char* out=(char*)kalloc(sz+1); int on=0; for(char* s=b;*s;){ char* e=s; while(*e&&*e!='\n') e++; char z=*e; *e=0; char* tab=s; while(*tab&&*tab!='\t') tab++; if(*tab){ *tab=0; if(!done&&str_eq(s,tname)){ str_cpy(orig,tab+1,192); done=true; } else { for(char* q=s;q<tab;q++) out[on++]=*q; out[on++]='\t'; for(char* q=tab+1;*q;q++) out[on++]=*q; out[on++]='\n'; } } if(!z) break; s=e+1; }
  bool ok=false; if(done){ char from[192]; join(TRASH,tname,from,192); char dir[192]; str_cpy(dir,orig,192); int i=str_len(dir); while(i>0&&dir[i]!='/') i--; if(i>0) dir[i]=0; else str_cpy(dir,"/",192); if(fs_stat(dir)!=2) str_cpy(dir,"/sd",192);
    const char* nm=orig; for(const char* s=orig;*s;s++) if(*s=='/') nm=s+1; char to[192]; unique_path(dir,nm,to,192); ok=fs_rename(from,to); if(ok) fs_write(idx,out,on); }
  kfree(b); kfree(out); return ok; }
// ---------- dialogs
static int cmenu(const char* title,const char* const* items,const char* const* icons,int n){ List l; ui_reset(); void* ctx[2]={(void*)items,(void*)icons};
  for(;;){ int top=page(title); int got=list(l,top,bottom(),n,[](int i,void* c)->Row{ void** x=(void**)c; const char* const* it=(const char* const*)x[0]; const char* const* ic=(const char* const*)x[1]; return {it[i],0,0,-1,ic?ic[i]:0}; },ctx); if(got>=0){ ui_reset(); return got; } if(!frame()){ ui_reset(); return -1; } } }
static void props(const char* path){
  FsInfo fi; if(!fs_info(path,&fi)){ message("Properties","This item no longer exists."); return; }
  const char* nm=path; for(const char* s=path;*s;s++) if(*s=='/') nm=s+1; static char t[420]; Str a; (void)a; int n=0; auto add=[&](const char* s){ while(*s&&n<410) t[n++]=*s++; };
  add(nm); add("\n\nType: "); add(fi.dir?"Folder":ext_of(nm)[0]?ext_of(nm):"File"); add("\nLocation: "); { char d[192]; str_cpy(d,path,192); int i=str_len(d); while(i>0&&d[i]!='/') i--; if(i>0) d[i]=0; else str_cpy(d,"/",192); add(d); }
  char sz[24]; if(fi.dir){ Sz z={0,0,0}; size_tree(path,z,0); fmt_size(z.bytes,sz); add("\nSize: "); add(sz); Str c; c.s(" (").d(z.files).s(" files, ").d(z.dirs).s(" folders)"); add(c.b); } else { fmt_size(fi.size,sz); add("\nSize: "); add(sz); }
  char dt[24]; fmt_date(fi.mdate,fi.mtime,dt); if(dt[0]){ add("\nModified: "); add(dt); } if(fi.attr&2) add("\nHidden");
  t[n]=0; message("Properties",t); }
// ---------- opening files
static void open_file(const char* p,const char* name,int type){
  if(type==FT_AUDIO){ music_play_path(p); app_music(); }
  else if(type==FT_IMAGE) view_image(p); else if(type==FT_TEXT||type==FT_WEB) view_text(p);
  else if(type==FT_APP){ if(confirm("Run program",name)){ int k=fs_read(p,(char*)APP_ADDR,APP_MAX); if(k<=0) message("Could not load","The program could not be read."); else ((void(*)())APP_ADDR)(); ui_reset(); } }
  else { static const char* const A[3]={"View as text","View as image","Properties"}; static const char* const IC[3]={"file-earmark-text","image","info-circle"}; int a=cmenu(name,A,IC,3); if(a==0) view_text(p); else if(a==1) view_image(p); else if(a==2) props(p); } }
// ---------- search
static void search_rec(const char* dir,const char* rel,const char* q,int depth,int& visited){
  if(nents>=200||visited>2500||depth>5) return; char (*names)[112]=(char(*)[112])kalloc(112*120); bool* dirs=(bool*)kalloc(120); if(!names||!dirs){ kfree(names); kfree(dirs); return; }
  struct K{ char (*nm)[112]; bool* d; int n; } k={names,dirs,0}; fs_list_ex(dir,[](const FsInfo* f,void* x){ K* k=(K*)x; if(k->n<120&&str_len(f->name)<80){ str_cpy(k->nm[k->n],f->name,112); k->d[k->n]=f->dir; k->n++; } },&k);
  for(int i=0;i<k.n&&nents<200;i++){ visited++; const char* nm=names[i]; if(nm[0]=='.'&&!showhid) continue; bool hit_=false; for(const char* s=nm;*s&&!hit_;s++){ const char* a=s; const char* b=q; while(*a&&*b){ char x=*a,y=*b; if(x>='A'&&x<='Z') x+=32; if(y>='A'&&y<='Z') y+=32; if(x!=y) break; a++; b++; } if(!*b) hit_=true; }
    char full[192]; join(dir,nm,full,192); char relp[112]; if(*rel){ Str r; r.s(rel).c('/').s(nm); str_cpy(relp,r.b,112); } else str_cpy(relp,nm,112);
    if(hit_&&nents<MAXE){ FsInfo fi; fs_info(full,&fi); Fe& e=ents[nents++]; str_cpy(e.name,relp,112); e.size=fi.size; e.md=fi.mdate; e.mt=fi.mtime; e.dir=dirs[i]; e.type=ftype(nm,dirs[i]); e.sel=false; }
    if(dirs[i]) search_rec(full,relp,q,depth+1,visited); }
  kfree(names); kfree(dirs); }
// ---------- the app
static const char* leaf(const char* p){ const char* n=p; for(const char* s=p;*s;s++) if(*s=='/') n=s+1; return n; }
static void go(const char* p){ str_cpy(cwd,p,192); refresh(); selmode=false; }
static void go_up(){ char t[192]; fs_abspath_n(cwd,"..",t,192); go(t); }
static int nsel(){ int n=0; for(int i=0;i<nents;i++) if(ents[i].sel) n++; return n; }
static void set_clip(bool cut){ clip.n=0; clip.cut=cut; for(int i=0;i<nents&&clip.n<48;i++) if(ents[i].sel) join(cwd,ents[i].name,clip.p[clip.n++],160); if(!clip.n) return; selmode=false; for(int i=0;i<nents;i++) ents[i].sel=false; Str s; s.d(clip.n).s(cut?" item(s) ready to move":" item(s) copied"); notify(cut?"Cut":"Copied",s.b); }
static void do_paste(){
  Prog pg={"Copying",0,0,false}; if(clip.cut) pg.verb="Moving"; int ok=0, fail=0;
  for(int i=0;i<clip.n&&!pg.cancel;i++){ const char* nm=leaf(clip.p[i]); char to[192]; unique_path(cwd,nm,to,192);
    int fl=str_len(clip.p[i]); bool inside=fs_stat(clip.p[i])==2&&str_len(to)>fl&&to[fl]=='/'; for(int k=0;k<fl&&inside;k++) if(to[k]!=clip.p[i][k]) inside=false; if(inside){ fail++; continue; }
    bool done=false; if(clip.cut&&same_vol(clip.p[i],to)) done=fs_rename(clip.p[i],to);
    if(!done){ done=copy_tree(clip.p[i],to,pg,0); if(done&&clip.cut){ Prog p2={"Cleaning up",0,0,false}; remove_tree(clip.p[i],p2,0); } } if(done) ok++; else fail++; }
  if(clip.cut) clip.n=0; refresh(); Str s; s.d(ok).s(" done"); if(fail) s.s(", ").d(fail).s(" failed"); if(pg.cancel) s.s(" (cancelled)"); notify("Files",s.b); ui_reset(); }
static void do_delete(){
  int n=nsel(); if(!n) return; Str q; q.d(n).s(n==1?" item":" items"); bool perm=!same_vol(cwd,"/sd")||in_trash(cwd);
  if(!confirm(perm?"Delete permanently":"Move to recycle bin",q.b)){ return; }
  Prog pg={perm?"Deleting":"Moving to recycle bin",0,0,false}; for(int i=0;i<nents&&!pg.cancel;i++) if(ents[i].sel){ char p[192]; join(cwd,ents[i].name,p,192);
    if(perm){ remove_tree(p,pg,0); if(in_trash(cwd)){ /* drop the index line lazily */ } } else if(!trash_put(p)){ if(confirm("Could not use the recycle bin","Delete permanently instead?")) remove_tree(p,pg,0); } }
  selmode=false; refresh(); ui_reset(); }
static void new_item(bool folder){ char nm[100]=""; if(!prompt(folder?"New folder":"New text file",nm,98)||!nm[0]) return; char p[192]; join(cwd,nm,p,192); if(exists(p)){ message("Name taken","Something with that name already exists."); return; }
  if(!(folder?fs_mkdir(p):fs_write(p,"",0))) message("Could not create","The name is not allowed or the disk is full."); refresh(); }
static void rename_sel(){ for(int i=0;i<nents;i++) if(ents[i].sel){ char nm[100]; str_cpy(nm,leaf(ents[i].name),100); if(!prompt("Rename",nm,98)||!nm[0]) return; char a[192],b[192]; join(cwd,ents[i].name,a,192); join(cwd,nm,b,192);
      if(!str_eq(a,b)&&exists(b)&&!(str_len(a)==str_len(b))){ message("Name taken","Something with that name already exists."); return; } if(!fs_rename(a,b)) message("Not renamed","The name is not allowed."); selmode=false; refresh(); return; } }
static void places_add(const char* p){ char line[200]; Str s; s.s(p).c('\n'); str_cpy(line,s.b,200); fs_write("/sd/.places",line,str_len(line),true); notify("Places","Folder added to places."); }
static void do_search(){ char q[40]=""; if(!prompt("Search in this folder",q,38)||!q[0]) return; nents=0; int vis=0; { int top=page("Files"); (void)top; g_center(SW()/2,SH()/2,"Searching...",15,th.dim); frame(); }
  search_rec(cwd,"",q,0,vis); sort_ents(); searching=true; }
static void storage_info(){ u32 fk=fat_free_kb(), tk=fat_total_kb(); Str s; char a[24],b[24]; fmt_size(fk*1024,a); fmt_size(tk*1024,b); s.s("SD card: ").s(a).s(" free of ").s(b); char t[200]; str_cpy(t,s.b,200); Str h; h.s("\nRAM: ").d((int)(heap_free()>>20)).s(" MB free of ").d((int)(heap_total()>>20)).s(" MB"); int k=str_len(t); str_cpy(t+k,h.b,200-k); if(fs_host_up()){ k=str_len(t); str_cpy(t+k,"\nPC folder: shared (FlyOS-Share)",200-k); } message("Storage",t); }
void app_files(){
  ents=(Fe*)kalloc(sizeof(Fe)*MAXE); if(!ents){ message("Out of memory","Close an app and try again."); return; } nents=0; clip.n=0; selmode=false;
  if(fs_stat("/sd")!=2) str_cpy(cwd,"/",192); else str_cpy(cwd,"/sd",192); refresh(); ui_reset();
  int scroll=0; u32 press_t=0; int press_i=-1, px0=0, py0=0; bool lp=false;
  for(;;){
    int top=page("Files"), W=SW(), H=SH(); (void)H; int bot=bottom();
    // header: up, path, tools
    int y=top; bool narrow=W<340;
    if(icon_button(24,y+18,I_LEFT)){ if(searching) refresh(); else if(!str_eq(cwd,"/")) go_up(); scroll=0; in={}; continue; }
    { const char* rootn=in_trash(cwd)?"Recycle bin":0; (void)rootn; char shown[100]; const char* c=cwd; int cl=str_len(c); if(cl>26){ int k=cl-24; while(k<cl&&c[k]!='/') k++; Str s; s.s("...").s(c+k); str_cpy(shown,s.b,100); } else str_cpy(shown,c,100); if(searching) str_cpy(shown,"Search results",100);
      g_text(52,y+9,shown,14,th.text,FACE_MONO,W-52-(narrow?100:136)); }
    int bx=W-20; icon_n("three-dots-vertical",bx,y+18,18,th.text); bool more=hit(bx-18,y,36,36); bx-=34;
    icon_n(gridv?"list-ul":"grid-3x3-gap-fill",bx,y+18,18,th.text); bool vtog=hit(bx-17,y,34,36); bx-=34;
    icon_n("search",bx,y+18,17,th.text); bool srch=hit(bx-17,y,34,36); bx-=34;
    icon_n(selmode?"check-circle-fill":"check2-square",bx,y+18,18,selmode?th.accent:th.text); bool seltog=hit(bx-17,y,34,36);
    if(hit(48,y,W-48-(narrow?100:136),36)&&!(more||vtog||srch||seltog)){ // breadcrumb jump
      static char anc[8][192]; static const char* ai[8]; int na=0; char t[192]; str_cpy(t,cwd,192); for(;;){ str_cpy(anc[na],t,192); ai[na]=anc[na]; na++; if(str_eq(t,"/")||na>=8) break; char u[192]; fs_abspath_n(t,"..",u,192); str_cpy(t,u,192); }
      int a=menu("Go to",ai,na); if(a>=0){ go(anc[a]); scroll=0; } continue; }
    y+=40;
    // places
    { static const char* const PN[]={"SD card","Phone","PC folder","Music","Recycle bin"}; static const char* const PI[]={"sd-card-fill","phone-fill","pc-display","music-note-list","trash3-fill"}; const char* paths[5]={"/sd","/","/host",0,TRASH};
      char mus[40]=""; if(fs_stat("/sd/Music")==2) str_cpy(mus,"/sd/Music",40); else if(fs_stat("/host/Music")==2) str_cpy(mus,"/host/Music",40); paths[3]=mus[0]?mus:0;
      int cnt=0; int ids[5]; for(int i=0;i<5;i++){ if(i==2&&!fs_host_up()) continue; if(i==3&&!paths[3]) continue; ids[cnt++]=i; }
      int total=0; int lw[5]; for(int k=0;k<cnt;k++){ lw[k]=g_measure(PN[ids[k]],12); total+=lw[k]+38; } bool labels=total<=W-24; int x=12;
      for(int k=0;k<cnt;k++){ int i=ids[k]; int w=labels?lw[k]+38:34; bool cur=false; { const char* pth=paths[i]; int pl=str_len(pth); cur=i==1?str_eq(cwd,"/"):i==0?(cwd[0]=='/'&&cwd[1]=='s'&&cwd[2]=='d'&&!in_trash(cwd)):(!searching&&pl&&cwd[0]&&!str_eq(pth,"/")&&[&]{ for(int q=0;q<pl;q++) if(cwd[q]!=pth[q]) return false; return !cwd[pl]||cwd[pl]=='/'; }()); }
        g_rect(x,y,w,30,15,cur?fade(th.accent,110):th.card); icon_n(PI[i],x+17,y+15,15,cur?th.text:th.dim); if(labels) g_text(x+31,y+8,PN[i],12,cur?th.text:th.dim,FACE_UI);
        if(hit(x,y,w,30)){ if(i==1) go("/"); else if(paths[i]){ if(fs_stat(paths[i])==2) go(paths[i]); else message("Not available","That location is not available."); } scroll=0; } x+=w+6; } }
    y+=36;
    if(!searching&&cwd[0]=='/'&&cwd[1]=='s'&&cwd[2]=='d'&&cwd[3]==0){ u32 fk=fat_free_kb(), tk=fat_total_kb(); if(tk){ int used=(int)((tk-fk)*(W-48)/tk); g_rect(24,y+2,W-48,4,2,th.card2); g_rect(24,y+2,used<4?4:used,4,2,th.accent); Str s; char a[24]; fmt_size(fk*1024,a); s.s(a).s(" free"); g_text(24,y+9,s.b,11,th.dim); y+=26; } }
    int barh=selmode?58:(clip.n?58:0); int vy0=y, vy1=bot-barh;
    // list or grid
    const int RH=58; int cols=gridv?(W-16)/104:1; if(cols<2&&gridv) cols=2; int tw=gridv?(W-16)/cols:W-24, th_=gridv?112:RH;
    int rows=gridv?(nents+cols-1)/cols:nents; int maxs=rows*th_-(vy1-vy0); if(maxs<0) maxs=0;
    scroll-=in.scroll; if(scroll>maxs) scroll=maxs; if(scroll<0) scroll=0;
    g_clip(0,vy0,W,vy1-vy0);
    if(!nents) g_center(W/2,vy0+60,searching?"No matches":in_trash(cwd)?"The recycle bin is empty":"This folder is empty",14,th.dim);
    for(int i=0;i<nents;i++){ int r=gridv?i/cols:i, c=gridv?i%cols:0; int ry=vy0+r*th_-scroll; if(ry>vy1||ry+th_<vy0) continue; Fe& e=ents[i];
      int rx=gridv?8+c*tw:12; Col ic=TCOL[e.type];
      if(!gridv){ card(rx,ry+3,tw,RH-6); if(e.sel) g_rect(rx,ry+3,tw,RH-6,12,fade(th.accent,80));
        g_disc(rx+27,ry+29,18,fade(ic,50)); icon_n(TICON[e.type],rx+27,ry+29,18,ic);
        int rw=selmode?W-24-92:W-24-72; g_text(rx+56,ry+10,e.name,15,th.text,FACE_UI,rw); char sz[24],dt[24],sub[64]; fmt_date(e.md,e.mt,dt); if(e.dir) str_cpy(sub,dt,64); else { fmt_size(e.size,sz); Str s; s.s(sz); if(dt[0]) s.s("  |  ").s(dt); str_cpy(sub,s.b,64); } g_text(rx+56,ry+31,sub,12,th.dim,FACE_UI,rw);
        if(selmode){ g_ring(rx+tw-24,ry+29,10,2,e.sel?th.accent:th.dim); if(e.sel){ g_disc(rx+tw-24,ry+29,7,th.accent); icon_n("check-lg",rx+tw-24,ry+29,10,th.onacc); } } }
      else { card(rx+3,ry+3,tw-6,th_-6); if(e.sel) g_rect(rx+3,ry+3,tw-6,th_-6,12,fade(th.accent,80)); g_disc(rx+tw/2,ry+36,24,fade(ic,50)); icon_n(TICON[e.type],rx+tw/2,ry+36,26,ic);
        g_center(rx+tw/2,ry+68,e.name,12,th.text,FACE_UI,tw-14); char sz[24]; if(!e.dir){ fmt_size(e.size,sz); g_center(rx+tw/2,ry+86,sz,11,th.dim); }
        if(selmode){ g_ring(rx+tw-16,ry+16,9,2,e.sel?th.accent:th.dim); if(e.sel) g_disc(rx+tw-16,ry+16,6,th.accent); } } }
    g_noclip();
    if(maxs>0){ int bh=(vy1-vy0)*(vy1-vy0)/(rows*th_); if(bh<24) bh=24; g_rect(W-4,vy0+(vy1-vy0-bh)*scroll/maxs,3,bh,1,fade(th.dim,120)); }
    // touch: tap opens or toggles, long press selects
    auto idx_at=[&](int x,int yy)->int{ if(yy<vy0||yy>=vy1) return -1; int r=(yy-vy0+scroll)/th_; int c=gridv?(x-8)/tw:0; if(gridv&&(x<8||c>=cols)) return -1; int i=gridv?r*cols+c:r; return i>=0&&i<nents?i:-1; };
    if(in.down&&press_i==-1&&!lp){ int i=idx_at(in.x,in.y); if(i>=0){ press_i=i; press_t=millis(); px0=in.x; py0=in.y; } }
    if(in.down&&press_i>=0&&!lp){ int dx=in.x-px0, dy=in.y-py0; if(dx>10||dx<-10||dy>10||dy<-10) press_i=-1; else if(millis()-press_t>450){ selmode=true; ents[press_i].sel=!ents[press_i].sel; lp=true; } }
    if(!in.down){ if(!lp&&in.tap&&in.y>=vy0&&in.y<vy1){ int i=idx_at(in.x,in.y); if(i>=0){ in.tap=false; Fe& e=ents[i]; char p[192]; join(cwd,e.name,p,192);
          if(selmode){ e.sel=!e.sel; } else if(e.dir){ if(in_trash(cwd)){} go(p); scroll=0; } else if(in_trash(cwd)){ static const char* const A[3]={"Restore","Delete permanently","Properties"}; static const char* const IC[3]={"arrow-counterclockwise","trash3","info-circle"}; int a=cmenu(e.name,A,IC,3); if(a==0){ if(!trash_restore(e.name)) message("Could not restore","The original folder is gone or the name is taken."); refresh(); } else if(a==1&&confirm("Delete permanently",e.name)){ Prog pg={"Deleting",0,0,false}; remove_tree(p,pg,0); refresh(); } else if(a==2) props(p); }
          else if(searching){ char dir[192]; str_cpy(dir,p,192); int k=str_len(dir); while(k>0&&dir[k]!='/') k--; if(k>0) dir[k]=0; else str_cpy(dir,"/",192); static const char* const A[2]={"Open","Show in folder"}; static const char* const IC[2]={"box-arrow-up-right","folder2-open"}; int a=cmenu(e.name,A,IC,2); if(a==0) open_file(p,leaf(p),e.type); else if(a==1){ go(dir); scroll=0; } }
          else open_file(p,e.name,e.type); } }
      press_i=-1; lp=false; }
    // selection / paste bar
    if(selmode||clip.n){ int by=bot-barh; g_rect(0,by,W,barh,0,fade(th.bg,235)); g_rect(0,by,W,1,0,th.line);
      if(selmode){ int n=nsel(); Str s; s.d(n).s(" selected"); g_text(16,by+5,s.b,11,th.dim);
        static const char* const IN[5]={"clipboard","scissors","trash3","pencil","three-dots"}; static const char* const LB[5]={"Copy","Cut","Delete","Rename","More"}; int bw=W/5;
        for(int i=0;i<5;i++){ int cx=bw*i+bw/2; bool en=n>0&&(i!=3||n==1); Col c=en?th.text:fade(th.dim,110); icon_n(IN[i],cx,by+28,18,i==2?(en?th.danger:c):c); g_center(cx,by+42,LB[i],10,c,FACE_UI);
          if(en&&hit(bw*i,by+8,bw,50)){ if(i==0) set_clip(false); else if(i==1) set_clip(true); else if(i==2) do_delete(); else if(i==3) rename_sel(); else {
              static const char* const MI[6]={"Select all","Invert selection","Properties","Add folder to places","Clear selection","Cancel"}; static const char* const MC[6]={"check-all","arrow-left-right","info-circle","bookmark-plus","x-circle","x-lg"}; int a=cmenu("Selection",MI,MC,6);
              if(a==0) for(int k=0;k<nents;k++) ents[k].sel=true; else if(a==1) for(int k=0;k<nents;k++) ents[k].sel=!ents[k].sel; else if(a==2){ for(int k=0;k<nents;k++) if(ents[k].sel){ char p[192]; join(cwd,ents[k].name,p,192); props(p); break; } }
              else if(a==3){ for(int k=0;k<nents;k++) if(ents[k].sel&&ents[k].dir){ char p[192]; join(cwd,ents[k].name,p,192); places_add(p); } } else if(a==4) for(int k=0;k<nents;k++) ents[k].sel=false; else if(a==5) selmode=false; } } } }
      else { Str s; s.s(clip.cut?"Move ":"Paste ").d(clip.n).s(clip.n==1?" item here":" items here"); if(button(12,by+7,W-76,44,s.b,true,I_CHECK)){ do_paste(); } if(button(W-56,by+7,44,44,"",false,I_CLOSE)) clip.n=0; } }
    // header actions
    if(seltog){ selmode=!selmode; if(!selmode) for(int i=0;i<nents;i++) ents[i].sel=false; }
    if(vtog){ gridv=!gridv; scroll=0; }
    if(srch){ do_search(); scroll=0; }
    if(more){ static const char* const MI[10]={"New folder","New text file","Sort by name","Sort by size","Sort by date","Sort by type","Reverse order","Show hidden files","Storage info","Refresh"}; static const char* const MC[10]={"folder-plus","file-earmark-plus","sort-alpha-down","hdd-fill","calendar3","tags","arrow-down-up","eye","pie-chart","arrow-clockwise"};
      if(in_trash(cwd)){ static const char* const TI[3]={"Empty recycle bin","Refresh","Storage info"}; static const char* const TC[3]={"trash3-fill","arrow-clockwise","pie-chart"}; int a=cmenu("Recycle bin",TI,TC,3); if(a==0&&confirm("Empty recycle bin","All items will be deleted permanently.")){ Prog pg={"Deleting",0,0,false}; for(int i=0;i<nents;i++){ char p[192]; join(cwd,ents[i].name,p,192); remove_tree(p,pg,0); } char ix[64]; Str s; s.s(TRASH).s("/.index"); str_cpy(ix,s.b,64); fs_remove(ix); refresh(); } else if(a==1) refresh(); else if(a==2) storage_info(); }
      else { int a=cmenu("Files",MI,MC,10); if(a==0) new_item(true); else if(a==1) new_item(false); else if(a>=2&&a<=5){ sortm=a-2; refresh(); } else if(a==6){ sorta^=1; refresh(); } else if(a==7){ showhid=!showhid; refresh(); } else if(a==8) storage_info(); else if(a==9) refresh(); } }
    if(in.key==K_DELETE&&selmode) do_delete();
    if(!frame()){ if(searching){ refresh(); continue; } if(selmode){ selmode=false; for(int i=0;i<nents;i++) ents[i].sel=false; continue; } if(!str_eq(cwd,"/")&&!str_eq(cwd,"/sd")){ go_up(); scroll=0; continue; } break; }
  }
  kfree(ents); ents=0;
}
