// VFS: a RAM file system at / and a FAT16 volume (SD card) that can be mounted on a directory.
#include "kernel.h"
struct Node { bool used,dir; char path[48]; char* data; u32 len; };
static Node ram[48]; static char mnt[48];
static Node* rfind(const char* p){ for(auto& n:ram) if(n.used&&str_eq(n.path,p)) return &n; return 0; }
void fs_abspath(const char* cwd,const char* in,char* out){
  char t[128]; int n=0;
  if(*in!='/'){ for(const char* p=cwd;*p&&n<126;) t[n++]=*p++; t[n++]='/'; }
  while(*in&&n<127) t[n++]=*in++; t[n]=0;
  int o=0;
  for(char* p=t;*p;){ while(*p=='/')p++; if(!*p)break; char* e=p; while(*e&&*e!='/')e++; int l=e-p;
    if(l==2&&p[0]=='.'&&p[1]=='.'){ while(o>0&&out[--o]!='/'){} }
    else if(!(l==1&&p[0]=='.')&&o+l+1<63){ out[o++]='/'; memcpy(out+o,p,l); o+=l; }
    p=e; }
  if(!o) out[o++]='/'; out[o]=0;
}
// ---------- FAT16 ----------
static u8 sec[512]; static u32 spc,rsvd,fatsz,nfats,rootstart,rootsecs,datastart,nclus;
static void disk(u32 lba,int cmd){ reg(R_DISK_LBA)=lba; reg(R_DISK_ADDR)=(u32)sec; reg(R_DISK_CMD)=cmd; }
static u16 rd16(int o){ return sec[o]|(sec[o+1]<<8); }
static u32 rd32(int o){ return rd16(o)|((u32)rd16(o+2)<<16); }
static void wr16(int o,u32 v){ sec[o]=v; sec[o+1]=v>>8; }
static u32 fat_get(u32 c){ disk(rsvd+c/256,1); return rd16((c%256)*2); }
static void fat_set(u32 c,u32 v){ for(u32 f=0;f<nfats;f++){ disk(rsvd+f*fatsz+c/256,1); wr16((c%256)*2,v); disk(rsvd+f*fatsz+c/256,2); } }
static u32 clus_lba(u32 c){ return datastart+(c-2)*spc; }
static u32 fat_alloc(){ for(u32 c=2;c<nclus+2;c++) if(!fat_get(c)){ fat_set(c,0xFFFF);
      memset(sec,0,512); for(u32 s=0;s<spc;s++) disk(clus_lba(c)+s,2); return c; } return 0; }
