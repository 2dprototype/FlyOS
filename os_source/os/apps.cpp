// Phone, Messages, Contacts, Web, Files and Notes.
#include "ui.h"
// the last `max` lines of a text file
struct Lines {
  char* buf=0; char* at[64]; int n=0;
  void load(const char* path,int max=64){
    kfree(buf); buf=0; n=0; u32 sz=0; if(fs_stat(path,&sz)!=1||!sz||sz>60000) return;
    buf=(char*)kalloc(sz+1); if(!buf) return; int k=fs_read(path,buf,sz); buf[k<0?0:k]=0;
    for(char* s=buf;*s;){ char* e=s; while(*e&&*e!='\n') e++; char z=*e; *e=0;
      if(*s){ if(n==max){ for(int i=1;i<n;i++) at[i-1]=at[i]; n--; } at[n++]=s; } s=z?e+1:e; }
  }
};
static void sanitize(char* s,const char* bad){ for(;*s;s++) for(const char* b=bad;*b;b++) if(*s==*b) *s=' '; }

// ---------------- phone ----------------
static Lines calls;
void app_phone(){
  char num[20]=""; int tab=0; List l;
  for(;;){
    bool small=SH()<500; int top=page(small?0:"Phone"), W=SW(); static const char* const T[2]={"Keypad","Recent"};
    tab=chips(top+(small?2:0),T,2,tab); int y=top+(small?38:44);
    if(tab==0){
      int n=str_len(num); g_center(W/2,y,n?num:"Enter a number",n?30:15,n?th.text:th.dim,FACE_LIGHT,W-32);
      y+=small?32:44; int rows=bottom()-y-(small?44:66), R=rows/(small?8:9); if(R>36) R=36; int px=R*2+(small?30:14), py=R*2-(small?0:2);
      static const char* const K[12]={"1","2","3","4","5","6","7","8","9","*","0","#"};
      if(small){ int kh=rows/4; for(int i=0;i<12;i++) if(button(W/2-105+(i%3)*72,y+(i/3)*kh+1,66,kh-3,K[i])&&n<18){ num[n++]=K[i][0]; num[n]=0; beep(600+i*50,50); } }
      else for(int i=0;i<12;i++){ int cx=W/2+(i%3-1)*px, cy=y+R+(i/3)*py;
        bool over=in.down&&(in.px-cx)*(in.px-cx)+(in.py-cy)*(in.py-cy)<R*R;
        g_hex(cx,cy,R,over?th.accent:th.card,over?th.accent2:th.card); g_center(cx,cy-R/2,K[i],R*2/3,th.text);
        if(hit(cx-R,cy-R+3,R*2,R*2-6)&&n<18){ num[n++]=K[i][0]; num[n]=0; beep(600+i*50,50); } }
      for(int i=0;i<in.nchars&&n<18;i++) if((in.chars[i]>='0'&&in.chars[i]<='9')||in.chars[i]=='*'||in.chars[i]=='#'||in.chars[i]=='+'){ num[n++]=in.chars[i]; num[n]=0; }
      int by=bottom()-(small?22:32);
      g_disc(W/2,by,small?20:26,0xFF12A56B); icon(I_PHONE,W/2,by,small?19:24,0xFFFFFFFF);
      if(((hit(W/2-28,by-28,56,56)||in.enter))&&*num){ call_screen(num,false); num[0]=0; continue; }
      if((icon_button(W/2+px,by,I_BKSP)||in.key==K_BACKSPACE)&&*num) num[str_len(num)-1]=0;
    } else {
      calls.load("/sd/calls.txt",40);
      int got=list(l,y,bottom(),calls.n,[](int i,void*)->Row{
        static char name[24]; const char* s=calls.at[calls.n-1-i]; const char* sp=s; while(*sp&&*sp!=' ') sp++;
        static char kind[10]; str_cpy(kind,s,sp-s+1<10?sp-s+1:10); contact_name(*sp?sp+1:s,name,24);
        return {name,kind[0]=='I'?"Incoming":kind[0]=='O'?"Outgoing":"Missed",0,I_PHONE}; },0,"No calls yet");
      if(got>=0){ const char* s=calls.at[calls.n-1-got]; while(*s&&*s!=' ') s++; if(*s){ call_screen(s+1,false); continue; } }
    }
    if(!frame()) return;
  }
}

