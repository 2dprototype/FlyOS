// Minimal i386 integer-subset interpreter (what g++ -march=i386 -mgeneral-regs-only emits).
#pragma once
#include <cstdint>
#include <cstdio>
#include <functional>
#include <cstdlib>
struct Bus { virtual uint32_t read(uint32_t a,int n)=0; virtual void write(uint32_t a,uint32_t v,int n)=0; };
struct CPU {
  Bus& bus; uint32_t r[8]={0}, eip=0; uint64_t cycles=0; bool halted=false, ifl=false;
  bool cf=0,zf=0,sf=0,of=0,pf=0,df=0;
  CPU(Bus& b):bus(b){}
  std::function<void(int)> soft;
  struct RM { bool isreg; uint32_t v; int reg; };
  uint32_t fetch(int n){ uint32_t v=bus.read(eip,n); eip+=n; return v; }
  static uint32_t mask(int n){ return n==4?0xFFFFFFFFu:n==2?0xFFFFu:0xFFu; }
  static int32_t sx(uint32_t v,int n){ return n==4?(int32_t)v:n==2?(int16_t)v:(int8_t)v; }
  uint32_t getr(int i,int n){ if(n==4)return r[i]; if(n==2)return r[i]&0xFFFF; return i<4?r[i]&0xFF:(r[i-4]>>8)&0xFF; }
  void setr(int i,uint32_t v,int n){
    if(n==4) r[i]=v; else if(n==2) r[i]=(r[i]&0xFFFF0000u)|(v&0xFFFF);
    else if(i<4) r[i]=(r[i]&~0xFFu)|(v&0xFF); else r[i-4]=(r[i-4]&~0xFF00u)|((v&0xFF)<<8); }
  RM modrm(){
    uint8_t m=fetch(1); int mod=m>>6, rg=(m>>3)&7, rm=m&7;
    if(mod==3) return {true,(uint32_t)rm,rg};
    uint32_t ea=0;
    if(rm==4){ uint8_t s=fetch(1); int sc=s>>6, ix=(s>>3)&7, base=s&7;
      if(ix!=4) ea+=r[ix]<<sc;
      if(base==5&&mod==0) ea+=fetch(4); else ea+=r[base]; }
    else if(rm==5&&mod==0) ea=fetch(4); else ea=r[rm];
    if(mod==1) ea+=(int8_t)fetch(1); else if(mod==2) ea+=fetch(4);
    return {false,ea,rg};
  }
  uint32_t load(const RM& m,int n){ return m.isreg?getr(m.v,n):bus.read(m.v,n); }
  void store(const RM& m,uint32_t v,int n){ if(m.isreg) setr(m.v,v,n); else bus.write(m.v,v&mask(n),n); }
  void push(uint32_t v){ r[4]-=4; bus.write(r[4],v,4); }
  uint32_t pop(){ uint32_t v=bus.read(r[4],4); r[4]+=4; return v; }
  void zsp(uint32_t v,int n){ v&=mask(n); zf=!v; sf=(v>>(n*8-1))&1; pf=!__builtin_parity(v&0xFF); }
  uint32_t alu(int op,uint32_t a,uint32_t b,int n){   // add or adc sbb and sub xor cmp
    uint32_t m=mask(n), top=1u<<(n*8-1), res=0; a&=m; b&=m;
    if(op==0||op==2){ uint64_t t=(uint64_t)a+b+(op==2&&cf); res=t&m; cf=t>m; of=(~(a^b)&(a^res)&top)!=0; }
    else if(op==3||op==5||op==7){ uint64_t s=(uint64_t)b+(op==3&&cf); res=(a-s)&m; cf=a<s; of=((a^b)&(a^res)&top)!=0; }
    else { res=op==1?a|b:op==4?a&b:a^b; cf=of=0; }
    zsp(res,n); return res;
  }
  uint32_t shift(int op,uint32_t a,int c,int n){
    int bits=n*8; uint32_t m=mask(n); a&=m; c&=31; if(!c) return a; uint32_t res=a;
    switch(op){
      case 0:{ int k=c%bits; res=k?((a<<k)|(a>>(bits-k)))&m:a; cf=res&1; return res; }
      case 1:{ int k=c%bits; res=k?((a>>k)|(a<<(bits-k)))&m:a; cf=(res>>(bits-1))&1; return res; }
      case 4: case 6: res=c<32?(a<<c)&m:0; cf=c<=bits?(a>>(bits-c))&1:0; of=((res>>(bits-1))&1)^cf; break;
      case 5: res=a>>c; cf=(a>>(c-1))&1; of=(a>>(bits-1))&1; break;
      case 7: res=(uint32_t)(sx(a,n)>>c)&m; cf=(sx(a,n)>>(c-1))&1; of=0; break;
      default: fault("rotate-through-carry"); }
    zsp(res,n); return res;
  }
  bool cond(int c){
    bool v=false;
    switch(c>>1){ case 0:v=of;break; case 1:v=cf;break; case 2:v=zf;break; case 3:v=cf||zf;break;
      case 4:v=sf;break; case 5:v=pf;break; case 6:v=sf!=of;break; case 7:v=zf||sf!=of;break; }
    return (c&1)?!v:v;
  }
  struct Fault { const char* why; };
  [[noreturn]] void fault(const char* why){ throw Fault{why}; }
  uint32_t flags(){ return 2|cf|(pf<<2)|(zf<<6)|(sf<<7)|(ifl<<9)|(df<<10)|(of<<11); }
  void setflags(uint32_t f){ cf=f&1; pf=f&4; zf=f&64; sf=f&128; ifl=f&512; df=f&1024; of=f&2048; }
  void interrupt(uint32_t vec){ push(flags()); push(0); push(eip); ifl=false; halted=false; eip=vec; }

