#pragma once
#include "../../src/hw.h"
typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32; typedef int32_t i32; typedef int64_t i64;
typedef unsigned int usize;
inline volatile u32& reg(u32 off){ return *(volatile u32*)(MMIO+off); }
inline u32 irq_off(){ u32 f; asm volatile("pushf; pop %0; cli":"=r"(f)::"memory"); return f; }
inline void irq_restore(u32 f){ asm volatile("push %0; popf"::"r"(f):"memory","cc"); }
struct Lock { u32 f; Lock(){f=irq_off();} ~Lock(){irq_restore(f);} };

extern "C" void* memset(void*,int,usize);
extern "C" void* memcpy(void*,const void*,usize);
void* kalloc(usize); void kfree(void*);
usize heap_free(); usize heap_total(); usize kernel_bytes();

int str_len(const char*); bool str_eq(const char*,const char*); void str_cpy(char*,const char*,int cap);
int str_int(const char*);
struct Str { char b[96]; int n=0; Str(){b[0]=0;}
  Str& c(char ch){ if(n<95){ b[n++]=ch; b[n]=0; } return *this; }
  Str& s(const char* p){ while(*p) c(*p++); return *this; }
  Str& d(i32 v,int width=1){ char t[12]; int i=0; u32 u=v<0?0u-(u32)v:(u32)v; do{t[i++]='0'+u%10;u/=10;}while(u); while(i<width&&i<11)t[i++]='0';
    if(v<0)c('-'); while(i) c(t[--i]); return *this; } };

inline u32 millis(){ return reg(R_TIMER_MS); }
inline const char* kstrstr(const char* h,const char* n){ for(;*h;h++){ const char* a=h; const char* b=n; while(*a&&*b&&*a==*b){ a++; b++; } if(!*b) return h; } return 0; }
inline u32 rtc(){ return reg(R_RTC); }           // seconds since midnight
void klog(const char*); u32 rnd();
inline u32 u64_mul(u32 a,u32 b){ return a*b; }
inline const char* strchr_(const char* s,u8 c){ for(;*s;s++) if((u8)*s==c) return s; return 0; }

// ---- tasks (preemptive) ----
typedef void (*task_fn)(void*);
int  task_spawn(const char* name,task_fn fn,void* arg,usize stack=16384);   // pid or -1
void task_yield(); void task_sleep(u32 ms);
bool task_kill(int pid); bool task_alive(int pid); int task_pid();
bool task_crashed();                             // did the last dead task fault?
#define MAX_TASKS 12
struct TaskInfo { int pid; const char* name; u32 ticks; bool sleeping; };
int  task_list(TaskInfo*,int max);
void watchdog_watch(int pid); void watchdog_feed();

// ---- virtual file system ----
typedef void (*list_cb)(const char* name,u32 size,bool dir,void* ctx);
void fs_init(); void fs_abspath(const char* cwd,const char* in,char* out);   // out: 64 bytes
int  fs_stat(const char* path,u32* size=0);       // 0 missing, 1 file, 2 directory
int  fs_read(const char* path,char* buf,int max); // bytes read, -1 on error
bool fs_write(const char* path,const char* data,int len,bool append=false);
bool fs_remove(const char* path); bool fs_mkdir(const char* path);
bool fs_list(const char* path,list_cb,void* ctx);
struct FsInfo { const char* name; u32 size; bool dir; u8 attr; u16 mdate,mtime; };   // mdate/mtime: FAT format; attr bit1 = hidden
typedef void (*list_ex_cb)(const FsInfo*,void* ctx);
bool fs_list_ex(const char* path,list_ex_cb,void* ctx); bool fs_info(const char* path,FsInfo* out);
bool fs_rename(const char* from,const char* to);                  // same volume only
int  fs_read_at(const char* path,u32 off,char* buf,int len);      // partial read
void fs_abspath_n(const char* cwd,const char* in,char* out,int cap); u32 fat_total_kb(); bool fs_host_up();
bool fs_mount(const char* where); bool fs_umount(); const char* fs_mountpoint(); u32 fat_free_kb();
void apps_main();
