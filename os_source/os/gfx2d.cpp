#include "gfx.h"
#include "font.h"
static int cx0=0,cy0=0,cx1=SCR_W,cy1=SCR_H;
void g_clip(int x,int y,int w,int h){ cx0=x<0?0:x; cy0=y<0?0:y; cx1=x+w>SCR_W?SCR_W:x+w; cy1=y+h>SCR_H?SCR_H:y+h; }
void g_noclip(){ cx0=cy0=0; cx1=SCR_W; cy1=SCR_H; }
static inline int iabs(int v){ return v<0?-v:v; }
void g_pixel(int x,int y,u8 c){ if(x>=cx0&&x<cx1&&y>=cy0&&y<cy1) gpu_backbuffer()[y*SCR_W+x]=c; }
void g_fill(int x,int y,int w,int h,u8 c){          // uses the hardware blitter
  int x1=x+w,y1=y+h; if(x<cx0)x=cx0; if(y<cy0)y=cy0; if(x1>cx1)x1=cx1; if(y1>cy1)y1=cy1;
  if(x1<=x||y1<=y) return;
  reg(G_DST)=(u32)gpu_backbuffer(); reg(G_X)=x; reg(G_Y)=y; reg(G_W)=x1-x; reg(G_H)=y1-y; reg(G_COLOR)=c; reg(G_FILL)=1;
}
void g_clear(u8 c){ g_fill(0,0,SCR_W,SCR_H,c); }
void g_hline(int x,int y,int w,u8 c){ g_fill(x,y,w,1,c); }
void g_rect(int x,int y,int w,int h,u8 c){ g_fill(x,y,w,1,c); g_fill(x,y+h-1,w,1,c); g_fill(x,y,1,h,c); g_fill(x+w-1,y,1,h,c); }
void g_line(int x0,int y0,int x1,int y1,u8 c){
  int dx=iabs(x1-x0),dy=-iabs(y1-y0),sx=x0<x1?1:-1,sy=y0<y1?1:-1,e=dx+dy;
  for(;;){ g_pixel(x0,y0,c); if(x0==x1&&y0==y1) break; int e2=2*e; if(e2>=dy){e+=dy;x0+=sx;} if(e2<=dx){e+=dx;y0+=sy;} }
}
void g_ellipse_fill(int x,int y,int rx,int ry,u8 c){
  if(rx<1||ry<1) return;
  for(int dy=-ry;dy<=ry;dy++){ int w=rx; while(w>0 && w*w*ry*ry+dy*dy*rx*rx > rx*rx*ry*ry) w--; g_hline(x-w,y+dy,2*w+1,c); }
}
void g_disc(int x,int y,int r,u8 c){ g_ellipse_fill(x,y,r,r,c); }
void g_circle(int x,int y,int r,u8 c){
  int px=r,py=0,e=1-r;
  while(px>=py){
    g_pixel(x+px,y+py,c); g_pixel(x-px,y+py,c); g_pixel(x+px,y-py,c); g_pixel(x-px,y-py,c);
    g_pixel(x+py,y+px,c); g_pixel(x-py,y+px,c); g_pixel(x+py,y-px,c); g_pixel(x-py,y-px,c);
    py++; if(e<0) e+=2*py+1; else { px--; e+=2*(py-px)+1; } }
}
void g_round_fill(int x,int y,int w,int h,int r,u8 c){
  g_fill(x+r,y,w-2*r,h,c); g_fill(x,y+r,w,h-2*r,c);
  g_disc(x+r,y+r,r,c); g_disc(x+w-r-1,y+r,r,c); g_disc(x+r,y+h-r-1,r,c); g_disc(x+w-r-1,y+h-r-1,r,c);
}
void g_polygon(const Pt* p,int n,u8 c){       // scanline fill, any simple polygon (<=16 verts)
  int lo=p[0].y,hi=p[0].y; for(int i=1;i<n;i++){ if(p[i].y<lo)lo=p[i].y; if(p[i].y>hi)hi=p[i].y; }
  if(lo<cy0)lo=cy0; if(hi>=cy1)hi=cy1-1;
  for(int y=lo;y<=hi;y++){
    int xs[16],k=0;
    for(int i=0,j=n-1;i<n;j=i++) if((p[i].y<=y&&p[j].y>y)||(p[j].y<=y&&p[i].y>y))
      if(k<16) xs[k++]=p[i].x+(y-p[i].y)*(p[j].x-p[i].x)/(p[j].y-p[i].y);
    for(int i=1;i<k;i++) for(int j=i;j&&xs[j]<xs[j-1];j--){ int t=xs[j]; xs[j]=xs[j-1]; xs[j-1]=t; }
    for(int i=0;i+1<k;i+=2) g_hline(xs[i],y,xs[i+1]-xs[i]+1,c); }
}
void g_triangle(Pt a,Pt b,Pt c,u8 col){ Pt p[3]={a,b,c}; g_polygon(p,3,col); }
void g_bezier(Pt a,Pt b,Pt c,Pt d,u8 col){
  int px=a.x,py=a.y;
  for(int i=1;i<=24;i++){ int t=i,u=24-i, k0=u*u*u,k1=3*u*u*t,k2=3*u*t*t,k3=t*t*t;
    int x=(a.x*k0+b.x*k1+c.x*k2+d.x*k3)/13824, y=(a.y*k0+b.y*k1+c.y*k2+d.y*k3)/13824;
    g_line(px,py,x,y,col); px=x; py=y; }
}
void g_gradient(int x,int y,int w,int h,int r0,int g0,int b0,int r1,int g1,int b1){
  static const u8 bayer[16]={0,8,2,10,12,4,14,6,3,11,1,9,15,7,13,5};
  for(int j=0;j<h;j++){
    int d=h>1?h-1:1, r=r0+(r1-r0)*j/d, g=g0+(g1-g0)*j/d, b=b0+(b1-b0)*j/d;
    for(int i=0;i<w;i++){ int t=bayer[((j&3)<<2)|(i&3)];
      int R=r+t*2,G=g+t*2,B=b+t*4; g_pixel(x+i,y+j,RGB(R>255?255:R,G>255?255:G,B>255?255:B)); } }
}
void g_blit(const Surface& s,int x,int y,int sc,int key){
  for(int j=0;j<s.h;j++) for(int i=0;i<s.w;i++){ int c=s.px[j*s.w+i]; if(c!=key) g_fill(x+i*sc,y+j*sc,sc,sc,c); }
}
void g_blit_rot(const Surface& s,int cx,int cy,int ang,int zoom,int key){
  int r=((s.w>s.h?s.w:s.h)*zoom>>8); if(zoom<1) return;
  i32 cs=fcos(ang)*256/zoom, sn=fsin(ang)*256/zoom;
  for(int y=-r;y<=r;y++) for(int x=-r;x<=r;x++){
    int u=(int)(((i64)x*cs+(i64)y*sn)>>16)+s.w/2, v=(int)(((i64)y*cs-(i64)x*sn)>>16)+s.h/2;
    if(u>=0&&v>=0&&u<s.w&&v<s.h){ int c=s.px[v*s.w+u]; if(c!=key) g_pixel(cx+x,cy+y,c); } }
}
void g_bitmap(const u16* rows,int n,int x,int y,int sc,u8 c){
  for(int j=0;j<n;j++) for(int i=0;i<16;i++) if(rows[j]&(0x8000>>i)) g_fill(x+i*sc,y+j*sc,sc,sc,c);
}
void g_text(int x,int y,const char* s,u8 c,int sc){
  for(;*s;s++,x+=6*sc){ int ch=(u8)*s; if(ch<32||ch>126) ch='?';
    const u8* g=font5x7[ch-32];
    for(int i=0;i<5;i++) for(int j=0;j<7;j++) if(g[i]&(1<<j)){ if(sc==1) g_pixel(x+i,y+j,c); else g_fill(x+i*sc,y+j*sc,sc,sc,c); } }
}
void g_text_center(int y,const char* s,u8 c,int sc){ g_text((SCR_W-str_len(s)*6*sc+sc)/2,y,s,c,sc); }
i32 fsin(int a){           // parabolic sine approximation with correction term
  a&=255; int sign=1; if(a>=128){a-=128;sign=-1;}
  i32 y=(a*(128-a))<<4;                       // 0..65536
  y+=fmul(14746,fmul(y,y)-y);
  return sign*y;
}
