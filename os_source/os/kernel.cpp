#include "kernel.h"
extern "C" char __bss_end[], __guard_end[];
extern "C" void irq_timer(); extern "C" void irq_yield(); extern "C" void irq_fault(); extern "C" void irq_sys();

extern "C" void* memset(void* d,int c,usize n){ void* r=d; asm volatile("rep stosb":"+D"(d),"+c"(n):"a"(c):"memory"); return r; }
extern "C" void* memcpy(void* d,const void* s,usize n){ void* r=d; asm volatile("rep movsb":"+D"(d),"+S"(s),"+c"(n)::"memory"); return r; }
int str_len(const char* s){ int n=0; while(s[n]) n++; return n; }
bool str_eq(const char* a,const char* b){ while(*a&&*a==*b){a++;b++;} return *a==*b; }
void str_cpy(char* d,const char* s,int cap){ int i=0; while(s[i]&&i<cap-1){d[i]=s[i];i++;} d[i]=0; }
int str_int(const char* s){ int v=0,g=1; if(*s=='-'){g=-1;s++;} while(*s>='0'&&*s<='9') v=v*10+*s++-'0'; return v*g; }
void klog(const char* s){ Lock l; while(*s) reg(R_UART_TX)=(u8)*s++; reg(R_UART_TX)='\n'; }
u32 rnd(){ static u32 s=0x1234ABCD; s^=s<<13; s^=s>>17; s^=s<<5; return s; }

struct Task { bool used; int pid; char name[16]; u32 sp; u8* stack; task_fn fn; void* arg; u32 wake, ticks; };
static Task tasks[MAX_TASKS]; static int cur=0, nextpid=1, watched=0; static u32 fed; static bool crashed;

// ---- heap: first fit, coalescing; every block remembers its owner task ----
struct Block { usize size; Block* next; int owner; };    // owner 0 = free
static Block* head; static usize htotal;
static void heap_init(){
  u32 start=((u32)__bss_end+15)&~15u;
  head=(Block*)start; head->size=APP_ADDR-start-sizeof(Block); head->next=0; head->owner=0; htotal=APP_ADDR-start;
}
void* kalloc(usize n){
  Lock l; n=(n+7)&~7u;
  for(Block* b=head;b;b=b->next) if(!b->owner&&b->size>=n){
    if(b->size>n+sizeof(Block)+16){
      Block* r=(Block*)((u8*)(b+1)+n); r->size=b->size-n-sizeof(Block); r->next=b->next; r->owner=0; b->size=n; b->next=r; }
    b->owner=tasks[cur].pid?tasks[cur].pid:-1; return b+1; }
  return 0;
}
static void merge(){ for(Block* b=head;b&&b->next;) if(!b->owner&&!b->next->owner){ b->size+=sizeof(Block)+b->next->size; b->next=b->next->next; } else b=b->next; }
void kfree(void* p){ if(!p) return; Lock l; ((Block*)p-1)->owner=0; merge(); }
usize heap_free(){ Lock l; usize n=0; for(Block* b=head;b;b=b->next) if(!b->owner) n+=b->size; return n; }
usize heap_total(){ return htotal; }
usize kernel_bytes(){ return (u32)__bss_end-LOAD_ADDR; }

