// VFS: a RAM file system at /, a FAT16 volume (SD card, with long file names) mounted on /sd and the PC shared folder on /host.
#include "kernel.h"
bool modem(const char*,char*,int);
struct Node { bool used,dir; char path[96]; char* data; u32 len; u16 mdate,mtime; };
static Node ram[64]; static char mnt[48]; static bool host_up;
static Node* rfind(const char* p){ for(auto& n:ram) if(n.used&&str_eq(n.path,p)) return &n; return 0; }
static void now_dos(u16& d,u16& t){ u32 ymd=reg(R_DATE), s=rtc(); u32 y=ymd/10000, mo=(ymd/100)%100, da=ymd%100; if(y<1980) y=1980; if(!mo) mo=1; if(!da) da=1;
  d=(u16)(((y-1980)<<9)|(mo<<5)|da); t=(u16)(((s/3600)<<11)|(((s/60)%60)<<5)|((s%60)/2)); }
void fs_abspath_n(const char* cwd,const char* in,char* out,int cap){
  char t[320]; int n=0;
  if(*in!='/'){ for(const char* p=cwd;*p&&n<150;) t[n++]=*p++; t[n++]='/'; }
  while(*in&&n<318) t[n++]=*in++; t[n]=0;
  int o=0;
  for(char* p=t;*p;){ while(*p=='/')p++; if(!*p)break; char* e=p; while(*e&&*e!='/')e++; int l=e-p;
    if(l==2&&p[0]=='.'&&p[1]=='.'){ while(o>0&&out[--o]!='/'){} }
    else if(!(l==1&&p[0]=='.')&&o+l+1<cap-1){ out[o++]='/'; memcpy(out+o,p,l); o+=l; }
    p=e; }
  if(!o) out[o++]='/'; out[o]=0;
}
void fs_abspath(const char* cwd,const char* in,char* out){ fs_abspath_n(cwd,in,out,64); }
static bool ieq_(const char* a,const char* b){ for(;*a&&*b;a++,b++){ char x=*a,y=*b; if(x>='A'&&x<='Z') x+=32; if(y>='A'&&y<='Z') y+=32; if(x!=y) return false; } return !*a&&!*b; }

// ---------- FAT16 ----------
static u8 sec[512], fsec[512]; static u32 flba=0xFFFFFFFFu; static bool fdirty;
static u32 spc,rsvd,fatsz,nfats,rootstart,rootsecs,datastart,nclus,hint=2;
static void diskb(u32 lba,int cmd,u8* b){ reg(R_DISK_LBA)=lba; reg(R_DISK_ADDR)=(u32)b; reg(R_DISK_CMD)=cmd; }
static void disk(u32 lba,int cmd){ diskb(lba,cmd,sec); }
static u16 rd16(int o){ return sec[o]|(sec[o+1]<<8); }
static u32 rd32(int o){ return rd16(o)|((u32)rd16(o+2)<<16); }
static void wr16(int o,u32 v){ sec[o]=v; sec[o+1]=v>>8; }
static void wr32(int o,u32 v){ wr16(o,v); wr16(o+2,v>>16); }
static void fat_flush(){ if(!fdirty||flba==0xFFFFFFFFu) return; u32 idx=flba-rsvd; for(u32 f=0;f<nfats;f++) diskb(rsvd+f*fatsz+idx,2,fsec); fdirty=false; }
static void fat_load(u32 idx){ u32 l=rsvd+idx; if(flba==l) return; fat_flush(); flba=l; diskb(l,1,fsec); }
static u32 fat_get(u32 c){ fat_load(c/256); return fsec[(c%256)*2]|(fsec[(c%256)*2+1]<<8); }
static void fat_set(u32 c,u32 v){ fat_load(c/256); fsec[(c%256)*2]=v; fsec[(c%256)*2+1]=v>>8; fdirty=true; }
static u32 clus_lba(u32 c){ return datastart+(c-2)*spc; }
static u32 fat_alloc(bool zero){
  for(int pass=0;pass<2;pass++){ u32 a=pass?2:hint, b=pass?hint:nclus+2;
    for(u32 c=a;c<b;c++) if(!fat_get(c)){ fat_set(c,0xFFFF); hint=c+1; if(zero){ memset(sec,0,512); for(u32 s=0;s<spc;s++) disk(clus_lba(c)+s,2); } return c; } }
  return 0; }