  void muldiv(int op,const RM& m,int n){           // group F6/F7
    uint32_t a=load(m,n);
    if(op==0||op==1){ alu(4,a,fetch(n),n); return; }
    if(op==2){ store(m,~a,n); return; }
    if(op==3){ store(m,alu(5,0,a,n),n); return; }
    if(n!=4){
      if(n!=1) fault("16-bit mul/div");
      uint32_t ax=r[0]&0xFFFF;
      if(op==4){ setr(0,(ax&0xFF)*a,2); cf=of=((ax&0xFF)*a)>0xFF; }
      else if(op==5){ int p=(int8_t)ax*(int8_t)a; setr(0,p,2); cf=of=p!=(int8_t)p; }
      else { if(!a) fault("divide by zero");
        int q = op==6? (int)(ax/a) : (int16_t)ax/(int8_t)a, rem = op==6? (int)(ax%a) : (int16_t)ax%(int8_t)a;
        setr(0,(q&0xFF)|((rem&0xFF)<<8),2); }
      return; }
    if(op==4){ uint64_t p=(uint64_t)r[0]*a; r[0]=p; r[2]=p>>32; cf=of=r[2]!=0; }
    else if(op==5){ int64_t p=(int64_t)(int32_t)r[0]*(int32_t)a; r[0]=p; r[2]=(uint64_t)p>>32; cf=of=p!=(int32_t)p; }
    else { if(!a) fault("divide by zero");
      uint64_t d=((uint64_t)r[2]<<32)|r[0];
      if(op==6){ uint64_t q=d/a; if(q>0xFFFFFFFFu) fault("divide overflow"); r[2]=d%a; r[0]=q; }
      else { if((int64_t)d==INT64_MIN&&(int32_t)a==-1) fault("divide overflow");
        int64_t q=(int64_t)d/(int32_t)a; if(q!=(int32_t)q) fault("divide overflow"); r[2]=(int64_t)d%(int32_t)a; r[0]=q; } }
  }

