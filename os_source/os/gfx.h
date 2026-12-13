// Drawing API over FlyGPU. All coordinates are dp, so layouts are identical at every DPI.
#pragma once
#include "kernel.h"
typedef u32 Col;
inline Col rgb(int r,int g,int b,int a=255){ return ((u32)a<<24)|(r<<16)|(g<<8)|b; }
inline Col fade(Col c,int a){ return (c&0xFFFFFF)|((u32)a<<24); }
inline int SW(){ return (int)reg(R_SCR_W); }
inline int SH(){ return (int)reg(R_SCR_H); }
inline void gpu(int cmd,u32 a=0,u32 b=0,u32 c=0,u32 d=0,u32 e=0,u32 f=0,u32 g=0,u32 h=0){
  Lock l; u32 v[8]={a,b,c,d,e,f,g,h}; for(int i=0;i<8;i++) reg(G_ARG+i*4)=v[i]; reg(G_CMD)=cmd; }
inline void g_rect(int x,int y,int w,int h,int r,Col c){ gpu(GC_RECT,x,y,w,h,r,c); }
inline void g_grad(int x,int y,int w,int h,int r,Col a,Col b,int horiz=0){ gpu(GC_GRAD,x,y,w,h,r,a,b,horiz); }
inline void g_line16(int x0,int y0,int x1,int y1,int w,Col c){ gpu(GC_LINE,x0,y0,x1,y1,w,c); }
inline void g_line(int x0,int y0,int x1,int y1,Col c,int w16=24){ g_line16(x0*16,y0*16,x1*16,y1*16,w16,c); }
inline void g_disc(int x,int y,int r,Col c){ gpu(GC_RING,x,y,r,0,c); }
inline void g_ring(int x,int y,int r,int w,Col c){ gpu(GC_RING,x,y,r,w,c); }
inline void g_arc(int x,int y,int r,int w,Col c,int start,int sweep){ gpu(GC_ARC,x,y,r,w,c,start,sweep); }
inline void g_hex(int x,int y,int r,Col a,Col b){ gpu(GC_HEX,x,y,r,a,b); }
inline void g_text(int x,int y,const char* s,int size,Col c,int face=FACE_UI,int maxw=0){ gpu(GC_TEXT,x,y,size,c,face,(u32)s,maxw); }
inline int g_measure(const char* s,int size,int face=FACE_UI){ Lock l; gpu(GC_MEASURE,size,face,(u32)s); return (int)reg(G_RESULT); }
inline void g_center(int cx,int y,const char* s,int size,Col c,int face=FACE_UI,int maxw=0){
  int w=g_measure(s,size,face); if(maxw&&w>maxw) w=maxw; g_text(cx-w/2,y,s,size,c,face,maxw); }
inline void g_blur(int x,int y,int w,int h,int r){ gpu(GC_BLUR,x,y,w,h,r); }
inline void g_clip(int x,int y,int w,int h){ gpu(GC_CLIP,x,y,w,h); }
inline void g_noclip(){ gpu(GC_NOCLIP); }
inline void g_wall(int style,Col base,Col accent,Col accent2){ gpu(GC_WALL,style,base,accent,accent2); }
inline void g_blit(const u32* src,int sw,int sh,int x,int y,int w,int h){ gpu(GC_BLIT,(u32)src,sw,sh,x,y,w,h); }
inline void g_blita(const u32* src,int sw,int sh,int x,int y,int w,int h){ gpu(GC_BLIT,(u32)src,sw,sh,x,y,w,h,1); }
inline void g_layer(int dy,int alpha){ gpu(GC_LAYER,dy,alpha); }
// fixed point trig: angle 0..255 = full turn, result 16.16
inline i32 fmul(i32 a,i32 b){ return (i32)(((i64)a*b)>>16); }
inline i32 fsin(int a){ a&=255; int sign=1; if(a>=128){a-=128;sign=-1;} i32 y=(a*(128-a))<<4; y+=fmul(14746,fmul(y,y)-y); return sign*y; }
inline i32 fcos(int a){ return fsin(a+64); }