static void fat_release(u32 c){ while(c>=2&&c<0xFFF8){ u32 n=fat_get(c); fat_set(c,0); if(c<hint) hint=c; c=n; } }
u32 fat_free_kb(){ Lock l; u32 n=0; if(!spc) return 0; for(u32 c=2;c<nclus+2;c++) if(!fat_get(c)) n++; fat_flush(); return n*spc/2; }
u32 fat_total_kb(){ return spc?nclus*spc/2:0; }
static u32 dir_lba(u32 dir,u32 i){           // i-th sector of a directory (0 = root)
  if(!dir) return i<rootsecs?rootstart+i:0;
  u32 c=dir; while(i>=spc){ c=fat_get(c); if(c<2||c>=0xFFF8) return 0; i-=spc; } return clus_lba(c)+i;
}
struct Ent { u32 lba; int off; u32 clus,size; bool dir; u8 attr; u16 mdate,mtime; u32 fl[21]; u8 fo[21]; int nl; };
struct Dit { u32 dir,si; int o; bool done; u16 ln[272]; int lnmax; u8 chk; u32 fl[21]; u8 fo[21]; int nl; };
static u8 lfn_chk(const u8* n){ u8 s=0; for(int i=0;i<11;i++) s=(u8)(((s&1)<<7)+(s>>1)+n[i]); return s; }
static void put_utf8(char*& o,u32 c){ if(c<0x80) *o++=c; else if(c<0x800){ *o++=0xC0|(c>>6); *o++=0x80|(c&63); } else if(c<0x10000){ *o++=0xE0|(c>>12); *o++=0x80|((c>>6)&63); *o++=0x80|(c&63); } else { *o++=0xF0|(c>>18); *o++=0x80|((c>>12)&63); *o++=0x80|((c>>6)&63); *o++=0x80|(c&63); } }
static bool dnext(Dit& it,Ent& e,char* name){
  static const u8 offs[13]={1,3,5,7,9,14,16,18,20,22,24,28,30};
  for(;;){ u32 l=dir_lba(it.dir,it.si); if(!l){ it.done=true; return false; } disk(l,1);
    for(;it.o<512;it.o+=32){ u8* p=sec+it.o;
      if(!p[0]){ it.done=true; return false; }
      if(p[0]==0xE5){ it.nl=0; continue; }
      if(p[11]==0x0F){ u8 ord=p[0]; if(ord&0x40){ it.nl=0; it.chk=p[13]; it.lnmax=0; } int idx=(ord&0x1F)-1; if(idx<0||idx>=20){ it.nl=0; continue; }
        for(int k=0;k<13;k++) it.ln[idx*13+k]=p[offs[k]]|(p[offs[k]+1]<<8); if(ord&0x40) it.lnmax=idx*13+13;
        if(it.nl<21){ it.fl[it.nl]=l; it.fo[it.nl]=it.o/32; it.nl++; } continue; }
      if(p[11]&8){ it.nl=0; continue; }
      if(p[0]=='.'){ it.nl=0; continue; }
      bool useL=it.nl>0&&it.lnmax>0&&lfn_chk(p)==it.chk;
      if(useL){ char* o=name; for(int i=0;i<it.lnmax&&o<name+250;i++){ u32 c=it.ln[i]; if(!c||c==0xFFFF) break; if(c>=0xD800&&c<0xDC00&&i+1<it.lnmax){ u32 d=it.ln[i+1]; c=0x10000+((c-0xD800)<<10)+(d-0xDC00); i++; } put_utf8(o,c); } *o=0; }
      else { int k=0; for(int j=0;j<11;j++){ char c=p[j]; if(c==' ') continue; if(j==8) name[k++]='.'; if(c>='A'&&c<='Z') c+=32; name[k++]=c; } name[k]=0; }
      e.lba=l; e.off=it.o; e.clus=rd16(it.o+26); e.size=rd32(it.o+28); e.attr=p[11]; e.dir=(p[11]&16)!=0; e.mtime=rd16(it.o+22); e.mdate=rd16(it.o+24);
      e.nl=useL?it.nl:0; for(int i=0;i<e.nl;i++){ e.fl[i]=it.fl[i]; e.fo[i]=it.fo[i]; }
      it.nl=0; it.o+=32; return true; }
    it.si++; it.o=0; }
}
static bool lookup(u32 dir,const char* want,Ent& e){ Dit it; it.dir=dir; it.si=0; it.o=0; it.done=false; it.nl=0; it.lnmax=0; char nm[256]; while(dnext(it,e,nm)) if(ieq_(nm,want)) return true; return false; }
// walk a path inside the volume; parent/name are filled even when the leaf is missing
static int walk(const char* p,Ent& e,u32& parent,char* name){
  u32 dir=0; memset(&e,0,sizeof e); e.dir=true; while(*p=='/')p++; if(!*p){ parent=0; return 2; }
  for(;;){ const char* q=p; while(*q&&*q!='/')q++; int L=q-p; if(L>250) return -1; memcpy(name,p,L); name[L]=0; parent=dir;
    if(!lookup(dir,name,e)) return *q?-1:0;
    if(!*q) return e.dir?2:1; if(!e.dir) return -1; dir=e.clus; p=q+1; }
}
static bool valid_name(const char* n){ int L=str_len(n); if(L<1||L>250) return false; for(int i=0;i<L;i++){ u8 c=n[i]; if(c<32||strchr_("\\/:*?\"<>|",c)) return false; } return n[L-1]!='.'&&n[L-1]!=' '&&n[0]!=' '; }
static bool short_taken(u32 dir,const u8* a11){ Dit it; it.dir=dir; it.si=0; it.o=0; it.done=false; it.nl=0; it.lnmax=0; Ent e; char nm[256];
  for(;;){ u32 l=dir_lba(it.dir,it.si); if(!l) return false; disk(l,1); for(;it.o<512;it.o+=32){ u8* p=sec+it.o; if(!p[0]) return false; if(p[0]==0xE5||p[11]==0x0F) continue; int k=0; while(k<11&&p[k]==a11[k]) k++; if(k==11) return true; } it.si++; it.o=0; } (void)e; (void)nm; }