  void step(){
    cycles++;
    int n=4; bool rep=false; uint8_t op=fetch(1);
    for(;;op=fetch(1)){ if(op==0x66) n=2; else if(op==0xF3||op==0xF2) rep=true;
      else if(op==0x2E||op==0x3E||op==0x26||op==0x36) ; else break; }
    if(op<0x40 && (op&7)<6){                       // ALU block
      int f=op>>3, form=op&7, w=(form&1)?n:1;
      if(form<4){ RM m=modrm(); uint32_t a=load(m,w), b=getr(m.reg,w);
        if(form<2){ uint32_t v=alu(f,a,b,w); if(f!=7) store(m,v,w); }
        else { uint32_t v=alu(f,b,a,w); if(f!=7) setr(m.reg,v,w); } }
      else { uint32_t v=alu(f,getr(0,w),fetch(w),w); if(f!=7) setr(0,v,w); }
      return; }
    if(op>=0x40&&op<0x50){ int i=op&7; bool c=cf; setr(i,alu(op<0x48?0:5,getr(i,n),1,n),n); cf=c; return; }
    if(op>=0x50&&op<0x58){ push(r[op&7]); return; }
    if(op>=0x58&&op<0x60){ r[op&7]=pop(); return; }
    if(op>=0x70&&op<0x80){ int8_t d=fetch(1); if(cond(op&15)) eip+=d; return; }
    if(op>=0xB0&&op<0xB8){ setr(op&7,fetch(1),1); return; }
    if(op>=0xB8&&op<0xC0){ setr(op&7,fetch(n),n); return; }
    if(op>0x90&&op<0x98){ uint32_t t=getr(0,n); setr(0,getr(op&7,n),n); setr(op&7,t,n); return; }
    int w=(op&1)?n:1;
    switch(op){
      case 0x0F: ext(n); return;
      case 0x60:{ uint32_t s=r[4]; for(int i=0;i<8;i++) push(i==4?s:r[i]); return; }
      case 0x61: for(int i=7;i>=0;i--){ uint32_t v=pop(); if(i!=4) r[i]=v; } return;
      case 0x68: push(fetch(4)); return;
      case 0x6A: push((int8_t)fetch(1)); return;
      case 0x69: case 0x6B:{ RM m=modrm(); int64_t a=sx(load(m,n),n); int64_t b=op==0x6B?(int8_t)fetch(1):sx(fetch(n),n);
        int64_t p=a*b; setr(m.reg,p,n); cf=of=p!=sx(p,n); return; }
      case 0x80: case 0x81: case 0x83:{ int s=op==0x80?1:n; RM m=modrm();
        uint32_t b=op==0x81?fetch(s):(uint32_t)(int8_t)fetch(1); uint32_t v=alu(m.reg,load(m,s),b,s); if(m.reg!=7) store(m,v,s); return; }
      case 0x84: case 0x85:{ RM m=modrm(); alu(4,load(m,w),getr(m.reg,w),w); return; }
      case 0x86: case 0x87:{ RM m=modrm(); uint32_t a=load(m,w); store(m,getr(m.reg,w),w); setr(m.reg,a,w); return; }
      case 0x88: case 0x89:{ RM m=modrm(); store(m,getr(m.reg,w),w); return; }
      case 0x8A: case 0x8B:{ RM m=modrm(); setr(m.reg,load(m,w),w); return; }
      case 0x8D:{ RM m=modrm(); setr(m.reg,m.v,n); return; }
      case 0x8F:{ RM m=modrm(); store(m,pop(),4); return; }
      case 0x90: return;
      case 0x9C: push(flags()); return;
      case 0x9D: setflags(pop()); return;
      case 0xCD:{ int v=fetch(1); if(!soft) fault("int"); soft(v); return; }
      case 0xCF:{ uint32_t ip=pop(); pop(); setflags(pop()); eip=ip; return; }
      case 0xFA: ifl=false; return; case 0xFB: ifl=true; return;
      case 0x98: if(n==4) r[0]=(int16_t)r[0]; else setr(0,(int8_t)r[0],2); return;
      case 0x99: r[2]=(r[0]&0x80000000u)?0xFFFFFFFFu:0; return;
      case 0xA0: case 0xA1: setr(0,bus.read(fetch(4),w),w); return;
      case 0xA2: case 0xA3:{ uint32_t a=fetch(4); bus.write(a,getr(0,w),w); return; }
      case 0xA4: case 0xA5: case 0xAA: case 0xAB:{
        uint32_t cnt=rep?r[1]:1; int d=df?-w:w;
        while(cnt--){ if(op<0xAA){ bus.write(r[7],bus.read(r[6],w),w); r[6]+=d; } else bus.write(r[7],getr(0,w),w); r[7]+=d; cycles++; }
        if(rep) r[1]=0; return; }
      case 0xA8: case 0xA9: alu(4,getr(0,w),fetch(w),w); return;
      case 0xC0: case 0xC1: case 0xD0: case 0xD1: case 0xD2: case 0xD3:{ RM m=modrm();
        int c=op<0xD0?fetch(1):op<0xD2?1:r[1]&0xFF; store(m,shift(m.reg,load(m,w),c,w),w); return; }
      case 0xC2:{ uint16_t k=fetch(2); eip=pop(); r[4]+=k; return; }
      case 0xC3: eip=pop(); return;
      case 0xC6: case 0xC7:{ RM m=modrm(); store(m,fetch(w),w); return; }
      case 0xC9: r[4]=r[5]; r[5]=pop(); return;
      case 0xE8:{ uint32_t d=fetch(4); push(eip); eip+=d; return; }
      case 0xE9:{ uint32_t d=fetch(4); eip+=d; return; }
      case 0xEB:{ int8_t d=fetch(1); eip+=d; return; }
      case 0xF4: halted=true; return;
      case 0xF6: case 0xF7:{ RM m=modrm(); muldiv(m.reg,m,w); return; }
      case 0xF8: cf=0; return; case 0xF9: cf=1; return;
      case 0xFC: df=0; return; case 0xFD: df=1; return;
      case 0xFE: case 0xFF:{ RM m=modrm();
        if(m.reg<2){ bool c=cf; store(m,alu(m.reg?5:0,load(m,w),1,w),w); cf=c; }
        else if(m.reg==2){ uint32_t t=load(m,4); push(eip); eip=t; }
        else if(m.reg==4) eip=load(m,4);
        else if(m.reg==6) push(load(m,4)); else fault("bad FF group");
        return; }
      default: { char b[32]; snprintf(b,32,"opcode %02x",op); fault(b); }
    }
  }
  void ext(int n){                                  // 0F xx
    uint8_t op=fetch(1);
    if(op==0x1F){ modrm(); return; }
    if(op>=0x80&&op<0x90){ uint32_t d=fetch(4); if(cond(op&15)) eip+=d; return; }
    if(op>=0x90&&op<0xA0){ RM m=modrm(); store(m,cond(op&15),1); return; }
    if(op>=0x40&&op<0x50){ RM m=modrm(); uint32_t v=load(m,n); if(cond(op&15)) setr(m.reg,v,n); return; }
    if(op>=0xC8&&op<0xD0){ r[op&7]=__builtin_bswap32(r[op&7]); return; }
    RM m=modrm();
    switch(op){
      case 0xAF:{ int64_t p=(int64_t)sx(getr(m.reg,n),n)*sx(load(m,n),n); setr(m.reg,p,n); cf=of=p!=sx(p,n); return; }
      case 0xB6: setr(m.reg,load(m,1),n); return;
      case 0xB7: setr(m.reg,load(m,2),n); return;
      case 0xBE: setr(m.reg,(int8_t)load(m,1),n); return;
      case 0xBF: setr(m.reg,(int16_t)load(m,2),n); return;
      case 0xA4: case 0xA5: case 0xAC: case 0xAD:{
        int c=((op&1)?r[1]:fetch(1))&31; if(!c) return; uint32_t d=load(m,4), s=r[m.reg], v;
        if(op<0xA8){ v=(d<<c)|(s>>(32-c)); cf=(d>>(32-c))&1; } else { v=(d>>c)|(s<<(32-c)); cf=(d>>(c-1))&1; }
        store(m,v,4); zsp(v,4); return; }
      case 0xA3: case 0xAB: case 0xB3: case 0xBB:{ int bit=r[m.reg]; uint32_t a=m.isreg?0:4*(bit>>5);
        RM t=m; if(!m.isreg) t.v+=a; uint32_t v=load(t,4), mk=1u<<(bit&31); cf=(v&mk)!=0;
        if(op==0xAB) store(t,v|mk,4); if(op==0xB3) store(t,v&~mk,4); if(op==0xBB) store(t,v^mk,4); return; }
      case 0xBA:{ uint32_t mk=1u<<(fetch(1)&31), v=load(m,4); cf=(v&mk)!=0;
        if(m.reg==5) store(m,v|mk,4); if(m.reg==6) store(m,v&~mk,4); if(m.reg==7) store(m,v^mk,4); return; }
      case 0xBC: case 0xBD:{ uint32_t v=load(m,n); zf=!v; if(v) setr(m.reg,op==0xBC?__builtin_ctz(v):31-__builtin_clz(v),n); return; }
      default: { char b[32]; snprintf(b,32,"opcode 0f %02x",op); fault(b); }
    }
  }
};
