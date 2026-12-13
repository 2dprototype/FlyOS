#include "gfx3d.h"
namespace fgl {
struct V { i32 x,y,z; int i,u,v; };
struct S { int x,y,z,i,u,v; };
struct Mat { i32 m[3][4]; };
static u16* zbuf; static u32* fb; static Mat M, stack[8]; static int sp;
static Mode mode=SMOOTH; static Prim prim; static int cr=255,cg=255,cb=255; static const Surface* tex;
static V verts[4]; static int nv; static i32 nx,ny,nz=-65536; static int tu,tv; static bool cull=true; static u32 ntri;

bool init(){ zbuf=(u16*)kalloc(SCR_W*SCR_H*2); fb=(u32*)kalloc(SCR_W*SCR_H*4); loadIdentity(); sp=0; mode=SMOOTH; cull=true; if(zbuf&&fb) return true; shutdown(); return false; }
void shutdown(){ kfree(zbuf); kfree(fb); zbuf=0; fb=0; }
u32* pixels(){ return fb; }
void background(u32 top,u32 bot){ for(int y=0;y<SCR_H;y++){ u32 c=0xFF000000u; for(int s=0;s<24;s+=8){ int a=(top>>s)&255,b=(bot>>s)&255; c|=(u32)(a+(b-a)*y/SCR_H)<<s; } u32* p=fb+y*SCR_W; for(int x=0;x<SCR_W;x++) p[x]=c; } }
void clearDepth(){ u32* p=(u32*)zbuf; for(int i=0;i<SCR_W*SCR_H/2;i++) p[i]=0; ntri=0; }
u32 triangles(){ return ntri; }
void loadIdentity(){ for(int r=0;r<3;r++) for(int c=0;c<4;c++) M.m[r][c]=r==c?65536:0; }
void pushMatrix(){ if(sp<8) stack[sp++]=M; }
void popMatrix(){ if(sp) M=stack[--sp]; }
void translate(i32 x,i32 y,i32 z){ for(int r=0;r<3;r++) M.m[r][3]+=fmul(M.m[r][0],x)+fmul(M.m[r][1],y)+fmul(M.m[r][2],z); }
void scale(i32 s){ for(int r=0;r<3;r++) for(int c=0;c<3;c++) M.m[r][c]=fmul(M.m[r][c],s); }
static void rot(int a,int p,int q){
  i32 c=fcos(a),s=fsin(a);
  for(int r=0;r<3;r++){ i32 u=M.m[r][p],v=M.m[r][q]; M.m[r][p]=fmul(u,c)+fmul(v,s); M.m[r][q]=fmul(v,c)-fmul(u,s); }
}
void rotateX(int a){ rot(a,1,2); } void rotateY(int a){ rot(a,2,0); } void rotateZ(int a){ rot(a,0,1); }
void shadeMode(Mode m){ mode=m; } void color(int r,int g,int b){ cr=r;cg=g;cb=b; }
void bindTexture(const Surface* t){ tex=t; } void cullFace(bool c){ cull=c; }
void begin(Prim p){ prim=p; nv=0; }
void normal(i32 x,i32 y,i32 z){ nx=x;ny=y;nz=z; }
void texCoord(int u,int v){ tu=u;tv=v; }
void end(){ nv=0; }

static int clampi(int v,int lo,int hi){ return v<lo?lo:v>hi?hi:v; }
// per-pixel gradient in 24.8 using only 32-bit division
static int grad(int num,int area){ return (num/area)*256 + (num%area)*256/area; }

static void edge(const S& a,const S& b,u32 col){
  int dx=b.x-a.x,dy=b.y-a.y, n=(dx<0?-dx:dx)>(dy<0?-dy:dy)?(dx<0?-dx:dx):(dy<0?-dy:dy); if(n>2000) return;
  for(int i=0;i<=n;i++){ int x=a.x+(n?dx*i/n:0), y=a.y+(n?dy*i/n:0); if(x>=0&&x<SCR_W&&y>=0&&y<SCR_H) fb[y*SCR_W+x]=col; } }
static void raster(S a,S b,S c){
  int area=(b.x-a.x)*(c.y-a.y)-(b.y-a.y)*(c.x-a.x);
  if(!area) return;
  if(area<0){ if(cull) return; S t=b;b=c;c=t; area=-area; }
  ntri++;
  if(mode==WIREFRAME){ u32 col=0xFF000000u|(cr<<16)|(cg<<8)|cb; edge(a,b,col); edge(b,c,col); edge(c,a,col); return; }
  int x0=a.x<b.x?a.x:b.x; if(c.x<x0)x0=c.x; int x1=a.x>b.x?a.x:b.x; if(c.x>x1)x1=c.x;
  int y0=a.y<b.y?a.y:b.y; if(c.y<y0)y0=c.y; int y1=a.y>b.y?a.y:b.y; if(c.y>y1)y1=c.y;
  x0=clampi(x0,0,SCR_W); x1=clampi(x1,-1,SCR_W-1); y0=clampi(y0,0,SCR_H); y1=clampi(y1,-1,SCR_H-1);
  #define GR(f) int f##x=grad((b.f-a.f)*(c.y-a.y)-(c.f-a.f)*(b.y-a.y),area), f##y=grad((c.f-a.f)*(b.x-a.x)-(b.f-a.f)*(c.x-a.x),area);
  GR(z) GR(i) GR(u) GR(v)
  for(int y=y0;y<=y1;y++){
    int w0=(b.x-a.x)*(y-a.y)-(b.y-a.y)*(x0-a.x), w1=(c.x-b.x)*(y-b.y)-(c.y-b.y)*(x0-b.x), w2=(a.x-c.x)*(y-c.y)-(a.y-c.y)*(x0-c.x);
    int d0=-(b.y-a.y), d1=-(c.y-b.y), d2=-(a.y-c.y);
    int dx=x0-a.x, dy=y-a.y;
    int z=a.z*256+zx*dx+zy*dy, in=a.i*256+ix*dx+iy*dy, u=a.u*256+ux*dx+uy*dy, v=a.v*256+vx*dx+vy*dy;
    int off=y*SCR_W+x0; bool hit=false;
    for(int x=x0;x<=x1;x++,off++,w0+=d0,w1+=d1,w2+=d2,z+=zx,in+=ix,u+=ux,v+=vx){
      if((w0|w1|w2)<0){ if(hit) break; continue; }
      hit=true;
      int zz=clampi(z>>8,0,65535);
      if(zz<=zbuf[off]) continue;
      zbuf[off]=(u16)zz;
      int r=cr,g=cg,bl=cb;
      if(mode==TEXTURED&&tex){
        u32 t=tex->px[(clampi(v>>8,0,tex->h-1))*tex->w+clampi(u>>8,0,tex->w-1)];
        r=(t>>16)&255; g=(t>>8)&255; bl=t&255; }
      int l=clampi(in>>8,0,256);
      fb[off]=0xFF000000u|((r*l>>8)<<16)|((g*l>>8)<<8)|(bl*l>>8);
    }
  }
}
#define NEARZ 32768
static S project(const V& p){
  S s; s.x=clampi(SCR_W/2+p.x*190/p.z,-1000,1000); s.y=clampi(SCR_H/2-p.y*190/p.z,-1000,1000);
  s.z=clampi((0x7FFFFFFF/(p.z>>8))>>8,0,65535); s.i=p.i; s.u=p.u; s.v=p.v; return s;
}
static void tri(const V& a,const V& b,const V& c){
  const V* in[3]={&a,&b,&c}; V out[4]; int n=0;
  for(int k=0;k<3;k++){                       // clip against the near plane
    const V& p=*in[k]; const V& q=*in[(k+1)%3];
    if(p.z>=NEARZ) out[n++]=p;
    if((p.z>=NEARZ)!=(q.z>=NEARZ)){
      i32 t=((NEARZ-p.z)>>4)*4096/((q.z-p.z)>>8?((q.z-p.z)>>8):1)*16; // 16.16
      V r; r.x=p.x+fmul(q.x-p.x,t); r.y=p.y+fmul(q.y-p.y,t); r.z=NEARZ;
      r.i=p.i+fmul(q.i-p.i,t); r.u=p.u+fmul(q.u-p.u,t); r.v=p.v+fmul(q.v-p.v,t); out[n++]=r; } }
  if(n<3) return;
  S s0=project(out[0]);
  for(int k=1;k+1<n;k++) raster(s0,project(out[k]),project(out[k+1]));
}
void vertex(i32 x,i32 y,i32 z){
  V& v=verts[nv++];
  v.x=fmul(M.m[0][0],x)+fmul(M.m[0][1],y)+fmul(M.m[0][2],z)+M.m[0][3];
  v.y=fmul(M.m[1][0],x)+fmul(M.m[1][1],y)+fmul(M.m[1][2],z)+M.m[1][3];
  v.z=fmul(M.m[2][0],x)+fmul(M.m[2][1],y)+fmul(M.m[2][2],z)+M.m[2][3];
  // directional light from upper-left, toward the viewer
  i32 ex=fmul(M.m[0][0],nx)+fmul(M.m[0][1],ny)+fmul(M.m[0][2],nz);
  i32 ey=fmul(M.m[1][0],nx)+fmul(M.m[1][1],ny)+fmul(M.m[1][2],nz);
  i32 ez=fmul(M.m[2][0],nx)+fmul(M.m[2][1],ny)+fmul(M.m[2][2],nz);
  i32 d=fmul(ex,-27000)+fmul(ey,39000)+fmul(ez,-45000);
  if(d<0)d=0;
  v.i=clampi(60+(d*200>>16),0,256); v.u=tu; v.v=tv;
  int need=prim==TRIANGLES?3:4;
  if(nv==need){ tri(verts[0],verts[1],verts[2]); if(need==4) tri(verts[0],verts[2],verts[3]); nv=0; }
}
}