// build the 8.3 alias; returns true when the name needs long-name entries
static bool make_alias(u32 dir,const char* name,u8* a,u8& ntflags){
  int L=str_len(name), dot=-1; for(int i=L-1;i>0;i--) if(name[i]=='.'){ dot=i; break; }
  int bl=dot<0?L:dot, el=dot<0?0:L-dot-1; bool simple=bl>=1&&bl<=8&&el<=3; bool lowB=false,upB=false,lowE=false,upE=false;
  static const char OKC[]="!#$%&'()-@^_`{}~";
  for(int i=0;i<L&&simple;i++){ if(i==dot) continue; u8 c=name[i]; bool inb=dot<0||i<dot; if(c>='a'&&c<='z'){ if(inb) lowB=true; else lowE=true; } else if(c>='A'&&c<='Z'){ if(inb) upB=true; else upE=true; } else if(!(c>='0'&&c<='9')&&!strchr_(OKC,c)) simple=false; }
  if(simple&&!(lowB&&upB)&&!(lowE&&upE)){ memset(a,' ',11); for(int i=0;i<bl;i++){ char c=name[i]; if(c>='a'&&c<='z') c-=32; a[i]=c; } for(int i=0;i<el;i++){ char c=name[dot+1+i]; if(c>='a'&&c<='z') c-=32; a[8+i]=c; } ntflags=(lowB?8:0)|(lowE?16:0); if(!short_taken(dir,a)) return false; }
  // alias with a numeric tail
  char base[8]; int bn=0; for(int i=0;i<bl&&bn<6;i++){ char c=name[i]; if(c==' '||c=='.') continue; if(c>='a'&&c<='z') c-=32; else if(!(c>='A'&&c<='Z')&&!(c>='0'&&c<='9')&&!strchr_(OKC,(u8)c)) c='_'; base[bn++]=c; } if(!bn) base[bn++]='_';
  char ext[3]; int en=0; for(int i=0;i<el&&en<3;i++){ char c=name[dot+1+i]; if(c>='a'&&c<='z') c-=32; else if(!(c>='A'&&c<='Z')&&!(c>='0'&&c<='9')&&!strchr_(OKC,(u8)c)) c='_'; ext[en++]=c; }
  ntflags=0; for(u32 n=1;n<100000;n++){ char t[8]; int tn=0; u32 v=n; char d[8]; int dn=0; while(v){ d[dn++]='0'+v%10; v/=10; } t[tn++]='~'; while(dn) t[tn++]=d[--dn];
    int keep=8-tn; if(keep>bn) keep=bn; memset(a,' ',11); for(int i=0;i<keep;i++) a[i]=base[i]; for(int i=0;i<tn;i++) a[keep+i]=t[i]; for(int i=0;i<en;i++) a[8+i]=ext[i]; if(!short_taken(dir,a)) return true; }
  return true; }