// ---------------- messages ----------------
static Lines sms;
static bool sms_parse(const char* s,char* num,const char*& text){
  bool out=*s=='>'; if(out) s++; int i=0; while(*s&&*s!='|'&&i<23) num[i++]=*s++; num[i]=0;
  while(*s=='|'||*s==' ') s++; text=s; return out;
}
static void conversation(const char* number){
  char draft[120]=""; char name[24]; contact_name(number,name,24); int back=0; ui_reset();
  for(;;){
    sms.load("/sd/sms.txt");
    int top=page(name), W=SW(), ky=bottom()-keyboard_height(), by=ky-48;
    int end=by-6+back, shown=0; back+=in.scroll; if(back<0) back=0;
    g_clip(0,top,W,by-6-top);
    for(int i=sms.n-1;i>=0&&end>top;i--){              // newest at the bottom
      char num[24]; const char* text; bool out=sms_parse(sms.at[i],num,text); if(!str_eq(num,number)) continue;
      int w=g_measure(text,14)+28, max=W*3/4; if(w>max) w=max;
      int e; text_block(text,0,-9000,w-28,14,th.text,e); int h=e+9000+16, x=out?W-16-w:16; end-=h+8; shown++;
      g_rect(x,end,w,h,16,out?th.accent:th.card); text_block(text,x+14,end+9,w-28,14,out?0xFFFFFFFF:th.text,e); }
    g_noclip();
    if(!shown) g_center(W/2,top+30,"Say hello",14,th.dim);
    card(12,by,W-72,42); const char* v=draft; while(*v&&g_measure(v,15)>W-110) v++;
    g_text(26,by+11,*draft?v:"Message",15,*draft?th.text:th.dim);
    bool send=icon_button(W-34,by+21,I_SEND,true);
    keyboard(draft,sizeof draft,ky,false);
    if((send||in.enter)&&*draft){ sanitize(draft,"\n|"); send_sms(number,draft); draft[0]=0; back=0; }
    if(!frame()) break;
  }
  ui_reset();
}
void app_messages(){
  static char num[24][24]; static char name[24][24]; static char last[24][48]; static int count; List l;
  for(;;){
    sms.load("/sd/sms.txt"); count=0;
    for(int i=sms.n-1;i>=0&&count<24;i--){ char n[24]; const char* text; sms_parse(sms.at[i],n,text); bool seen=false;
      for(int k=0;k<count;k++) if(str_eq(num[k],n)) seen=true;
      if(!seen){ str_cpy(num[count],n,24); contact_name(n,name[count],24); str_cpy(last[count],text,48); count++; } }
    int top=page("Messages"), W=SW();
    bool add=icon_button(W-36,52,I_PLUS,true);
    int got=list(l,top,bottom(),count,[](int i,void*)->Row{ return {name[i],last[i],0,I_CHAT}; },0,"No messages. Tap + to write one.");
    if(add){ char to[20]=""; if(prompt("To number",to,20,1)&&*to) conversation(to); continue; }
    if(got>=0){ conversation(num[got]); continue; }
    if(!frame()) return;
  }
}

