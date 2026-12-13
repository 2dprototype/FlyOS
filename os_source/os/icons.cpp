// Line icons on a 24x24 grid, drawn as anti-aliased strokes so they are sharp at any size.
// Ops: L n x y..  (polyline) | C cx cy r (circle) | D cx cy r (dot) | A cx cy r start/2 sweep/2 (arc) | 0 end
#include "ui.h"
enum { L=1,C,D,A };
static const unsigned char ICONS[I_COUNT][64]={
 /*phone*/  {L,11, 5,4,9,4,11,9,8,11,10,14,13,16,15,13,20,15,20,19,18,20,14,20, L,4,14,20,9,17,5,12,4,7, L,2,4,7,5,4},
 /*chat*/   {L,8, 4,5,20,5,20,16,11,16,6,20,6,16,4,16,4,5, D,9,11,1, D,12,11,1, D,15,11,1},
 /*user*/   {C,12,8,4, L,6, 4,20,5,16,9,14,15,14,19,16,20,20},
 /*globe*/  {C,12,12,9, L,2,3,12,21,12, L,7,12,3,9,7,8,12,9,17,12,21,15,17,16,12, L,3,16,12,15,7,12,3},
 /*folder*/ {L,7, 3,6,9,6,11,9,21,9,21,19,3,19,3,6},
 /*note*/   {L,8, 6,3,14,3,19,8,19,21,5,21,5,4,6,3,6,3, L,3,14,3,14,8,19,8, L,2,8,13,16,13, L,2,8,17,13,17},
 /*term*/   {L,3, 5,7,10,12,5,17, L,2,13,17,19,17},
 /*calc*/   {L,5,5,3,19,3,19,21,5,21,5,3, L,2,8,7,16,7, D,9,12,1, D,12,12,1, D,15,12,1, D,9,17,1, D,12,17,1, D,15,17,1},
 /*clock*/  {C,12,12,9, L,3,12,7,12,12,16,14},
 /*cal*/    {L,5,4,5,20,5,20,20,4,20,4,5, L,2,4,10,20,10, L,2,8,3,8,7, L,2,16,3,16,7, D,12,15,2},
 /*brush*/  {L,6,4,20,5,15,16,4,20,8,9,19,4,20, L,2,14,6,18,10, L,2,5,15,9,19},
 /*game*/   {L,11,7,7,17,7,20,9,22,17,19,18,15,14,9,14,5,18,2,17,4,9,7,7, L,2,8,9,8,12, L,2,6,10,10,10, D,16,10,1},
 /*cube*/   {L,7,12,3,20,7,20,17,12,21,4,17,4,7,12,3, L,3,4,7,12,11,20,7, L,2,12,11,12,21},
 /*pulse*/  {L,7,3,12,7,12,10,5,14,19,17,12,21,12,21,12},
 /*gear*/   {L,2,4,7,20,7, L,2,4,17,20,17, D,15,7,3, D,9,17,3},
 /*back*/   {L,3,15,5,8,12,15,19},
 /*home*/   {L,7,12,3,20,8,20,16,12,21,4,16,4,8,12,3},
 /*recents*/{L,5,9,9,20,9,20,20,9,20,9,9, L,4,5,15,4,15,4,4,15,4},
 /*bell*/   {L,7,4,17,6,15,6,10,8,6,12,5,16,6,18,10, L,3,18,10,18,15,20,17, L,2,20,17,4,17, L,2,10,20,14,20},
 /*bulb*/   {L,5,9,15,6,11,6,7,9,4,12,3, L,5,12,3,15,4,18,7,18,11,15,15, L,5,15,15,15,18,9,18,9,15,9,15, L,2,10,21,14,21},
 /*moon*/   {L,9,20,14,16,15,12,13,9,9,9,4,5,7,3,12,6,18,11,21, L,3,11,21,17,19,20,14},
 /*lock*/   {L,5,5,11,19,11,19,21,5,21,5,11, L,6,8,11,8,6,10,4,14,4,16,6,16,11, D,12,16,2},
 /*search*/ {C,10,10,6, L,2,15,15,20,20},
 /*plus*/   {L,2,12,5,12,19, L,2,5,12,19,12},
 /*trash*/  {L,2,4,7,20,7, L,4,6,7,7,21,17,21,18,7, L,4,9,7,9,3,15,3,15,7},
 /*check*/  {L,3,4,13,9,18,20,6},
 /*close*/  {L,2,6,6,18,18, L,2,18,6,6,18},
 /*right*/  {L,3,9,5,16,12,9,19},
 /*left*/   {L,3,15,5,8,12,15,19},
 /*bksp*/   {L,6,8,5,21,5,21,19,8,19,2,12,8,5, L,2,11,9,17,15, L,2,17,9,11,15},
 /*send*/   {L,5,3,11,21,3,14,21,11,13,3,11, L,2,11,13,21,3},
 /*power*/  {A,12,13,8,20,140, L,2,12,3,12,11},
 /*file*/   {L,8,6,3,14,3,19,8,19,21,5,21,5,4,6,3,6,3, L,3,14,3,14,8,19,8},
};
static void icon_stroke(int id,int cx,int cy,int size,Col col){
  if(id<0||id>=I_COUNT) return;
  const unsigned char* p=ICONS[id]; int ox=cx*16-size*8, oy=cy*16-size*8, w=size*16/13;
  auto X=[&](int v){ return ox+v*size*2/3; }; auto Y=[&](int v){ return oy+v*size*2/3; };
  while(*p){
    int op=*p++;
    if(op==L){ int n=*p++; for(int i=0;i+1<n;i++) g_line16(X(p[i*2]),Y(p[i*2+1]),X(p[i*2+2]),Y(p[i*2+3]),w,col); p+=n*2; }
    else if(op==D){ g_line16(X(p[0]),Y(p[1]),X(p[0]),Y(p[1]),p[2]*size*4/3,col); p+=3; }
    else { int x=p[0],y=p[1],r=p[2],s=0,sw=360; if(op==A){ s=p[3]*2; sw=p[4]*2; }
      // circles are polylines too, so they share the stroke weight and sub-dp precision
      int a0=s*256/360, steps=20; i32 rr=r*size*2/3;
      for(int i=0;i<steps;i++){ int a=a0+sw*256/360*i/steps, b=a0+sw*256/360*(i+1)/steps;
        g_line16(X(x)+fmul(fsin(a),rr),Y(y)-fmul(fcos(a),rr),X(x)+fmul(fsin(b),rr),Y(y)-fmul(fcos(b),rr),w,col); }
      p+=op==A?5:3; }
  }
}