static bool new_entry(u32 dir,const char* name,int attr,u32 clus,Ent& e){
  if(!valid_name(name)) return false;
  u8 a[11]; u8 nt=0; bool lfn=make_alias(dir,name,a,nt);
  u16 ws[260]; int wl=0; if(lfn){ const u8* s=(const u8*)name; while(*s&&wl<255){ u32 c=*s++; if(c>=0xF0){ c=((c&7)<<18)|((s[0]&63)<<12)|((s[1]&63)<<6)|(s[2]&63); s+=3; } else if(c>=0xE0){ c=((c&15)<<12)|((s[0]&63)<<6)|(s[1]&63); s+=2; } else if(c>=0xC0){ c=((c&31)<<6)|(s[0]&63); s++; }
      if(c>=0x10000){ c-=0x10000; ws[wl++]=0xD800+(c>>10); ws[wl++]=0xDC00+(c&0x3FF); } else ws[wl++]=c; } }
  int nlfn=lfn?(wl+12)/13:0, need=nlfn+1; u32 pl[24]; u8 po[24]; int got=0; u32 prevc=0;
  for(u32 i=0;got<need;i++){ u32 l=dir_lba(dir,i);
    if(!l){ if(!dir) return false; u32 c=dir; while(fat_get(c)<0xFFF8) c=fat_get(c); u32 n=fat_alloc(true); if(!n) return false; fat_set(c,n); l=clus_lba(n); (void)prevc; }
    disk(l,1); bool endseen=false;
    for(int o=0;o<512&&got<need;o+=32){ u8 f=sec[o]; if(f==0||f==0xE5||endseen){ if(f==0) endseen=true; pl[got]=l; po[got]=o/32; got++; } else got=0; } 
    if(endseen&&got<need){ /* the rest of the directory is free: keep counting into following sectors */ } }
  u16 md,mt; now_dos(md,mt);
  for(int k=0;k<need;k++){ disk(pl[k],1); int o=po[k]*32; memset(sec+o,0,32);
    if(k<nlfn){ int ord=nlfn-k; static const u8 offs[13]={1,3,5,7,9,14,16,18,20,22,24,28,30}; int base=(ord-1)*13; sec[o]=ord|(k==0?0x40:0); sec[o+11]=0x0F; sec[o+13]=lfn_chk(a);
      for(int j=0;j<13;j++){ int idx=base+j; u16 ch=idx<wl?ws[idx]:idx==wl?0:0xFFFF; sec[o+offs[j]]=ch; sec[o+offs[j]+1]=ch>>8; } }
    else { memcpy(sec+o,a,11); sec[o+11]=attr; sec[o+12]=nt; wr16(o+14,mt); wr16(o+16,md); wr16(o+18,md); wr16(o+22,mt); wr16(o+24,md); wr16(o+26,clus); }
    disk(pl[k],2); }
  e.lba=pl[need-1]; e.off=po[need-1]*32; e.clus=clus; e.size=0; e.dir=attr==16; e.attr=attr; e.mdate=md; e.mtime=mt; e.nl=nlfn; for(int i=0;i<nlfn;i++){ e.fl[i]=pl[i]; e.fo[i]=po[i]; }
  return true; }