// ---------------- contacts ----------------
struct Person { char name[24], num[20]; };
static Person people[48]; static int npeople; static int shown_idx[48];
static void people_load(){
  static Lines f; f.load("/sd/contacts.txt",48); npeople=0;
  for(int i=0;i<f.n;i++){ char* c=f.at[i]; while(*c&&*c!=',') c++; if(!*c) continue; *c=0; str_cpy(people[npeople].name,f.at[i],24); str_cpy(people[npeople].num,c+1,20); npeople++; }
}
static void people_save(){
  char* b=(char*)kalloc(4096); if(!b) return; int n=0;
  for(int i=0;i<npeople;i++){ Str s; s.s(people[i].name).c(',').s(people[i].num).c('\n'); if(n+s.n<4096){ memcpy(b+n,s.b,s.n); n+=s.n; } }
  if(!fs_write("/sd/contacts.txt",b,n)) message("Not saved","The SD card is missing or full.");
  kfree(b);
}
static bool edit_person(Person& p){
  if(!prompt("Name",p.name,24)||!*p.name) return false;
  if(!prompt("Phone number",p.num,20,1)||!*p.num) return false;
  sanitize(p.name,",\n"); return true;
}
void app_contacts(){
  List l; char find[20]="";
  for(;;){
    people_load(); int n=0;
    for(int i=0;i<npeople;i++){ const char* s=people[i].name; int q=str_len(find); bool ok=!q;
      for(;*s&&!ok;s++){ int k=0; while(find[k]&&(s[k]|32)==(find[k]|32)) k++; ok=!find[k]; }
      if(ok) shown_idx[n++]=i; }
    int top=page("Contacts"), W=SW();
    bool add=icon_button(W-36,52,I_PLUS,true), search=icon_button(W-80,52,I_SEARCH,*find);
    int got=list(l,top,bottom(),n,[](int i,void*)->Row{ Person& p=people[shown_idx[i]]; return {p.name,p.num,0,I_USER}; },0,*find?"No match":"No contacts yet");
    if(search){ if(*find) find[0]=0; else prompt("Search",find,20); in={}; continue; }
    if(add&&npeople<48){ Person p={"",""}; if(edit_person(p)){ people_load(); people[npeople++]=p; people_save(); } continue; }
    if(got>=0){
      int k=shown_idx[got]; Person p=people[k];
      static const char* const A[4]={"Call","Message","Edit","Delete"}; static const int IC[4]={I_PHONE,I_CHAT,I_NOTE,I_TRASH};
      int a=menu(p.name,A,4,IC);
      if(a==0) call_screen(p.num,false);
      if(a==1) conversation(p.num);
      if(a==2&&edit_person(p)){ people_load(); people[k]=p; people_save(); }
      if(a==3&&confirm("Delete contact",p.name)){ people_load(); for(int i=k;i+1<npeople;i++) people[i]=people[i+1]; npeople--; people_save(); }
      continue; }
    if(!frame()) return;
  }
}

// ---------------- web (plain HTTP, text only) ----------------
static void html_to_text(const char* h,char* o,int cap){
  int n=0; bool space=false; const char* skip=0;
  auto starts=[](const char* s,const char* p){ while(*p) if((*s++|32)!=(*p++|32)) return false; return true; };
  while(*h&&n<cap-2){
    if(*h=='<'){
      if(skip){ if(starts(h,skip)) skip=0; }
      else if(starts(h,"<script")) skip="</script"; else if(starts(h,"<style")) skip="</style";
      else if(starts(h,"<p")||starts(h,"<br")||starts(h,"<h")||starts(h,"<li")||starts(h,"<div")){ if(n&&o[n-1]!='\n') o[n++]='\n'; space=false; }
      while(*h&&*h!='>') h++; if(*h) h++; continue; }
    if(skip){ h++; continue; }
    char c=*h;
    if(c=='&'){ if(starts(h,"&amp;")){ h+=5; c='&'; } else if(starts(h,"&lt;")){ h+=4; c='<'; } else if(starts(h,"&gt;")){ h+=4; c='>'; }
      else if(starts(h,"&nbsp;")){ h+=6; c=' '; } else h++; } else h++;
    if(c==' '||c=='\n'||c=='\r'||c=='\t'){ space=true; continue; }
    if(space&&n&&o[n-1]!='\n') o[n++]=' '; space=false; o[n++]=c; }
  o[n]=0;
}
static bool fetch(const char* url,char* text,int cap){
  const char* h=url; const char* m="http://"; int i=0; while(m[i]&&url[i]==m[i]) i++; if(!m[i]) h+=i;
  char host[64]; int k=0; while(*h&&*h!='/'&&k<63) host[k++]=*h++; host[k]=0;
  char* raw=(char*)kalloc(3072); if(!raw) return false;
  Str q; q.s("AT+HTTPGET=").s(host).s(",80,").s(*h?h:"/");
  bool ok=modem(q.b,raw,3072); if(ok) html_to_text(raw,text,cap); kfree(raw); return ok;
}
static void app_web_old(){
  static char url[80], body[3072]; int scroll=0, end=0; ui_reset();
  if(!*body) str_cpy(body,"Type an address to read a page.\n\nFlyOS shows text only, over plain HTTP. Secure (https) sites will not load.",3072);
  for(;;){
    int top=page("Web"), W=SW();
    card(12,top,W-24,40); icon(I_GLOBE,34,top+20,18,th.dim);
    g_text(52,top+10,*url?url:"Search or enter address",14,*url?th.text:th.dim,FACE_UI,W-84);
    g_clip(0,top+48,W,bottom()-top-48); text_block(body,20,top+54-scroll,W-40,15,th.text,end); g_noclip();
    int max=end+scroll-bottom(); scroll-=in.scroll; if(in.key==K_DOWN) scroll+=80; if(in.key==K_UP) scroll-=80;
    if(scroll>max) scroll=max; if(scroll<0) scroll=0;
    if(hit(12,top,W-24,40)||in.enter){ if(prompt("Address",url,80)&&*url){
        str_cpy(body,"Loading...",32); scroll=0; page("Web"); g_center(SW()/2,SH()/2,"Loading...",15,th.dim); frame();
        if(!fetch(url,body,3072)) str_cpy(body,"This page could not be loaded. Check the address. Only http sites work.",3072); }
      continue; }
    if(!frame()) return;
  }
}