// ---------------------------------------------------------------------------------------------
// Icon engine. fly_icons is a blob built by tools/mkicons.py from icons-main/*.svg (2078 icons).
// Lookup: FNV-1a name hash -> binary search. The GPU rasterises each icon once per size into a cached
// coverage mask (GC_PATH), so drawing an icon costs one MMIO command and a masked blit.
extern "C" const unsigned char fly_icons[];
static u32 fnv(const char* s){ u32 h=2166136261u; while(*s) h=(h^(u8)*s++)*16777619u; return h; }
static u32 rd32(const u8* p){ return p[0]|(p[1]<<8)|(p[2]<<16)|((u32)p[3]<<24); }
int icon_count(){ return (int)rd32(fly_icons+4); }
static const u8* find_raw(const char* name){
  const u8* idx=fly_icons+8; int lo=0, hi=icon_count()-1; u32 h=fnv(name);
  while(lo<=hi){ int m=(lo+hi)/2; u32 v=rd32(idx+m*8); if(v==h) return fly_icons+rd32(idx+m*8+4); if(v<h) lo=m+1; else hi=m-1; }
  return 0; }
const u8* icon_find(const char* name){                 // names are string literals: cache by pointer
  struct E { const char* n; const u8* r; }; static E c[128]; E& e=c[((u32)name>>2)&127];
  if(e.n==name&&e.r) return e.r; const u8* r=find_raw(name); if(r){ e.n=name; e.r=r; } return r; }
void icon_n(const char* name,int cx,int cy,int size,Col col){
  const u8* r=icon_find(name); if(r) gpu(GC_PATH,(u32)r,cx*16,cy*16,size*16,col); }
static const char* const N_LINE[I_COUNT]={"telephone","chat-dots","person","globe2","folder2","journal-text","terminal","calculator","clock","calendar3",
  "brush","controller","box","activity","gear","arrow-left","house","layers","bell","lightbulb","moon","lock","search","plus-lg","trash3","check-lg","x-lg",
  "chevron-right","chevron-left","backspace","send","power","file-earmark"};
static const char* const N_FILL[I_COUNT]={"telephone-fill","chat-dots-fill","person-fill","globe2","folder-fill","journal-text","terminal-fill","calculator-fill","clock-fill","calendar3-fill",
  "brush-fill","controller","box-fill","activity","gear-fill","arrow-left","house-fill","layers-fill","bell-fill","lightbulb-fill","moon-fill","lock-fill","search","plus-lg","trash3-fill","check-lg","x-lg",
  "chevron-right","chevron-left","backspace-fill","send-fill","power","file-earmark-fill"};
static void draw_id(const char* const* names,int id,int cx,int cy,int size,Col col){
  if(id<0||id>=I_COUNT) return; const u8* r=icon_find(names[id]);
  if(r) gpu(GC_PATH,(u32)r,cx*16,cy*16,(size*17/16)*16,col); else icon_stroke(id,cx,cy,size,col); }
void icon(int id,int cx,int cy,int size,Col col){ draw_id(N_LINE,id,cx,cy,size,col); }
void iconf(int id,int cx,int cy,int size,Col col){ draw_id(N_FILL,id,cx,cy,size,col); }