static void kill_entry(const Ent& e){ for(int i=0;i<e.nl;i++){ disk(e.fl[i],1); sec[e.fo[i]*32]=0xE5; disk(e.fl[i],2); } disk(e.lba,1); sec[e.off]=0xE5; disk(e.lba,2); }
static int fat_read(const Ent& e,char* buf,int max){
  int want=(int)e.size<max?e.size:max, got=0; u32 c=e.clus;
  while(got<want&&c>=2&&c<0xFFF8){ for(u32 s=0;s<spc&&got<want;s++){ int n=want-got>512?512:want-got; if(n==512) diskb(clus_lba(c)+s,1,(u8*)buf+got); else { disk(clus_lba(c)+s,1); memcpy(buf+got,sec,n); } got+=n; } c=fat_get(c); }
  return got;
}
static bool fat_store(Ent& e,const char* d,int len){
  u32 first=0,prev=0;
  for(int done=0;done<len;){ u32 c=fat_alloc(false); if(!c){ fat_release(first); return false; }
    if(prev) fat_set(prev,c); else first=c; prev=c;
    for(u32 s=0;s<spc&&done<len;s++){ int n=len-done>512?512:len-done; memset(sec,0,512); memcpy(sec,d+done,n); disk(clus_lba(c)+s,2); done+=n; } }
  fat_release(e.clus); u16 md,mt; now_dos(md,mt); disk(e.lba,1); wr16(e.off+26,first); wr32(e.off+28,len); wr16(e.off+22,mt); wr16(e.off+24,md); wr16(e.off+18,md); disk(e.lba,2); fat_flush(); return true;
}
bool fs_mount(const char* where){
  Lock l; Node* n=rfind(where); if(*mnt||!n||!n->dir) return false;
  disk(0,1); if(rd16(510)!=0xAA55||rd16(11)!=512||!sec[13]) return false;
  spc=sec[13]; rsvd=rd16(14); nfats=sec[16]; fatsz=rd16(22); rootstart=rsvd+nfats*fatsz; rootsecs=rd16(17)*32/512;
  datastart=rootstart+rootsecs; u32 total=rd16(19)?rd16(19):rd32(32); nclus=(total-datastart)/spc; flba=0xFFFFFFFFu; fdirty=false; hint=2;
  str_cpy(mnt,where,48); return true;
}
bool fs_umount(){ Lock l; if(!*mnt) return false; fat_flush(); *mnt=0; spc=0; return true; }
const char* fs_mountpoint(){ return mnt; }
static const char* on_sd(const char* p){ if(!*mnt) return 0; const char* m=mnt; while(*m&&*p==*m){p++;m++;} return (!*m&&(*p=='/'||!*p))?p:0; }
// ---------- PC shared folder ----------
static const char* on_host(const char* p){ if(!host_up) return 0; if(p[0]=='/'&&p[1]=='h'&&p[2]=='o'&&p[3]=='s'&&p[4]=='t'&&(p[5]=='/'||!p[5])) return p[5]?p+6:p+5; return 0; }
static char* hreply(const char* cmd,int cap,bool& ok){ char* r=(char*)kalloc(cap); if(!r){ ok=false; return 0; } ok=modem(cmd,r,cap); return r; }
static bool hcmd(const char* pre,const char* rel){ char c[420]; int n=0; for(const char* s=pre;*s&&n<40;) c[n++]=*s++; for(const char* s=rel;*s&&n<415;) c[n++]=*s++; c[n]=0; return modem(c,0,0); }
static int host_stat(const char* rel,u32* size){ char c[420]="AT+HSTAT="; int n=9; for(const char* s=rel;*s&&n<415;) c[n++]=*s++; c[n]=0; char r[96]; if(!modem(c,r,96)||r[0]!='+') return 0; const char* q=r; while(*q&&*q!=':') q++; if(!*q) return 0; q++; int ty=*q-'0'; while(*q&&*q!='|') q++; u32 sz=0; if(*q){ q++; while(*q>='0'&&*q<='9') sz=sz*10+*q++-'0'; } if(size) *size=sz; return ty; }
static int host_read(const char* rel,char* buf,int max,u32 off=0){
  char c[460]; int n=0; const char* pre="AT+HGET="; for(const char* s=pre;*s;) c[n++]=*s++; for(const char* s=rel;*s&&n<400;) c[n++]=*s++; if(off||max){ c[n++]=','; char t[12]; int tn=0; u32 v=off; do{ t[tn++]='0'+v%10; v/=10; }while(v); while(tn) c[n++]=t[--tn]; c[n++]=','; tn=0; v=max; do{ t[tn++]='0'+v%10; v/=10; }while(v); while(tn) c[n++]=t[--tn]; } c[n]=0;
  if(!modem(c,0,0)) return -1; for(u32 i=0;i<4000000;i++){ u32 st=reg(R_NET_STATE); if(st==2) break; if(st==3||st==0) return -1; }
  if(reg(R_NET_STATE)!=2) return -1; int sz=(int)reg(R_NET_SIZE); if(sz>max) sz=max; reg(R_NET_DST)=(u32)buf; reg(R_NET_OFF)=0; reg(R_NET_GO)=(u32)sz; return sz; }