// ---------------- notes and the text editor ----------------
void edit_file(const char* path){
  u32 sz=0; if(fs_stat(path,&sz)==1&&sz>1999){ message("Too large to edit","This file is over 2,000 characters, so it was left unchanged."); return; }
  char* b=(char*)kalloc(2000); char* orig=(char*)kalloc(2000); if(!b||!orig){ kfree(b); kfree(orig); return; }
  int k=fs_read(path,b,1999); b[k<0?0:k]=0; str_cpy(orig,b,2000);
  const char* name=path; for(const char* s=path;*s;s++) if(*s=='/') name=s+1;
  ui_reset();
  for(;;){
    int top=page(name), W=SW(), ky=bottom()-keyboard_height(), h=ky-top-8;
    if(icon_button(W-36,52,I_FILE)){ reg(R_CLIP_SET)=(u32)b; notify("Copied","The note is on the clipboard."); }
    card(12,top,W-24,h);
    int end; text_block(b,26,-9000,W-52,15,th.text,end); int th_=end+9000, off=th_>h-20?th_-(h-20):0;
    g_clip(12,top+4,W-24,h-8); text_block(*b?b:"Start typing",26,top+10-off,W-52,15,*b?th.text:th.dim,end);
    if(millis()/500&1) g_rect(W-28,top+h-22,8,2,1,th.accent);
    g_noclip();
    keyboard(b,2000,ky,true);
    if(!frame()) break;
  }
  if(!str_eq(b,orig)&&!fs_write(path,b,str_len(b))) message("Not saved","The disk is full or the name is not allowed.");
  kfree(b); kfree(orig); ui_reset();
}
static char files[40][20]; static char sub[40][48]; static bool isdir[40]; static u32 fsize[40]; static int nfiles;
static void collect(const char* n,u32 sz,bool dir,void*){ if(nfiles<40){ str_cpy(files[nfiles],n,20); fsize[nfiles]=sz; isdir[nfiles++]=dir; } }
void app_notes(){
  List l;
  for(;;){
    nfiles=0; fs_list("/sd/notes",collect,0);
    for(int i=0;i<nfiles;i++){ Str p; p.s("/sd/notes/").s(files[i]); int k=fs_read(p.b,sub[i],47); sub[i][k<0?0:k]=0;
      for(char* c=sub[i];*c;c++) if(*c=='\n'){ *c=0; break; } }
    int top=page("Notes"), W=SW(); bool add=icon_button(W-36,52,I_PLUS,true);
    int got=list(l,top,bottom(),nfiles,[](int i,void*)->Row{ return {*sub[i]?sub[i]:"Empty note",files[i],0,I_NOTE}; },0,"No notes yet. Tap + to start one.");
    bool del=in.key==K_DELETE&&l.sel>=0&&l.sel<nfiles;
    if(add){ for(int i=1;i<100;i++){ Str p; p.s("/sd/notes/note").d(i).s(".txt"); if(!fs_stat(p.b)){ edit_file(p.b); break; } } in={}; continue; }
    if(got>=0||del){ int i=del?l.sel:got; Str p; p.s("/sd/notes/").s(files[i]);
      static const char* const A[2]={"Open","Delete"}; static const int IC[2]={I_NOTE,I_TRASH};
      int a=del?1:menu(files[i],A,2,IC);
      if(a==0) edit_file(p.b); if(a==1&&confirm("Delete note","This cannot be undone.")) fs_remove(p.b);
      continue; }
    if(!frame()) return;
  }
}

