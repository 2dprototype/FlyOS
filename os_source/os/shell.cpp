// flysh: variables, globs, pipes, > >>, ;, &, scripts
#include "ui.h"
#define OUT 4096
struct Out { char* b; int n; void c(char ch){ if(n<OUT-1){ b[n++]=ch; b[n]=0; } } void s(const char* p){ while(*p) c(*p++); }
  void line(const char* p){ s(p); c('\n'); } };
static char cwd[64]="/"; static char vn[8][12], vv[8][48]; static int depth; static bool quit;
static const char* getvar(const char* n){ for(int i=0;i<8;i++) if(str_eq(vn[i],n)) return vv[i]; return ""; }
static void setvar(const char* n,const char* v){ for(int i=0;i<8;i++) if(str_eq(vn[i],n)||!vn[i][0]){ str_cpy(vn[i],n,12); str_cpy(vv[i],v,48); return; } }
static bool glob(const char* p,const char* s){ if(!*p) return !*s; if(*p=='*') return glob(p+1,s)||(*s&&glob(p,s+1)); return *s&&(*p=='?'||*p==*s)&&glob(p+1,s+1); }
static bool has(const char* h,const char* n){ for(;*h;h++){ const char* a=h; const char* b=n; while(*b&&*a==*b){a++;b++;} if(!*b) return true; } return !*n; }
static void exec_line(const char* line,Out& out);
struct LsCtx { Out* o; const char* pat; };
static void ls_cb(const char* n,u32 sz,bool dir,void* c){ Out& o=*((LsCtx*)c)->o; Str s; s.s(n); if(dir) s.c('/'); else { while(s.n<14) s.c(' '); s.d(sz); } o.line(s.b); }
struct FindCtx { Out* o; const char* dir; const char* pat; int depth; };
static void find_cb(const char* n,u32,bool dir,void* c){
  FindCtx& f=*(FindCtx*)c; char p[64]; fs_abspath(f.dir,n,p); if(!f.pat||glob(f.pat,n)) f.o->line(p);
  if(dir&&f.depth<4){ FindCtx s={f.o,p,f.pat,f.depth+1}; fs_list(p,find_cb,&s); }
}
// read a file argument, or the piped input when there is none
static const char* source(const char* arg,const char* in,char* tmp,Out& out){
  if(!arg) return in; char p[64]; fs_abspath(cwd,arg,p); int n=fs_read(p,tmp,OUT-1);
  if(n<0){ out.s("no such file: "); out.line(arg); tmp[0]=0; return tmp; } tmp[n]=0; return tmp;
}
static void run(char** a,int n,const char* in,Out& out){
  const char* c=a[0]; char p[64],q[64]; if(n>1) fs_abspath(cwd,a[1],p);
  auto is=[&](const char* s){ return str_eq(c,s); }; auto fail=[&](const char* m){ out.s(c); out.s(": "); out.line(m); };
  auto need=[&](int k){ if(n<k){ fail("missing argument"); return false; } return true; };
  if(is("help")){ out.line("echo ls cd pwd cat cp mv rm\nmkdir touch grep wc head find\nmount umount df free ps kill\nsleep date uptime uname sh set\nping wget call sms ussd at\nnotify copy run crash hang\nclear exit reboot off\n| > >> ; & $VAR * ?"); }
  else if(is("echo")){ for(int i=1;i<n;i++){ out.s(a[i]); if(i<n-1) out.c(' '); } out.c('\n'); }
  else if(is("pwd")) out.line(cwd);
  else if(is("cd")){ if(n<2) str_cpy(p,"/",64); if(fs_stat(p)==2) str_cpy(cwd,p,64); else fail("no such directory"); }
  else if(is("ls")){ int k=1; while(k<n&&a[k][0]=='-') k++; if(k<n) fs_abspath(cwd,a[k],p); else str_cpy(p,cwd,64); LsCtx x={&out,0};
    if(fs_stat(p)==1) out.line(a[k]); else if(!fs_list(p,ls_cb,&x)) fail("not found"); }
  else if(is("cat")||is("grep")||is("wc")||is("head")){
    char* tmp=(char*)kalloc(OUT); if(!tmp) return;
    if(is("cat")){ if(n<2) out.s(in); else for(int i=1;i<n;i++) out.s(source(a[i],in,tmp,out)); }
    else if(is("grep")){ if(need(2)){ const char* s=source(n>2?a[2]:0,in,tmp,out); char ln[96]; int k=0;
          for(;;s++){ if(*s=='\n'||!*s){ ln[k]=0; if(k&&has(ln,a[1])) out.line(ln); k=0; if(!*s) break; } else if(k<95) ln[k++]=*s; } } }
    else if(is("wc")){ const char* s=source(n>1?a[1]:0,in,tmp,out); int l=0,w=0,b=0; bool inw=false;
      for(;*s;s++,b++){ if(*s=='\n') l++; bool sp=*s==' '||*s=='\n'; if(!sp&&!inw) w++; inw=!sp; } Str r; r.d(l).c(' ').d(w).c(' ').d(b); out.line(r.b); }
    else { const char* s=source(n>1?a[1]:0,in,tmp,out); for(int l=0;*s&&l<5;s++){ out.c(*s); if(*s=='\n') l++; } }
    kfree(tmp); }
  else if(is("cp")||is("mv")){ if(need(3)){ fs_abspath(cwd,a[2],q);
      if(fs_stat(q)==2){ const char* base=a[1]; for(const char* s=a[1];*s;s++) if(*s=='/') base=s+1; char d[64]; str_cpy(d,q,64); fs_abspath(d,base,q); }
      u32 sz=0; if(fs_stat(p,&sz)!=1){ fail("no such file"); return; } if(str_eq(p,q)){ fail("same file"); return; }
      char* t=(char*)kalloc(sz+1); if(!t) return; int k=fs_read(p,t,sz);
      if(k<0||!fs_write(q,t,k)) fail("write failed"); else if(is("mv")) fs_remove(p); kfree(t); } }
  else if(is("rm")){ for(int i=1;i<n;i++){ fs_abspath(cwd,a[i],p); if(!fs_remove(p)) fail("cannot remove"); } }
  else if(is("mkdir")){ if(need(2)&&!fs_mkdir(p)) fail("failed"); }
  else if(is("touch")){ if(need(2)&&!fs_write(p,"",0,true)) fail("failed"); }
  else if(is("fstest")){ int bad=0; auto chk=[&](bool ok,const char* what){ if(!ok){ bad++; Str t; t.s("FAIL ").s(what); out.line(t.b); } };
    fs_mkdir("/sd/Test Folder"); chk(fs_stat("/sd/Test Folder")==2,"mkdir long");
    chk(fs_write("/sd/Test Folder/A Long File Name.txt","hello",5),"write long"); char b[16]; chk(fs_read("/sd/test folder/a long file name.txt",b,16)==5,"read ci");
    chk(fs_write("/sd/Test Folder/Mixed Case.MP3","x",1),"write 2"); chk(fs_write("/sd/lower.txt","y",1),"write lower"); chk(fs_write("/sd/UPPER.TXT","y",1),"write upper");
    chk(fs_rename("/sd/Test Folder/A Long File Name.txt","/sd/Test Folder/Renamed \xC3\xA9 file.txt"),"rename"); chk(fs_stat("/sd/Test Folder/Renamed \xC3\xA9 file.txt")==1,"stat renamed");
    fs_mkdir("/sd/Test Folder/Sub"); chk(fs_rename("/sd/Test Folder/Mixed Case.MP3","/sd/Test Folder/Sub/Moved.mp3"),"move"); chk(fs_stat("/sd/Test Folder/Sub/Moved.mp3")==1,"stat moved");
    u32 n=3000000; char* big=(char*)kalloc(n); char* rd=(char*)kalloc(n); if(big&&rd){ for(u32 i=0;i<n;i++) big[i]=(char)(i*7+i/512); u32 t0=millis(); chk(fs_write("/sd/Test Folder/big.bin",big,n),"write big"); u32 t1=millis(); chk(fs_read("/sd/Test Folder/big.bin",rd,n)==(int)n,"read big");
      bool same=true; for(u32 i=0;i<n;i++) if(rd[i]!=big[i]){ same=false; break; } chk(same,"big compare"); Str t; t.s("3MB write ").d(t1-t0).s(" ms, read ").d(millis()-t1).s(" ms"); out.line(t.b);
      char part[100]; chk(fs_read_at("/sd/Test Folder/big.bin",70000,part,100)==100,"read_at"); bool ps=true; for(int i=0;i<100;i++) if(part[i]!=big[70000+i]) ps=false; chk(ps,"read_at data"); }
    kfree(big); kfree(rd);
    chk(!fs_remove("/sd/Test Folder"),"nonempty dir kept"); chk(fs_remove("/sd/Test Folder/big.bin"),"rm big"); chk(fs_remove("/sd/Test Folder/Sub/Moved.mp3"),"rm moved"); chk(fs_remove("/sd/Test Folder/Sub"),"rm sub"); chk(fs_remove("/sd/Test Folder/Renamed \xC3\xA9 file.txt"),"rm renamed"); chk(fs_remove("/sd/Test Folder"),"rm dir");
    fs_write("/sd/keep me.txt","keep",4); fs_mkdir("/sd/Keep Dir"); fs_write("/sd/Keep Dir/in side.txt","z",1);
    out.line(bad?"fstest: FAILED":"fstest: all passed"); }
  else if(is("find")){ if(n<2) str_cpy(p,cwd,64); FindCtx f={&out,p,n>2?a[2]:0,0}; fs_list(p,find_cb,&f); }
  else if(is("mount")){ if(n>1){ if(!fs_mount(p)) fail("failed"); } else { out.line("ramfs on /"); if(*fs_mountpoint()){ out.s("sdcard(fat16) on "); out.line(fs_mountpoint()); } } }
  else if(is("umount")){ if(!fs_umount()) fail("nothing mounted"); }
  else if(is("df")){ Str s; if(*fs_mountpoint()) s.s("sd free ").d(fat_free_kb()).s(" KB"); else s.s("sd not mounted"); out.line(s.b); }
  else if(is("free")){ Str s; s.s("total ").d(heap_total()/1024).s("K free ").d(heap_free()/1024).s("K"); out.line(s.b); }
  else if(is("ps")){ TaskInfo t[MAX_TASKS]; int k=task_list(t,MAX_TASKS); out.line("PID TICKS STATE NAME");
    for(int i=0;i<k;i++){ Str s; s.d(t[i].pid).s("  ").d(t[i].ticks).s(t[i].sleeping?"  sleep ":"  run   ").s(t[i].name); out.line(s.b); } }
  else if(is("kill")){ if(need(2)&&!task_kill(str_int(a[1]))) fail("cannot kill"); }
  else if(is("sleep")){ if(need(2)) for(int i=str_int(a[1])*10;i>0;i--){ task_sleep(100); watchdog_feed(); } }
  else if(is("notify")){ if(need(2)) notify("Terminal",a[1]); }
  else if(is("copy")){ if(need(2)){ reg(R_CLIP_SET)=(u32)a[1]; } }
  else if(is("reboot")) reg(R_POWER)=2;
  else if(is("date")){ u32 d=reg(R_DATE),t=rtc(); Str s; s.d(d/10000).c('-').d(d/100%100,2).c('-').d(d%100,2).c(' ').d(t/3600,2).c(':').d(t/60%60,2); out.line(s.b); }
  else if(is("uptime")){ Str s; s.d(millis()/1000).s(" s"); out.line(s.b); }
  else if(is("uname")) out.line("FlyOS 3.0 flyboard i386");
  else if(is("set")){ for(int i=0;i<8;i++) if(vn[i][0]){ out.s(vn[i]); out.c('='); out.line(vv[i]); } }
  else if(is("sh")){ if(need(2)){ char* t=(char*)kalloc(2048); int k=fs_read(p,t,2047);
      if(k<0||depth>2) fail("cannot run"); else { t[k]=0; depth++; char* s=t; while(*s){ char* e=s; while(*e&&*e!='\n') e++; char z=*e; *e=0; exec_line(s,out); s=z?e+1:e; } depth--; } kfree(t); } }
  else if(is("ping")||is("wget")){ if(need(2)){ char host[48]; const char* u=a[1]; const char* h=u; if(has(u,"http://")) h=u+7;
      int k=0; while(*h&&*h!='/'&&*h!=':'&&k<47) host[k++]=*h++; host[k]=0; int port=80; if(*h==':'){ port=str_int(h+1); while(*h&&*h!='/') h++; }
      char* r=(char*)kalloc(OUT); Str m;
      if(is("ping")) m.s("AT+PING=").s(host); else m.s("AT+HTTPGET=").s(host).c(',').d(port).c(',').s(*h?h:"/");
      bool ok=modem(m.b,r,OUT);
      if(!ok) fail("network error");
      else if(is("wget")&&n>2){ fs_abspath(cwd,a[2],q); if(!fs_write(q,r,str_len(r))) fail("save failed"); } else out.s(r);
      kfree(r); } }
  else if(is("ussd")||is("at")){ if(need(2)){ Str m; if(is("ussd")) m.s("AT+CUSD="); m.s(a[1]); char r[128]; modem(m.b,r,128); out.s(r); } }
  else if(is("call")){ if(need(2)) call_screen(a[1],false); }
  else if(is("sms")){ if(need(3)){ Str m; m.s("AT+CMGS=").s(a[1]).c(','); for(int i=2;i<n;i++){ m.s(a[i]); if(i<n-1) m.c(' '); } out.line(modem(m.b)?"sent":"failed"); } }
  else if(is("run")){ if(need(2)){ int k=fs_read(p,(char*)APP_ADDR,APP_MAX); if(k<=0) fail("cannot load"); else ((void(*)())APP_ADDR)(); } }
  else if(is("crash")){ *(volatile int*)0x1000=0; }          // write to read-only code -> fault
  else if(is("hang")){ for(;;){} }
  else if(is("clear")) out.c(12);
  else if(is("exit")) quit=true;
  else if(is("off")) reg(R_POWER)=1;
  else fail("command not found");
}
static void job_task(void* arg){
  char* line=(char*)arg; Out o={(char*)kalloc(OUT),0}; o.b[0]=0; exec_line(line,o);
  fs_write("/tmp/job.log",o.b,o.n,true); notify("Terminal","Background job finished"); kfree(arg);
}
static void pipeline(char* s,Out& out){
  char* in=(char*)kalloc(OUT); char* tmp=(char*)kalloc(OUT); char* words=(char*)kalloc(1024); in[0]=0;
  while(s){
    char* next=0; for(char* q=s,quote=0;*q;q++){ if(*q=='"') quote=!quote; if(*q=='|'&&!quote){ *q=0; next=q+1; break; } }
    char* a[24]; int n=0,w=0; char redir[64]=""; int mode=0;
    for(const char* p=s;*p&&n<23;){
      while(*p==' ') p++; if(!*p) break;
      if(*p=='>'){ mode=1; p++; if(*p=='>'){ mode=2; p++; } continue; }
      char* t=words+w; bool quote=false,star=false;
      for(;*p&&w<1000&&(quote||(*p!=' '&&*p!='>'));p++){
        if(*p=='"'){ quote=!quote; continue; }
        if(*p=='$'){ char v[12]; int k=0; while(((p[1]|32)>='a'&&(p[1]|32)<='z')&&k<11) v[k++]=*++p; v[k]=0; for(const char* x=getvar(v);*x&&w<1000;) words[w++]=*x++; continue; }
        if((*p=='*'||*p=='?')&&!quote) star=true; words[w++]=*p; }
      words[w++]=0;
      if(mode&&!redir[0]){ fs_abspath(cwd,t,redir); continue; }
      int before=n;
      if(star){                                        // expand dir/pattern
        int cut=-1; for(int i=0;t[i];i++) if(t[i]=='/') cut=i;
        static char dir[64],pre[64]; str_cpy(pre,t,cut+2>64?64:cut+2); fs_abspath(cwd,cut<0?".":pre,dir);
        struct G { char** a; int* n; char* w; int* wn; const char* pat; const char* pre; } g={a,&n,words,&w,t+cut+1,pre};
        fs_list(dir,[](const char* nm,u32,bool,void* c){ G& g=*(G*)c; if(glob(g.pat,nm)&&*g.n<23&&*g.wn<900){
          Str full; full.s(g.pre).s(nm); char* d=g.w+*g.wn; str_cpy(d,full.b,96); g.a[(*g.n)++]=d; *g.wn+=str_len(d)+1; } },&g); }
      if(n==before) a[n++]=t;
    }
    Out o={tmp,0}; tmp[0]=0;
    if(n){ char* eq=a[0]; while(*eq&&*eq!='=') eq++; if(*eq&&n==1){ *eq=0; setvar(a[0],eq+1); } else run(a,n,in,o); }
    if(mode&&redir[0]){ if(!fs_write(redir,o.b,o.n,mode==2)) out.line("redirect failed"); o.n=0; tmp[0]=0; }
    if(next){ memcpy(in,tmp,o.n+1); } else out.s(tmp);
    s=next;
  }
  kfree(in); kfree(tmp); kfree(words);
}
static void exec_line(const char* line,Out& out){
  char buf[192]; str_cpy(buf,line,192); char* s=buf;
  while(*s){
    char* e=s; bool quote=false; while(*e&&(quote||(*e!=';'&&*e!='&'))){ if(*e=='"') quote=!quote; e++; }
    char sep=*e; *e=0; while(*s==' ') s++;
    if(*s&&*s!='#'){
      if(sep=='&'){ char* c=(char*)kalloc(192); str_cpy(c,s,192);  ((u32*)c)[-1]=(u32)-1;  // the job outlives its terminal
        int pid=task_spawn("job",job_task,c);
        if(pid>0){ Str m; m.s("[job] pid ").d(pid); out.line(m.b); } else out.line("cannot start job"); }
      else pipeline(s,out); }
    s=sep?e+1:e;
  }
}
// ---- terminal window ----
static char term[96][64]; static int rows,col;
static void tput(char c){
  if(c==12){ rows=col=0; term[0][0]=0; return; }
  if(c=='\n'||col==62){ col=0; if(rows<95) rows++; else for(int i=0;i<95;i++) memcpy(term[i],term[i+1],64); term[rows][0]=0; if(c=='\n') return; }
  term[rows][col++]=c; term[rows][col]=0;
}
void app_terminal(){
  char line[128]=""; static char last[128]; quit=false; int scroll=0; ui_reset();
  if(!rows&&!col) for(const char* m="flysh. Type help for commands.\n";*m;) tput(*m++);
  while(!quit){
    int top=page(SH()<500?0:"Terminal"), W=SW(), ky=bottom()-keyboard_height();
    g_rect(8,top,W-16,ky-top-6,14,0xF00B0A18);
    int lh=18, fit=(ky-top-38)/lh; if(fit<1) fit=1; int lastrow=col?rows:rows-1, first=lastrow-fit+1-scroll; if(first<0) first=0;
    g_clip(8,top,W-16,ky-top-6);
    for(int i=0;i<fit&&first+i<=lastrow;i++) g_text(18,top+8+i*lh,term[first+i],12,0xFF9DF5D8,FACE_MONO);
    Str p; p.s(cwd).s(" $ "); int n=str_len(line); p.s(line); p.c('_'); const char* v=p.b; while(*v&&g_measure(v,12,FACE_MONO)>W-40) v++;
    g_text(18,ky-28,v,12,0xFFFFFFFF,FACE_MONO);
    g_noclip();
    keyboard(line,sizeof line,ky,false);
    scroll+=in.scroll/lh; if(in.key==K_LEFT) scroll+=3; if(in.key==K_RIGHT) scroll-=3; if(scroll>lastrow-fit+1) scroll=lastrow-fit+1; if(scroll<0) scroll=0;
    if(in.key==K_UP) str_cpy(line,last,128); if(in.key==K_DOWN) line[0]=0;
    if(in.enter&&n){ str_cpy(last,line,128); for(const char* m="$ ";*m;) tput(*m++); for(int i=0;i<n;i++) tput(line[i]); tput('\n'); klog(line);
      Out o={(char*)kalloc(OUT),0}; if(o.b){ o.b[0]=0; exec_line(line,o); for(int i=0;i<o.n;i++) tput(o.b[i]); if(col) tput('\n');
        if(o.n&&o.b[0]!=12) klog(o.b); kfree(o.b); } line[0]=0; scroll=0; }
    if(!frame()) return;
  }
}