static bool host_list(const char* rel,void (*cb)(const char*,u32,bool,u16,u16,u8,void*),void* ctx){
  char c[420]="AT+HLS="; int n=7; for(const char* s=rel;*s&&n<415;) c[n++]=*s++; c[n]=0; bool ok; char* r=hreply(c,24000,ok); if(!r) return false; if(!ok||r[0]=='E'){ kfree(r); return false; }
  for(char* s=r;*s;){ char* e=s; while(*e&&*e!='\n') e++; char z=*e; *e=0; if((s[0]=='d'||s[0]=='f')&&s[1]=='|'){ bool d=s[0]=='d'; char* nm=s+2; char* b=nm; while(*b&&*b!='|') b++; if(*b){ *b=0; u32 sz=0; char* q=b+1; while(*q>='0'&&*q<='9') sz=sz*10+*q++-'0'; u32 mt=0; if(*q=='|'){ q++; while(*q>='0'&&*q<='9') mt=mt*10+*q++-'0'; }
        u16 md=0,mtm=0; if(mt>0){ u32 days=mt/86400, secs=mt%86400; u32 z2=days+719468; u32 era=z2/146097, doe=z2-era*146097, yoe=(doe-doe/1460+doe/36524-doe/146096)/365, y=yoe+era*400, doy=doe-(365*yoe+yoe/4-yoe/100), mp=(5*doy+2)/153, dd=doy-(153*mp+2)/5+1, mm=mp<10?mp+3:mp-9; if(mm<=2) y++; if(y<1980) y=1980; md=(u16)(((y-1980)<<9)|(mm<<5)|dd); mtm=(u16)(((secs/3600)<<11)|(((secs/60)%60)<<5)|((secs%60)/2)); }
        cb(nm,sz,d,md,mtm,0,ctx); } } if(!z) break; s=e+1; }
  kfree(r); return true; }