static void fat_release(u32 c){ while(c>=2&&c<0xFFF8){ u32 n=fat_get(c); fat_set(c,0); c=n; } }
u32 fat_free_kb(){ Lock l; u32 n=0; if(!spc) return 0; for(u32 c=2;c<nclus+2;c++){ if(c%256==0||c==2) disk(rsvd+c/256,1); if(!rd16((c%256)*2)) n++; } return n*spc/2; }
static u32 dir_lba(u32 dir,u32 i){           // i-th sector of a directory (0 = root)
  if(!dir) return i<rootsecs?rootstart+i:0;
  u32 c=dir; while(i>=spc){ c=fat_get(c); if(c<2||c>=0xFFF8) return 0; i-=spc; } return clus_lba(c)+i;
}
static bool to83(const char* s,int len,char* o){
  memset(o,' ',11); int i=0,k=0,lim=8;
  for(;i<len;i++){ char c=s[i]; if(c=='.'){ if(lim==11||!k) return false; k=8; lim=11; continue; }
    if(k>=lim||c==' ') return false; if(c>='a'&&c<='z') c-=32; o[k++]=c; }
  return o[0]!=' ';
}
struct Ent { u32 lba; int off; u32 clus,size; bool dir; };
static bool scan(u32 dir,const char* n83,Ent& e){
  for(u32 i=0;;i++){ u32 l=dir_lba(dir,i); if(!l) return false; disk(l,1);
    for(int o=0;o<512;o+=32){ if(!sec[o]) return false; if(sec[o]==0xE5||(sec[o+11]&8)) continue;
      int k=0; while(k<11&&sec[o+k]==(u8)n83[k]) k++;
      if(k==11){ e={l,o,rd16(o+26),rd32(o+28),(sec[o+11]&16)!=0}; return true; } } }
}
// walk a path inside the volume; parent/name are filled even when the leaf is missing
static int walk(const char* p,Ent& e,u32& parent,char* name){
  u32 dir=0; e={0,0,0,0,true};
  while(*p=='/')p++; if(!*p) return 2;
  for(;;){ const char* q=p; while(*q&&*q!='/')q++;
    if(!to83(p,q-p,name)) return -1; parent=dir;
    if(!scan(dir,name,e)) return *q?-1:0;
    if(!*q) return e.dir?2:1; if(!e.dir) return -1; dir=e.clus; p=q+1; }
}
static bool new_entry(u32 dir,const char* n83,int attr,u32 clus,Ent& e){
  for(u32 i=0;;i++){ u32 l=dir_lba(dir,i);
    if(!l){ if(!dir) return false; u32 c=dir; while(fat_get(c)<0xFFF8) c=fat_get(c); u32 n=fat_alloc(); if(!n) return false; fat_set(c,n); l=clus_lba(n); }
    disk(l,1);
    for(int o=0;o<512;o+=32) if(!sec[o]||sec[o]==0xE5){ memset(sec+o,0,32); memcpy(sec+o,n83,11); sec[o+11]=attr; wr16(o+26,clus); disk(l,2); e={l,o,clus,0,attr==16}; return true; } }
}
static int fat_read(const Ent& e,char* buf,int max){
  int want=(int)e.size<max?e.size:max, got=0; u32 c=e.clus;
  while(got<want&&c>=2&&c<0xFFF8){ for(u32 s=0;s<spc&&got<want;s++){ disk(clus_lba(c)+s,1); int n=want-got>512?512:want-got; memcpy(buf+got,sec,n); got+=n; } c=fat_get(c); }
  return got;
}
static bool fat_store(Ent& e,const char* d,int len){
  u32 first=0,prev=0;
  for(int done=0;done<len;){ u32 c=fat_alloc(); if(!c){ fat_release(first); return false; }
    if(prev) fat_set(prev,c); else first=c; prev=c;
    for(u32 s=0;s<spc&&done<len;s++){ int n=len-done>512?512:len-done; memset(sec,0,512); memcpy(sec,d+done,n); disk(clus_lba(c)+s,2); done+=n; } }
  fat_release(e.clus); disk(e.lba,1); wr16(e.off+26,first); wr16(e.off+28,len); wr16(e.off+30,len>>16); disk(e.lba,2); return true;
}
bool fs_mount(const char* where){
  Lock l; Node* n=rfind(where); if(*mnt||!n||!n->dir) return false;
  disk(0,1); if(rd16(510)!=0xAA55||rd16(11)!=512||!sec[13]) return false;
  spc=sec[13]; rsvd=rd16(14); nfats=sec[16]; fatsz=rd16(22); rootstart=rsvd+nfats*fatsz; rootsecs=rd16(17)*32/512;
  datastart=rootstart+rootsecs; u32 total=rd16(19)?rd16(19):rd32(32); nclus=(total-datastart)/spc;
  str_cpy(mnt,where,48); return true;
}
bool fs_umount(){ Lock l; if(!*mnt) return false; *mnt=0; spc=0; return true; }
const char* fs_mountpoint(){ return mnt; }
static const char* on_sd(const char* p){ if(!*mnt) return 0; const char* m=mnt; while(*m&&*p==*m){p++;m++;} return (!*m&&(*p=='/'||!*p))?p:0; }
// ---------- VFS ----------
int fs_stat(const char* p,u32* size){
  Lock l; Ent e; u32 par; char nm[11];
  if(const char* s=on_sd(p)){ int r=walk(s,e,par,nm); if(size)*size=e.size; return r<0?0:r; }
  if(str_eq(p,"/")) return 2; Node* n=rfind(p); if(!n) return 0; if(size)*size=n->len; return n->dir?2:1;
}
int fs_read(const char* p,char* buf,int max){
  Lock l; Ent e; u32 par; char nm[11];
  if(const char* s=on_sd(p)) return walk(s,e,par,nm)==1?fat_read(e,buf,max):-1;
  Node* n=rfind(p); if(!n||n->dir) return -1; int k=(int)n->len<max?n->len:max; memcpy(buf,n->data,k); return k;
}
static bool parent_ok(const char* p){ char t[64]; str_cpy(t,p,64); int i=str_len(t); while(i&&t[i]!='/') i--; if(!i) return true; t[i]=0; Node* n=rfind(t); return n&&n->dir; }
static Node* create(const char* p,bool dir){
  if(!parent_ok(p)||str_len(p)>47) return 0;
  for(auto& n:ram) if(!n.used){ n={true,dir,{0},0,0}; str_cpy(n.path,p,48); return &n; } return 0;
}
bool fs_write(const char* p,const char* d,int len,bool append){
  Lock l; int oldlen=0; char* joined=0;
  if(append){ u32 sz=0; if(fs_stat(p,&sz)==1&&sz){ joined=(char*)kalloc(sz+len+1); if(!joined) return false; oldlen=fs_read(p,joined,sz); memcpy(joined+oldlen,d,len); d=joined; len+=oldlen; } }
  bool ok=false;
  if(const char* s=on_sd(p)){ Ent e; u32 par; char nm[11]; int r=walk(s,e,par,nm);
    if(r==1) ok=fat_store(e,d,len); else if(r==0&&new_entry(par,nm,32,0,e)) ok=fat_store(e,d,len); }
  else { Node* n=rfind(p); if(!n) n=create(p,false);
    if(n&&!n->dir){ char* c=(char*)kalloc(len+1); if(c){ memcpy(c,d,len); kfree(n->data); n->data=c; n->len=len; ok=true;
          ((u32*)c)[-1]=(u32)-1; } } }              // file data belongs to the kernel
  kfree(joined); return ok;
}
bool fs_mkdir(const char* p){
  Lock l; if(const char* s=on_sd(p)){ Ent e; u32 par; char nm[11]; if(walk(s,e,par,nm)!=0) return false;
    u32 c=fat_alloc(); if(!c||!new_entry(par,nm,16,c,e)) return false;
    Ent x; new_entry(c,".          ",16,c,x); new_entry(c,"..         ",16,par,x); return true; }
  return !rfind(p)&&create(p,true);
}
struct Cnt { int n; };
static void count_cb(const char*,u32,bool,void* c){ ((Cnt*)c)->n++; }
bool fs_remove(const char* p){
  Lock l; if(str_eq(p,mnt)) return false;
  Cnt c={0}; if(fs_stat(p)==2){ fs_list(p,count_cb,&c); if(c.n) return false; }
  if(const char* s=on_sd(p)){ Ent e; u32 par; char nm[11]; int r=walk(s,e,par,nm); if(r<1||!e.lba) return false;
    fat_release(e.clus); disk(e.lba,1); sec[e.off]=0xE5; disk(e.lba,2); return true; }
  Node* n=rfind(p); if(!n) return false; kfree(n->data); n->used=false; return true;
}
bool fs_list(const char* p,list_cb cb,void* ctx){
  Lock l;
  if(const char* s=on_sd(p)){ Ent e; u32 par; char nm[11]; if(walk(s,e,par,nm)!=2) return false; u32 dir=e.clus;
    for(u32 i=0;;i++){ u32 lb=dir_lba(dir,i); if(!lb) return true;
      for(int o=0;o<512;o+=32){ disk(lb,1); if(!sec[o]) return true; if(sec[o]==0xE5||sec[o]=='.'||(sec[o+11]&8)) continue;
        char name[14]; int k=0; for(int j=0;j<11;j++){ char c=sec[o+j]; if(c==' ') continue; if(j==8) name[k++]='.'; if(c>='A'&&c<='Z') c+=32; name[k++]=c; } name[k]=0;
        cb(name,rd32(o+28),(sec[o+11]&16)!=0,ctx); } } }
  if(fs_stat(p)!=2) return false;
  int pl=str_eq(p,"/")?0:str_len(p);
  for(auto& n:ram) if(n.used){ int i=0; while(i<pl&&n.path[i]==p[i]) i++; if(i!=pl||n.path[pl]!='/') continue;
    const char* r=n.path+pl+1; const char* q=r; while(*q&&*q!='/') q++; if(!*q&&*r) cb(r,n.len,n.dir,ctx); }
  return true;
}
void fs_init(){
  fs_mkdir("/sd"); fs_mkdir("/tmp"); fs_mkdir("/etc");
  fs_write("/etc/motd","bzzz... welcome to FlyOS\n",25);
  if(fs_mount("/sd")) klog("fs: FAT16 SD card mounted on /sd"); else klog("fs: no SD card");
}
