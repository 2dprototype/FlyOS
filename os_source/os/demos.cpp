// 3D Studio: four FlyGL scenes rendered into an off-screen buffer.
#include "gfx3d.h"
#include "ui.h"
// ---------- 3D demos ----------
static void box(){
  static const signed char F[6][4][3]={
    {{-1,1,-1},{1,1,-1},{1,-1,-1},{-1,-1,-1}},{{1,1,1},{-1,1,1},{-1,-1,1},{1,-1,1}},
    {{1,1,-1},{1,1,1},{1,-1,1},{1,-1,-1}},{{-1,1,1},{-1,1,-1},{-1,-1,-1},{-1,-1,1}},
    {{-1,1,1},{1,1,1},{1,1,-1},{-1,1,-1}},{{-1,-1,-1},{1,-1,-1},{1,-1,1},{-1,-1,1}}};
  static const signed char N[6][3]={{0,0,-1},{0,0,1},{1,0,0},{-1,0,0},{0,1,0},{0,-1,0}};
  static const u8 uv[4][2]={{0,0},{31,0},{31,31},{0,31}};
  fgl::begin(fgl::QUADS);
  for(int f=0;f<6;f++){ fgl::normal(N[f][0]*65536,N[f][1]*65536,N[f][2]*65536);
    for(int k=0;k<4;k++){ fgl::texCoord(uv[k][0],uv[k][1]); fgl::vertex(F[f][k][0]*65536,F[f][k][1]*65536,F[f][k][2]*65536); } }
  fgl::end();
}
static void torus_vertex(int i,int j){       // i: around ring, j: around tube
  int a=i*256/20, b=j*256/10; i32 ca=fcos(a),sa=fsin(a),cb=fcos(b),sb=fsin(b);
  i32 rad=FX(1.25)+fmul(FX(0.52),cb);
  fgl::normal(fmul(cb,ca),fmul(cb,sa),sb);
  fgl::vertex(fmul(rad,ca),fmul(rad,sa),fmul(FX(0.52),sb));
}
static i32 height(int x,int z){ return (fsin(x*29)+fcos(z*23)+fsin((x+z)*41)/2)*5/8; }

static void scene_cube(int a,const Surface& tex){
  fgl::background(rgb(24,18,60),rgb(70,36,110)); fgl::loadIdentity(); fgl::translate(0,0,FX(4.3)); fgl::rotateX(a/2+20); fgl::rotateY(a);
  fgl::shadeMode(fgl::TEXTURED); fgl::cullFace(true); fgl::bindTexture(&tex); box();
}
static void scene_torus(int a){
  fgl::background(rgb(6,6,16),rgb(0,70,80)); fgl::loadIdentity(); fgl::translate(0,0,FX(4.6)); fgl::rotateX(a); fgl::rotateY(a*2/3);
  fgl::shadeMode(fgl::SMOOTH); fgl::color(255,150,90); fgl::cullFace(false);
  fgl::begin(fgl::QUADS);
  for(int i=0;i<20;i++) for(int j=0;j<10;j++){ torus_vertex(i,j); torus_vertex(i+1,j); torus_vertex(i+1,j+1); torus_vertex(i,j+1); }
  fgl::end();
}
static void scene_world(i32 pos,int sway){
  fgl::background(rgb(70,110,220),rgb(30,70,60));
    fgl::loadIdentity(); fgl::translate(sway*3000,FX(-2.6),0);
    fgl::shadeMode(fgl::FLAT); fgl::cullFace(false);
    int base=pos>>16; i32 frac=pos&0xFFFF;
    fgl::begin(fgl::TRIANGLES);
    for(int z=0;z<17;z++) for(int x=-10;x<10;x++){
      int wz=z+base; i32 X=x*65536, Z=z*65536-frac+FX(1.2);
      i32 h00=height(x,wz),h10=height(x+1,wz),h01=height(x,wz+1),h11=height(x+1,wz+1);
      for(int t=0;t<2;t++){
        i32 h=t?h11:h00;
        if(h<-FX(0.5)) fgl::color(40,100,220); else if(h>FX(0.8)) fgl::color(240,240,255); else fgl::color(70,180+((x+wz)&1)*30,60);
        i32 w=-FX(0.5);
        #define P(dx,dz,hh) fgl::vertex(X+(dx)*65536,(hh)<w?w:(hh),Z+(dz)*65536)
        fgl::normal((h00-h10)/2,58000,(h00-h01)/2);
        if(!t){ P(0,0,h00); P(0,1,h01); P(1,0,h10); } else { P(1,0,h10); P(0,1,h01); P(1,1,h11); }
      } }
    fgl::end();
}
static void scene_wire(int a){
  static const signed char P[6][3]={{1,0,0},{-1,0,0},{0,1,0},{0,-1,0},{0,0,1},{0,0,-1}};
  static const u8 T[8][3]={{0,2,4},{2,1,4},{1,3,4},{3,0,4},{2,0,5},{1,2,5},{3,1,5},{0,3,5}};
  fgl::background(rgb(8,7,18),rgb(20,14,44)); fgl::shadeMode(fgl::WIREFRAME); fgl::cullFace(false);
    for(int k=0;k<3;k++){
      fgl::loadIdentity(); fgl::translate(0,0,FX(4.5));
      if(k==0){ fgl::rotateY(a); fgl::rotateX(a/2); fgl::scale(FX(1.7)); fgl::color(0,255,120); }
      else if(k==1){ fgl::rotateX(a*2); fgl::rotateZ(a); fgl::scale(FX(1.0)); fgl::color(0,200,255); }
      else { fgl::rotateZ(-a*3); fgl::rotateY(-a*2); fgl::scale(FX(0.45)); fgl::color(255,60,200); }
      fgl::begin(fgl::TRIANGLES);
      for(int t=0;t<8;t++) for(int v=0;v<3;v++){ const signed char* p=P[T[t][v]]; fgl::vertex(p[0]*65536,p[1]*65536,p[2]*65536); }
      fgl::end(); }
}
void app_studio(){
  if(!fgl::init()){ message("Low memory","Close another app and try again."); return; }
  Surface tex={32,32,(u32*)kalloc(4096)}; if(!tex.px){ fgl::shutdown(); return; }
  for(int y=0;y<32;y++) for(int x=0;x<32;x++){ bool edge=x<2||y<2||x>29||y>29, chk=((x>>3)^(y>>3))&1;
    tex.px[y*32+x]= edge?rgb(255,210,90): chk?rgb(255,90,104):rgb(124,92,255); }
  int which=0,a=20; i32 pos=0; u32 last=millis(); ui_reset();
  do{
    int top=page("3D Studio"), W=SW(); static const char* const T[4]={"Cube","Torus","Terrain","Wire"};
    which=chips(top,T,4,which);
    fgl::clearDepth();
    if(which==0) scene_cube(a,tex); if(which==1) scene_torus(a); if(which==2) scene_world(pos,0); if(which==3) scene_wire(a);
    int w=W-24, h=w*SCR_H/SCR_W, maxh=bottom()-top-80; if(h>maxh){ h=maxh; w=h*SCR_W/SCR_H; }
    g_blit(fgl::pixels(),SCR_W,SCR_H,(W-w)/2,top+46,w,h);
    u32 now=millis(), dt=now-last; last=now; Str s; s.d(dt?1000/dt:0).s(" fps, ").d(fgl::triangles()).s(" triangles");
    g_center(W/2,top+52+h,s.b,13,th.dim,FACE_MONO);
    a+=3; pos+=16000; if(in.down) a+=4;
  }while(frame());
  kfree(tex.px); fgl::shutdown();
}