// ---------- VFS ----------
int fs_stat(const char* p,u32* size){
  Lock l; Ent e; u32 par; char nm[256];
  if(const char* s=on_sd(p)){ int r=walk(s,e,par,nm); if(size)*size=e.size; return r<0?0:r; }
  if(const char* h=on_host(p)) return host_stat(h,size);
  if(str_eq(p,"/")) return 2; if(str_eq(p,"/host")) return host_up?2:0; Node* n=rfind(p); if(!n) return 0; if(size)*size=n->len; return n->dir?2:1;
}
int fs_read(const char* p,char* buf,int max){
  Lock l; Ent e; u32 par; char nm[256];
  if(const char* s=on_sd(p)) return walk(s,e,par,nm)==1?fat_read(e,buf,max):-1;
  if(const char* h=on_host(p)) return host_stat(h,0)==1?host_read(h,buf,max):-1;
  Node* n=rfind(p); if(!n||n->dir) return -1; int k=(int)n->len<max?n->len:max; memcpy(buf,n->data,k); return k;
}
int fs_read_at(const char* p,u32 off,char* buf,int len){          // partial read (tags, previews)
  Lock l; Ent e; u32 par; char nm[256];
  if(const char* h=on_host(p)) return host_stat(h,0)==1?host_read(h,buf,len,off):-1;
  if(const char* s=on_sd(p)){ if(walk(s,e,par,nm)!=1||off>=e.size) return off>=e.size?0:-1; int want=(int)(e.size-off<(u32)len?e.size-off:len), got=0; u32 c=e.clus, skip=off/(spc*512);
    while(skip&&c>=2&&c<0xFFF8){ c=fat_get(c); skip--; } u32 so=off%(spc*512);
    while(got<want&&c>=2&&c<0xFFF8){ for(u32 s2=so/512;s2<spc&&got<want;s2++){ disk(clus_lba(c)+s2,1); int st=(s2==so/512)?so%512:0; int n=512-st; if(n>want-got) n=want-got; memcpy(buf+got,sec+st,n); got+=n; } so=0; c=fat_get(c); } return got; }
  Node* n=rfind(p); if(!n||n->dir||off>=n->len) return n&&!n->dir?0:-1; int k=(int)(n->len-off<(u32)len?n->len-off:len); memcpy(buf,n->data+off,k); return k;
}
static bool parent_ok(const char* p){ char t[96]; str_cpy(t,p,96); int i=str_len(t); while(i&&t[i]!='/') i--; if(!i) return true; t[i]=0; Node* n=rfind(t); return n&&n->dir; }
static Node* create(const char* p,bool dir){
  if(!parent_ok(p)||str_len(p)>94) return 0;
  for(auto& n:ram) if(!n.used){ n={true,dir,{0},0,0,0,0}; str_cpy(n.path,p,96); now_dos(n.mdate,n.mtime); return &n; } return 0;
}
bool fs_write(const char* p,const char* d,int len,bool append){
  Lock l; int oldlen=0; char* joined=0;
  if(append){ u32 sz=0; if(fs_stat(p,&sz)==1&&sz){ joined=(char*)kalloc(sz+len+1); if(!joined) return false; oldlen=fs_read(p,joined,sz); if(oldlen<0) oldlen=0; memcpy(joined+oldlen,d,len); d=joined; len+=oldlen; } }
  bool ok=false;
  if(const char* s=on_sd(p)){ Ent e; u32 par; char nm[256]; int r=walk(s,e,par,nm);
    if(r==1) ok=fat_store(e,d,len); else if(r==0&&new_entry(par,nm,32,0,e)) ok=fat_store(e,d,len); fat_flush(); }
  else if(const char* h=on_host(p)){ if(*h){ char c[460]; int n=0; Str hd; hd.d((int)(u32)d).c(',').d(len).s(",0,"); for(const char* s=" AT+HPUT=";*s;) { if(*s!=' ') c[n++]=*s; s++; } for(const char* s=hd.b;*s;) c[n++]=*s++; for(const char* s=h;*s&&n<455;) c[n++]=*s++; c[n]=0; ok=modem(c,0,0); } }
  else { Node* n=rfind(p); if(!n) n=create(p,false);
    if(n&&!n->dir){ char* c=(char*)kalloc(len+1); if(c){ memcpy(c,d,len); kfree(n->data); n->data=c; n->len=len; now_dos(n->mdate,n->mtime); ok=true;
          ((u32*)c)[-1]=(u32)-1; } } }              // file data belongs to the kernel
  kfree(joined); return ok;
}
bool fs_mkdir(const char* p){
  Lock l; if(const char* s=on_sd(p)){ Ent e; u32 par; char nm[256]; if(walk(s,e,par,nm)!=0) return false;
    u32 c=fat_alloc(true); if(!c) return false; if(!new_entry(par,nm,16,c,e)){ fat_release(c); fat_flush(); return false; }
    u16 md,mt; now_dos(md,mt); disk(clus_lba(c),1); memset(sec,0,512); memcpy(sec,".          ",11); sec[11]=16; wr16(26,c); wr16(22,mt); wr16(24,md); memcpy(sec+32,"..         ",11); sec[43]=16; wr16(32+26,par); wr16(32+22,mt); wr16(32+24,md); disk(clus_lba(c),2); fat_flush(); return true; }
  if(const char* h=on_host(p)) return *h&&hcmd("AT+HMKDIR=",h);
  return !rfind(p)&&create(p,true);
}
struct Cnt { int n; };
static void count_cb(const char*,u32,bool,void* c){ ((Cnt*)c)->n++; }
bool fs_list(const char* p,list_cb cb,void* ctx);
bool fs_remove(const char* p){
  Lock l; if(str_eq(p,mnt)||str_eq(p,"/host")) return false;
  Cnt c={0}; if(fs_stat(p)==2){ fs_list(p,count_cb,&c); if(c.n) return false; }
  if(const char* s=on_sd(p)){ Ent e; u32 par; char nm[256]; int r=walk(s,e,par,nm); if(r<1||!e.lba) return false;
    fat_release(e.clus); kill_entry(e); fat_flush(); return true; }
  if(const char* h=on_host(p)) return *h&&hcmd("AT+HDEL=",h);
  Node* n=rfind(p); if(!n) return false; kfree(n->data); n->used=false; return true;
}
bool fs_rename(const char* from,const char* to){
  Lock l; if(str_eq(from,to)) return true;
  const char *a=on_sd(from), *b=on_sd(to); const char *ha=on_host(from), *hb=on_host(to);
  if(a&&b){ Ent e,e2; u32 p1,p2; char n1[256],n2[256]; if(walk(a,e,p1,n1)<1||!e.lba) return false; int r2=walk(b,e2,p2,n2);
    bool same=r2>0&&e2.lba==e.lba&&e2.off==e.off; if(r2!=0&&!same) return false;
    int ln=str_len(from); if(e.dir&&str_len(to)>ln&&to[ln]=='/'&&!on_sd(to)==0){ bool pre=true; for(int i=0;i<ln;i++) if(to[i]!=from[i]) pre=false; if(pre) return false; }
    Ent keep=e; if(same){ kill_entry(e); } Ent ne; if(!new_entry(p2,n2,keep.attr,keep.clus,ne)){ if(same) { } return false; }
    disk(ne.lba,1); wr32(ne.off+28,keep.size); wr16(ne.off+22,keep.mtime); wr16(ne.off+24,keep.mdate); disk(ne.lba,2);
    if(!same) kill_entry(keep);
    if(keep.dir&&p1!=p2&&keep.clus>=2){ disk(clus_lba(keep.clus),1); wr16(32+26,p2); disk(clus_lba(keep.clus),2); }
    fat_flush(); return true; }
  if(ha&&hb&&*ha&&*hb){ char c[460]="AT+HREN="; int n=8; for(const char* s=ha;*s&&n<225;) c[n++]=*s++; c[n++]='|'; for(const char* s=hb;*s&&n<455;) c[n++]=*s++; c[n]=0; return modem(c,0,0); }
  if(!a&&!b&&!ha&&!hb){ Node* n=rfind(from); if(!n||rfind(to)||!parent_ok(to)||str_len(to)>94) return false;
    if(n->dir){ int pl=str_len(from); for(auto& m:ram) if(m.used&&m.path[pl]=='/'){ bool pre=true; for(int i=0;i<pl;i++) if(m.path[i]!=from[i]) pre=false; if(pre){ char t[96]; str_cpy(t,to,96); int tl=str_len(t); str_cpy(t+tl,m.path+pl,96-tl); str_cpy(m.path,t,96); } } }
    str_cpy(n->path,to,96); return true; }
  return false;                                                 // across file systems: the caller copies then deletes
}
// extended listing
bool fs_list_ex(const char* p,list_ex_cb cb,void* ctx){
  Lock l;
  if(const char* s=on_sd(p)){ Ent e; u32 par; char nm[256]; if(walk(s,e,par,nm)!=2) return false; Dit it; it.dir=e.clus; it.si=0; it.o=0; it.done=false; it.nl=0; it.lnmax=0;
    while(dnext(it,e,nm)){ FsInfo fi={nm,e.size,e.dir,e.attr,e.mdate,e.mtime}; cb(&fi,ctx); } return true; }
  if(const char* h=on_host(p)){ struct HC{ list_ex_cb cb; void* ctx; } hc={cb,ctx};
    return host_list(h,[](const char* nm,u32 sz,bool d,u16 md,u16 mt,u8 at,void* c){ HC* x=(HC*)c; FsInfo fi={nm,sz,d,at,md,mt}; x->cb(&fi,x->ctx); },&hc); }
  if(fs_stat(p)!=2) return false;
  int pl=str_eq(p,"/")?0:str_len(p);
  for(auto& n:ram) if(n.used){ int i=0; while(i<pl&&n.path[i]==p[i]) i++; if(i!=pl||n.path[pl]!='/') continue;
    const char* r=n.path+pl+1; const char* q=r; while(*q&&*q!='/') q++; if(!*q&&*r){ FsInfo fi={r,n.len,n.dir,0,n.mdate,n.mtime}; cb(&fi,ctx); } }
  if(host_up&&str_eq(p,"/")){ FsInfo fi={"host",0,true,0,0,0}; cb(&fi,ctx); }
  return true;
}
bool fs_info(const char* p,FsInfo* out){
  Lock l; char nm[256]; Ent e; u32 par;
  if(const char* s=on_sd(p)){ int r=walk(s,e,par,nm); if(r<1) return false; *out={"",e.size,r==2,e.attr,e.mdate,e.mtime}; return true; }
  u32 sz=0; int t=fs_stat(p,&sz); if(!t) return false; u16 md=0,mt=0; if(Node* n=rfind(p)){ md=n->mdate; mt=n->mtime; } *out={"",sz,t==2,0,md,mt}; return true; }
bool fs_list(const char* p,list_cb cb,void* ctx){
  struct C { list_cb cb; void* ctx; } c={cb,ctx};
  return fs_list_ex(p,[](const FsInfo* f,void* x){ C* k=(C*)x; k->cb(f->name,f->size,f->dir,k->ctx); },&c);
}
bool fs_host_up(){ return host_up; }
void fs_init(){
  fs_mkdir("/sd"); fs_mkdir("/tmp"); fs_mkdir("/etc");
  fs_write("/etc/motd","bzzz... welcome to FlyOS\n",25);
  if(fs_mount("/sd")) klog("fs: FAT16 SD card mounted on /sd"); else klog("fs: no SD card");
  char r[160]; if(modem("AT+HINFO",r,160)&&r[0]=='+'&&r[7]=='1'){ host_up=true; klog("fs: PC shared folder available on /host"); }
}