// ---- scheduler ----
static void reap(int i){                  // free everything a finished task owned
  int pid=tasks[i].pid; tasks[i].used=false;
  for(Block* b=head;b;b=b->next) if(b->owner==pid) b->owner=0;
  merge(); if(tasks[i].stack){ ((Block*)tasks[i].stack-1)->owner=0; merge(); }
}
static u32 schedule(u32 sp){
  tasks[cur].sp=sp; u32 now=millis();
  for(int k=1;k<=MAX_TASKS;k++){ int i=(cur+k)%MAX_TASKS;       // slot 1 is idle: last resort
    if(i!=1&&tasks[i].used&&(i32)(now-tasks[i].wake)>=0){ cur=i; return tasks[i].sp; } }
  cur=1; return tasks[1].sp;
}
// take a task off the run queue first, switch away, then free what it owned
static u32 destroy(int i,u32 sp){
  tasks[i].used=false; u32 next=i==cur?schedule(sp):sp; reap(i); return next;
}
extern "C" u32 on_timer(u32 sp){
  tasks[cur].ticks++;
  if(watched&&millis()-fed>3000){ for(int i=2;i<MAX_TASKS;i++) if(tasks[i].used&&tasks[i].pid==watched){
      klog("watchdog: killed hung app"); crashed=true; watched=0;
      return i==cur?destroy(i,sp):schedule(destroy(i,sp)); } }
  return schedule(sp);
}
extern "C" u32 on_yield(u32 sp){
  if(!tasks[cur].used){ int dead=cur; u32 r=schedule(sp); reap(dead); return r; }
  return schedule(sp);
}
extern "C" u32 on_fault(u32 sp){
  Str s; s.s("fault: killed task ").s(tasks[cur].name); klog(s.b);
  if(cur<2){ klog("kernel panic"); reg(R_POWER)=1; }
  crashed=true; return destroy(cur,sp);
}
extern "C" u32 on_syscall(u32 sp){        // frame: edi esi ebp esp ebx edx ecx eax
  u32* f=(u32*)sp;
  if(f[7]==1) klog((const char*)f[4]);
  else if(f[7]==2) f[7]=millis();
  return sp;
}
static void task_entry(){ Task& t=tasks[cur]; t.fn(t.arg); irq_off(); tasks[cur].used=false; task_yield(); for(;;){} }
static void setup(int i,const char* name,task_fn fn,void* arg,usize stack){
  Task& t=tasks[i]; t.stack=(u8*)kalloc(stack); ((Block*)t.stack-1)->owner=-1;
  u32* sp=(u32*)(t.stack+stack);
  *--sp=0x202; *--sp=0; *--sp=(u32)task_entry; for(int k=0;k<8;k++) *--sp=0;
  t.sp=(u32)sp; t.fn=fn; t.arg=arg; t.wake=0; t.ticks=0; t.pid=nextpid++; str_cpy(t.name,name,16); t.used=true;
}
int task_spawn(const char* name,task_fn fn,void* arg,usize stack){
  Lock l;
  for(int i=2;i<MAX_TASKS;i++) if(!tasks[i].used){ if(heap_free()<stack+64) return -1; setup(i,name,fn,arg,stack); return tasks[i].pid; }
  return -1;
}
void task_yield(){ asm volatile("int $0x81":::"memory"); }
void task_sleep(u32 ms){ tasks[cur].wake=millis()+ms; task_yield(); }
bool task_alive(int pid){ Lock l; for(auto& t:tasks) if(t.used&&t.pid==pid) return true; return false; }
int task_pid(){ return tasks[cur].pid; }
bool task_crashed(){ bool c=crashed; crashed=false; return c; }
bool task_kill(int pid){ Lock l; for(int i=2;i<MAX_TASKS;i++) if(tasks[i].used&&tasks[i].pid==pid&&i!=cur){ reap(i); return true; } return false; }
int task_list(TaskInfo* o,int max){ Lock l; int n=0; u32 now=millis(); for(auto& t:tasks) if(t.used&&n<max) o[n++]={t.pid,t.name,t.ticks,(i32)(now-t.wake)<0}; return n; }
void watchdog_watch(int pid){ watched=pid; fed=millis(); }
void watchdog_feed(){ if(tasks[cur].pid==watched) fed=millis(); }

static void idle(void*){ for(;;) asm volatile("sti; hlt"); }
static void ui_task(void*){ apps_main(); reg(R_POWER)=1; }

extern "C" void kmain(){
  heap_init(); tasks[0]={true,0,"boot",0,0,0,0,0,0};
  klog("FlyOS 3.0 booting...");
  reg(R_GUARD)=(u32)__guard_end;          // code + constants become read-only
  setup(1,"idle",idle,0,1024); setup(2,"ui",ui_task,0,65536);
  fs_init();
  reg(R_VEC_TIMER)=(u32)irq_timer; reg(R_VEC_YIELD)=(u32)irq_yield; reg(R_VEC_FAULT)=(u32)irq_fault; reg(R_VEC_SYS)=(u32)irq_sys;
  klog("kernel ready: preemptive scheduler, 10 ms tick");
  tasks[0].used=false; task_yield();
}
