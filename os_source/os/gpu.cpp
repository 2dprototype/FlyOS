// Graphics driver for the FlyBoard GPU: palette, double buffering, hardware rect fill.
#include "gfx.h"
static u8* back; static u8* front;
u8* gpu_backbuffer(){ return back; }
bool gpu_init(){
  back=(u8*)kalloc(SCR_W*SCR_H); front=(u8*)kalloc(SCR_W*SCR_H);
  if(!back||!front) return false;
  for(int i=0;i<256;i++){
    u32 r=((i>>5)&7)*255/7, g=((i>>2)&7)*255/7, b=(i&3)*85;
    reg(G_PAL_IDX)=i; reg(G_PAL_RGB)=(r<<16)|(g<<8)|b; }
  memset(front,0,SCR_W*SCR_H); reg(G_FB)=(u32)front;
  klog("gpu: 160x128 RGB332, double buffered, blitter on");
  return true;
}
void gpu_present(){
  task_sleep(16-millis()%16); watchdog_feed();   // ~60 Hz
  u8* t=front; front=back; back=t;
  reg(G_FB)=(u32)front; reg(G_PRESENT)=1;
}