// ---------------- files ----------------
static bool copy_file(const char* from,const char* to){
  u32 sz=0; if(fs_stat(from,&sz)!=1||str_eq(from,to)||sz>200000) return false;
  char* t=(char*)kalloc(sz+1); if(!t) return false; int k=fs_read(from,t,sz); bool ok=k>=0&&fs_write(to,t,k); kfree(t); return ok;
}
static void app_files_old(){
  char cwd[64]="/sd"; if(fs_stat(cwd)!=2) str_cpy(cwd,"/",64);
  static char clip[64]; List l;
  for(;;){
    nfiles=0; fs_list(cwd,collect,0);
    for(int i=0;i<nfiles;i++){ Str s; if(isdir[i]) s.s("Folder"); else s.d(fsize[i]).s(" bytes"); str_cpy(sub[i],s.b,48); }
    int top=page("Files"), W=SW(); bool add=icon_button(W-36,52,I_PLUS,true);
    bool up=button(16,top,44,34,"",false,I_LEFT); g_text(72,top+7,cwd,14,th.dim,FACE_MONO,W-88);
    bool paste=*clip&&button(16,bottom()-52,W-32,44,"Paste here",true,I_CHECK);
    int got=list(l,top+42,bottom()-(*clip?58:0),nfiles,[](int i,void*)->Row{ return {files[i],sub[i],0,isdir[i]?I_FOLDER:I_FILE}; },0,"This folder is empty");
    if(up&&!str_eq(cwd,"/")){ char t[64]; fs_abspath(cwd,"..",t); str_cpy(cwd,t,64); l=List(); in={}; continue; }
    if(paste){ const char* base=clip; for(const char* s=clip;*s;s++) if(*s=='/') base=s+1; char to[64]; fs_abspath(cwd,base,to);
      if(!copy_file(clip,to)) message("Could not paste","Pick a different folder. Card names are limited to 8.3."); clip[0]=0; in={}; continue; }
    if(add){ static const char* const A[2]={"New file","New folder"}; static const int IC[2]={I_FILE,I_FOLDER}; int a=menu("Create",A,2,IC);
      char nm[16]=""; if(a>=0&&prompt("Name",nm,13)&&*nm){ char p[64]; fs_abspath(cwd,nm,p);
        if(fs_stat(p)||!(a==1?fs_mkdir(p):fs_write(p,"",0))) message("Could not create","The name is taken or not allowed."); }
      continue; }
    if(got>=0){
      char p[64]; fs_abspath(cwd,files[got],p); char nm[20]; str_cpy(nm,files[got],20);
      if(isdir[got]){
        static const char* const A[2]={"Open","Delete"}; static const int IC[2]={I_FOLDER,I_TRASH}; int a=menu(nm,A,2,IC);
        if(a==0){ str_cpy(cwd,p,64); l=List(); }
        if(a==1&&confirm("Delete folder","Only empty folders can be deleted.")&&!fs_remove(p)) message("Not deleted","The folder still has files in it.");
      } else {
        static const char* const A[4]={"Open","Copy","Rename","Delete"}; static const int IC[4]={I_NOTE,I_FILE,I_BRUSH,I_TRASH}; int a=menu(nm,A,4,IC);
        if(a==0) edit_file(p);
        if(a==1) str_cpy(clip,p,64);
        if(a==2){ char nn[16]=""; str_cpy(nn,nm,13); if(prompt("New name",nn,13)&&*nn){ char to[64]; fs_abspath(cwd,nn,to);
            if(fs_stat(to)||!copy_file(p,to)) message("Not renamed","The name is taken or not allowed."); else fs_remove(p); } }
        if(a==3&&confirm("Delete file",nm)) fs_remove(p);
      }
      continue; }
    if(!frame()) return;
  }
}
