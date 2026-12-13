// Fly Browser: HTML5 tokenizer + tree builder, CSS cascade (selectors, specificity, media queries, variables),
// block / inline / flex / grid-lite / table layout, images, forms, tabs, bookmarks.  Integer maths only.
// The host fetches pages (HTTPS, redirects, gzip) and decodes images; the OS does everything else.
#include "ui.h"
typedef const char* cs;
static inline char lc(char c){ return c>='A'&&c<='Z'?c+32:c; }
static bool ieq(cs a,cs b){ while(*a&&*b){ if(lc(*a)!=lc(*b)) return false; a++; b++; } return !*a&&!*b; }
static bool istarts(cs s,cs p){ while(*p){ if(lc(*s)!=lc(*p)) return false; s++; p++; } return true; }
static inline bool isws(char c){ return c==' '||c=='\n'||c=='\t'||c=='\r'||c=='\f'; }
static inline bool isdig(char c){ return c>='0'&&c<='9'; }
static inline bool isal(char c){ return (c>='a'&&c<='z')||(c>='A'&&c<='Z'); }
static int hexv(char c){ return isdig(c)?c-'0':(c>='a'&&c<='f')?c-'a'+10:(c>='A'&&c<='F')?c-'A'+10:-1; }
static int imin(int a,int b){ return a<b?a:b; } static int imax(int a,int b){ return a>b?a:b; }
static u32 hash_s(cs s,int n=-1){ u32 h=2166136261u; for(int i=0;s[i]&&(n<0||i<n);i++) h=(h^(u8)lc(s[i]))*16777619u; return h; }

// ------------------------------------------------------------------ arena
static char* ar_b; static u32 ar_cap, ar_used; static bool ar_oom;
static void* aal(u32 n){ n=(n+3)&~3u; if(ar_used+n>ar_cap){ ar_oom=true; return 0; } void* p=ar_b+ar_used; ar_used+=n; memset(p,0,n); return p; }
static char* astr(cs s,int n){ char* p=(char*)aal(n+1); if(p){ memcpy(p,s,n); p[n]=0; } return p; }

// ------------------------------------------------------------------ DOM
enum { TG_NONE, TG_OTHER, TG_HTML,TG_HEAD,TG_BODY,TG_DIV,TG_SPAN,TG_P,TG_A,TG_B,TG_I,TG_U,TG_BR,TG_HR,TG_H1,TG_H2,TG_H3,TG_H4,TG_H5,TG_H6,TG_UL,TG_OL,TG_LI,TG_DL,TG_DT,TG_DD,
  TG_TABLE,TG_THEAD,TG_TBODY,TG_TFOOT,TG_TR,TG_TD,TG_TH,TG_CAPTION,TG_IMG,TG_INPUT,TG_BUTTON,TG_TEXTAREA,TG_SELECT,TG_OPTION,TG_FORM,TG_LABEL,TG_PRE,TG_CODE,
  TG_STYLE,TG_SCRIPT,TG_TITLE,TG_LINK,TG_META,TG_SVG,TG_FONT,TG_CENTER,TG_BASE,TG_COL,TG_WBR,TG_SOURCE,TG_EMBED,TG_AREA,TG_PARAM,TG_TRACK,TG_NOSCRIPT };
struct TagInfo { cs n; u8 id; };
static const TagInfo TAGS[]={{"html",TG_HTML},{"head",TG_HEAD},{"body",TG_BODY},{"div",TG_DIV},{"span",TG_SPAN},{"p",TG_P},{"a",TG_A},{"b",TG_B},{"strong",TG_B},{"i",TG_I},{"em",TG_I},{"u",TG_U},
 {"br",TG_BR},{"hr",TG_HR},{"h1",TG_H1},{"h2",TG_H2},{"h3",TG_H3},{"h4",TG_H4},{"h5",TG_H5},{"h6",TG_H6},{"ul",TG_UL},{"ol",TG_OL},{"li",TG_LI},{"dl",TG_DL},{"dt",TG_DT},{"dd",TG_DD},
 {"table",TG_TABLE},{"thead",TG_THEAD},{"tbody",TG_TBODY},{"tfoot",TG_TFOOT},{"tr",TG_TR},{"td",TG_TD},{"th",TG_TH},{"caption",TG_CAPTION},{"img",TG_IMG},{"input",TG_INPUT},{"button",TG_BUTTON},
 {"textarea",TG_TEXTAREA},{"select",TG_SELECT},{"option",TG_OPTION},{"form",TG_FORM},{"label",TG_LABEL},{"pre",TG_PRE},{"code",TG_CODE},{"style",TG_STYLE},{"script",TG_SCRIPT},{"title",TG_TITLE},
 {"link",TG_LINK},{"meta",TG_META},{"svg",TG_SVG},{"font",TG_FONT},{"center",TG_CENTER},{"base",TG_BASE},{"col",TG_COL},{"wbr",TG_WBR},{"source",TG_SOURCE},{"embed",TG_EMBED},{"area",TG_AREA},
 {"param",TG_PARAM},{"track",TG_TRACK},{"noscript",TG_NOSCRIPT},{0,0}};
static bool is_void(int t){ return t==TG_BR||t==TG_HR||t==TG_IMG||t==TG_INPUT||t==TG_LINK||t==TG_META||t==TG_BASE||t==TG_COL||t==TG_WBR||t==TG_SOURCE||t==TG_EMBED||t==TG_AREA||t==TG_PARAM||t==TG_TRACK; }
struct Attr { cs k,v; Attr* nx; };
struct Style; struct Img { u32* px; int w,h; u8 st; cs url; };
struct Node { u8 type, tag, chk; u8 pad; Node *par,*fc,*lc,*nx; cs name; cs text; int tlen; Attr* at; Style* st; Img* img; char* val; };
enum { N_ELEM=0, N_TEXT=1 };
static Node* root; static cs doc_title; static int nodes_n;
static cs attr(Node* n,cs k){ for(Attr* a=n->at;a;a=a->nx) if(ieq(a->k,k)) return a->v; return 0; }
static void append(Node* p,Node* c){ c->par=p; if(p->lc) p->lc->nx=c; else p->fc=c; p->lc=c; }
static Node* mknode(int type,int tag,cs name){ Node* n=(Node*)aal(sizeof(Node)); if(!n) return 0; n->type=type; n->tag=tag; n->name=name; nodes_n++; return n; }

static int utf8put(char* o,u32 c){ if(c<0x80){ o[0]=c; return 1; } if(c<0x800){ o[0]=0xC0|(c>>6); o[1]=0x80|(c&63); return 2; }
  if(c<0x10000){ o[0]=0xE0|(c>>12); o[1]=0x80|((c>>6)&63); o[2]=0x80|(c&63); return 3; } o[0]=0xF0|(c>>18); o[1]=0x80|((c>>12)&63); o[2]=0x80|((c>>6)&63); o[3]=0x80|(c&63); return 4; }
struct Ent { cs n; u32 c; };
static const Ent ENTS[]={{"amp",'&'},{"lt",'<'},{"gt",'>'},{"quot",'"'},{"apos",'\''},{"nbsp",0xA0},{"copy",0xA9},{"reg",0xAE},{"mdash",0x2014},{"ndash",0x2013},{"hellip",0x2026},{"laquo",0xAB},{"raquo",0xBB},
 {"bull",0x2022},{"middot",0xB7},{"trade",0x2122},{"euro",0x20AC},{"pound",0xA3},{"yen",0xA5},{"cent",0xA2},{"deg",0xB0},{"plusmn",0xB1},{"times",0xD7},{"divide",0xF7},{"lsquo",0x2018},{"rsquo",0x2019},
 {"ldquo",0x201C},{"rdquo",0x201D},{"larr",0x2190},{"rarr",0x2192},{"uarr",0x2191},{"darr",0x2193},{"sect",0xA7},{"para",0xB6},{"hearts",0x2665},{"check",0x2713},{"frac12",0xBD},{"eacute",0xE9},{"egrave",0xE8},
 {"agrave",0xE0},{"aacute",0xE1},{"ouml",0xF6},{"uuml",0xFC},{"auml",0xE4},{"szlig",0xDF},{"ccedil",0xE7},{"ntilde",0xF1},{0,0}};
// decodes entities of [s,s+n) into out (never longer than the input); returns length
static int decode(cs s,int n,char* out){
  int o=0; for(int i=0;i<n;){
    if(s[i]=='&'&&i+1<n){ int j=i+1; u32 c=0; bool ok=false;
      if(s[j]=='#'){ j++; bool hx=j<n&&(s[j]=='x'||s[j]=='X'); if(hx) j++; int d=0; while(j<n&&d<8){ int v=hx?hexv(s[j]):isdig(s[j])?s[j]-'0':-1; if(v<0) break; c=c*(hx?16:10)+v; j++; d++; } ok=d>0&&c<0x110000&&c; }
      else { int k=j; while(k<n&&isal(s[k])&&k-j<10) k++;
        for(const Ent* e=ENTS;e->n;e++){ int L=0; while(e->n[L]) L++; bool m=L==k-j; for(int q=0;m&&q<L;q++) if(e->n[q]!=s[j+q]) m=false; if(m){ c=e->c; ok=true; j=k; break; } } }
      if(ok){ if(j<n&&s[j]==';') j++; char b[4]; int L=utf8put(b,c); for(int q=0;q<L;q++) out[o++]=b[q]; i=j; continue; } }
    out[o++]=s[i++]; }
  return o; }

// ------------------------------------------------------------------ HTML parser
static cs style_texts[24]; static int n_style_texts;   // unused placeholder for ordering
static const char* const BLOCKISH[]={"div","p","ul","ol","li","h1","h2","h3","h4","h5","h6","table","pre","blockquote","form","hr","section","article","nav","header","footer","main","aside","dl","dt","dd","figure","fieldset","address","details","summary","center","tr",0};
static bool closes_p(cs name){ for(int i=0;BLOCKISH[i];i++) if(ieq(BLOCKISH[i],name)) return true; return false; }
static Node* stk[160]; static int sp;
static bool boundary(int t){ return t==TG_TABLE||t==TG_TD||t==TG_TH||t==TG_BODY||t==TG_HTML||t==TG_BUTTON; }
static void pop_to(int idx){ sp=idx; }
static void implicit_close(int tag,cs name){
  auto closeUp=[&](int a,int b,int c,int d,int e,int f){ for(int i=sp-1;i>=1;i--){ int t=stk[i]->tag; if(t==a||t==b||t==c||t==d||t==e||t==f){ pop_to(i); return; }
      if(t==TG_UL||t==TG_OL||t==TG_TABLE||t==TG_DL||t==TG_SELECT||t==TG_BODY||t==TG_HTML) return; } };
  if(tag==TG_LI) closeUp(TG_LI,-1,-1,-1,-1,-1);
  else if(tag==TG_DT||tag==TG_DD) closeUp(TG_DT,TG_DD,-1,-1,-1,-1);
  else if(tag==TG_TR) { for(int i=sp-1;i>=1;i--){ int t=stk[i]->tag; if(t==TG_TR){ pop_to(i); return; } if(t==TG_TABLE||t==TG_TBODY||t==TG_THEAD||t==TG_TFOOT) return; } }
  else if(tag==TG_TD||tag==TG_TH){ for(int i=sp-1;i>=1;i--){ int t=stk[i]->tag; if(t==TG_TD||t==TG_TH){ pop_to(i); return; } if(t==TG_TR||t==TG_TABLE) return; } }
  else if(tag==TG_THEAD||tag==TG_TBODY||tag==TG_TFOOT){ for(int i=sp-1;i>=1;i--){ int t=stk[i]->tag; if(t==TG_THEAD||t==TG_TBODY||t==TG_TFOOT||t==TG_TR||t==TG_TD||t==TG_TH){ pop_to(i); } if(t==TG_TABLE) return; } }
  else if(tag==TG_OPTION){ for(int i=sp-1;i>=1;i--){ int t=stk[i]->tag; if(t==TG_OPTION){ pop_to(i); return; } if(t==TG_SELECT) return; } }
  if(closes_p(name)){ for(int i=sp-1;i>=1;i--){ int t=stk[i]->tag; if(t==TG_P){ pop_to(i); return; } if(boundary(t)) return; } }
}
static void add_text(cs s,int n){
  if(n<=0||sp<1) return; Node* par=stk[sp-1];
  char* buf=(char*)aal(n+1); if(!buf) return; int L=decode(s,n,buf); buf[L]=0;
  bool allws=true; for(int i=0;i<L;i++) if(!isws(buf[i])){ allws=false; break; }
  if(allws&&!par->lc&&par->tag!=TG_PRE&&par->tag!=TG_SPAN&&par->tag!=TG_A&&par->tag!=TG_B&&par->tag!=TG_I&&par->tag!=TG_LABEL) { return; }
  Node* t=mknode(N_TEXT,0,0); if(!t) return; t->text=buf; t->tlen=L; append(par,t);
}
static void parse_html(cs h,int len){
  root=mknode(N_ELEM,TG_HTML,"html"); sp=0; stk[sp++]=root; if(!root) return;
  int i=0; cs end=h+len; bool in_title=false; int depth_cap=150;
  while(i<len&&!ar_oom){
    if(h[i]!='<'){ int j=i; while(j<len&&h[j]!='<') j++; add_text(h+i,j-i); i=j; continue; }
    if(i+1>=len){ break; }
    char c1=h[i+1];
    if(c1=='!'){ if(i+3<len&&h[i+2]=='-'&&h[i+3]=='-'){ int j=i+4; while(j+2<len&&!(h[j]=='-'&&h[j+1]=='-'&&h[j+2]=='>')) j++; i=j+3; } else { int j=i; while(j<len&&h[j]!='>') j++; i=j+1; } continue; }
    if(c1=='?'){ int j=i; while(j<len&&h[j]!='>') j++; i=j+1; continue; }
    if(c1=='/'){ int j=i+2; char nm[16]; int k=0; while(j<len&&!isws(h[j])&&h[j]!='>'&&h[j]!='/'){ if(k<15) nm[k++]=lc(h[j]); j++; } nm[k]=0; while(j<len&&h[j]!='>') j++; i=j+1;
      if(!k) continue; if(in_title&&ieq(nm,"title")) in_title=false;
      int tag=TG_OTHER; for(const TagInfo* t=TAGS;t->n;t++) if(ieq(t->n,nm)){ tag=t->id; break; }
      if(tag==TG_BR){ Node* b=mknode(N_ELEM,TG_BR,"br"); if(b&&sp) append(stk[sp-1],b); continue; }
      for(int q=sp-1;q>=1;q--){ bool m=tag==TG_OTHER?ieq(stk[q]->name,nm):stk[q]->tag==tag; if(m){ pop_to(q); break; } if(tag==TG_TD||tag==TG_TH||tag==TG_TR||tag==TG_LI) { if(stk[q]->tag==TG_TABLE) break; } }
      continue; }
    if(!isal(c1)){ add_text(h+i,1); i++; continue; }
    int j=i+1; char nm[24]; int k=0; while(j<len&&!isws(h[j])&&h[j]!='>'&&h[j]!='/'){ if(k<23) nm[k++]=lc(h[j]); j++; } nm[k]=0;
    int tag=TG_OTHER; for(const TagInfo* t=TAGS;t->n;t++) if(ieq(t->n,nm)){ tag=t->id; break; }
    Attr* al=0; Attr** tail=&al; bool selfclose=false;
    while(j<len){ while(j<len&&isws(h[j])) j++; if(j>=len||h[j]=='>'){ j++; break; } if(h[j]=='/'){ selfclose=true; j++; continue; } selfclose=false;
      int ks=j; while(j<len&&!isws(h[j])&&h[j]!='='&&h[j]!='>'&&h[j]!='/') j++; int ke=j; while(j<len&&isws(h[j])) j++;
      cs vs=""; int vl=0; if(j<len&&h[j]=='='){ j++; while(j<len&&isws(h[j])) j++; if(j<len&&(h[j]=='"'||h[j]=='\'')){ char q=h[j++]; int s0=j; while(j<len&&h[j]!=q) j++; vs=h+s0; vl=j-s0; if(j<len) j++; } else { int s0=j; while(j<len&&!isws(h[j])&&h[j]!='>') j++; vs=h+s0; vl=j-s0; } }
      if(ke>ks&&ke-ks<24){ Attr* a=(Attr*)aal(sizeof(Attr)); char* kk=a?(char*)aal(ke-ks+1):0; char* vv=a?(char*)aal(vl+1):0; if(a&&kk&&vv){ for(int q=0;q<ke-ks;q++) kk[q]=lc(h[ks+q]); a->k=kk; a->v=vv; int L=decode(vs,vl,vv); vv[L]=0; *tail=a; tail=&a->nx; } } }
    i=j;
    if(tag==TG_HTML){ if(sp==1&&!root->fc){ root->at=al; continue; } }
    if(tag==TG_BODY||tag==TG_HEAD){ for(int q=sp-1;q>=1;q--) if(stk[q]->tag==tag){ goto skip_open; } }
    implicit_close(tag,nm);
    { Node* n=mknode(N_ELEM,tag,astr(nm,k)); if(!n) break; n->at=al; if(sp>=depth_cap) { append(stk[sp-1],n); } else { append(stk[sp-1],n); }
      if(tag==TG_INPUT||tag==TG_TEXTAREA||tag==TG_SELECT||tag==TG_BUTTON){ n->val=(char*)aal(132); }
      if(is_void(tag)||selfclose&&tag!=TG_OTHER&&false){ continue; }
      if(tag==TG_SCRIPT||tag==TG_STYLE||tag==TG_TEXTAREA||tag==TG_TITLE||(tag==TG_OTHER&&false)){
        char cl[10]="</"; int L=0; const char* tn=tag==TG_SCRIPT?"script":tag==TG_STYLE?"style":tag==TG_TEXTAREA?"textarea":"title"; while(tn[L]){ cl[2+L]=tn[L]; L++; } cl[2+L]=0;
        int s0=i, e0=i; while(e0<len){ if(h[e0]=='<'&&h[e0+1]=='/'&&istarts(h+e0,cl)) break; e0++; }
        if(tag!=TG_SCRIPT&&e0>s0){ char* buf=(char*)aal(e0-s0+1); if(buf){ int tl=tag==TG_STYLE?0:1; int Ld=tl?decode(h+s0,e0-s0,buf):(memcpy(buf,h+s0,e0-s0),e0-s0); buf[Ld]=0;
            Node* t=mknode(N_TEXT,0,0); if(t){ t->text=buf; t->tlen=Ld; append(n,t); } if(tag==TG_TITLE) doc_title=buf; if(tag==TG_TEXTAREA&&n->val){ int c=Ld>130?130:Ld; memcpy(n->val,buf,c); n->val[c]=0; } } }
        int j2=e0; while(j2<len&&h[j2]!='>') j2++; i=j2+1; continue; }
      if(sp<158) stk[sp++]=n; }
    continue;
    skip_open: ;
  }
  (void)end;
}

// ------------------------------------------------------------------ CSS
struct L { int v; u8 u; };                     // u: 0 auto, 1 px, 2 percent
static L Lpx(int v){ L l={v,1}; return l; }
enum { D_NONE,D_INLINE,D_BLOCK,D_INLINE_BLOCK,D_FLEX,D_INLINE_FLEX,D_LISTITEM,D_TABLE,D_TROW,D_TCELL,D_TGROUP,D_GRID };
struct Style { u8 disp,bold,ital,ul,strike,align,ws,tt,list,vis,fdir,fwrap,jc,ai,mono,valign,ovf,clip,bsz;
  int fs; Col color,bg,bcol; int lhpx,lhmul; L w,h,minw,maxw,minh, mt,mr,mb,ml, pt,pr,pb,pl; int bt,brt,bb,bl, radius, rgap,cgap, grow,shrink, cols; L basis; };
static int zoom=100, vw_dp=360, vh_dp=640;
struct Var { u32 h; cs v; }; static Var vars[192]; static int nvars;
struct Simple { Simple* prev; Simple* neg; u8 comb,tag,nc,na,pseudo,never; short pn,pm; cs name,id; cs cls[4]; cs ak[3],av[3]; u8 aop[3]; };
struct Decl { u8 prop,imp; cs val; };
struct Rule { Simple* sel; u32 spec; int order; Decl* d; int nd; Rule* nx; u8 ua; };
static Rule* bk[128]; static Rule* uni; static int rule_order; static bool css_ua;
enum { P_NONE,P_DISPLAY,P_COLOR,P_BGCOLOR,P_BG,P_FONTSIZE,P_FONT,P_FWEIGHT,P_FSTYLE,P_FFAMILY,P_TALIGN,P_TDECOR,P_MARGIN,P_MT,P_MR,P_MB,P_ML,P_PADDING,P_PT,P_PR,P_PB,P_PL,
  P_BORDER,P_BORDERT,P_BORDERR,P_BORDERB,P_BORDERL,P_BWIDTH,P_BCOLOR,P_BTW,P_BRW,P_BBW,P_BLW,P_BSTYLE,P_RADIUS,P_WIDTH,P_HEIGHT,P_MINW,P_MAXW,P_MINH,P_LH,P_FDIR,P_FWRAP,P_FFLOW,P_JC,P_AI,
  P_GAP,P_RGAP,P_CGAP,P_FLEX,P_GROW,P_SHRINK,P_BASIS,P_WS,P_TT,P_LISTSTYLE,P_VIS,P_OPACITY,P_FLOAT,P_VALIGN,P_GTC,P_OVERFLOW,P_CLIP,P_POSITION,P_BOXSIZE };
struct PN { cs n; u8 id; };
static const PN PNAMES[]={{"display",P_DISPLAY},{"color",P_COLOR},{"background-color",P_BGCOLOR},{"background",P_BG},{"font-size",P_FONTSIZE},{"font",P_FONT},{"font-weight",P_FWEIGHT},{"font-style",P_FSTYLE},
 {"font-family",P_FFAMILY},{"text-align",P_TALIGN},{"text-decoration",P_TDECOR},{"text-decoration-line",P_TDECOR},{"margin",P_MARGIN},{"margin-top",P_MT},{"margin-right",P_MR},{"margin-bottom",P_MB},{"margin-left",P_ML},
 {"margin-block-start",P_MT},{"margin-block-end",P_MB},{"margin-inline-start",P_ML},{"margin-inline-end",P_MR},{"padding",P_PADDING},{"padding-top",P_PT},{"padding-right",P_PR},{"padding-bottom",P_PB},{"padding-left",P_PL},
 {"padding-block-start",P_PT},{"padding-block-end",P_PB},{"padding-inline-start",P_PL},{"padding-inline-end",P_PR},{"border",P_BORDER},{"border-top",P_BORDERT},{"border-right",P_BORDERR},{"border-bottom",P_BORDERB},
 {"border-left",P_BORDERL},{"border-width",P_BWIDTH},{"border-color",P_BCOLOR},{"border-top-width",P_BTW},{"border-right-width",P_BRW},{"border-bottom-width",P_BBW},{"border-left-width",P_BLW},{"border-style",P_BSTYLE},
 {"border-radius",P_RADIUS},{"width",P_WIDTH},{"height",P_HEIGHT},{"min-width",P_MINW},{"max-width",P_MAXW},{"min-height",P_MINH},{"line-height",P_LH},{"flex-direction",P_FDIR},{"flex-wrap",P_FWRAP},
 {"flex-flow",P_FFLOW},{"justify-content",P_JC},{"align-items",P_AI},{"gap",P_GAP},{"grid-gap",P_GAP},{"row-gap",P_RGAP},{"column-gap",P_CGAP},{"flex",P_FLEX},{"flex-grow",P_GROW},{"flex-shrink",P_SHRINK},
 {"flex-basis",P_BASIS},{"white-space",P_WS},{"text-transform",P_TT},{"list-style",P_LISTSTYLE},{"list-style-type",P_LISTSTYLE},{"visibility",P_VIS},{"opacity",P_OPACITY},{"float",P_FLOAT},{"vertical-align",P_VALIGN},
 {"grid-template-columns",P_GTC},{"overflow",P_OVERFLOW},{"overflow-x",P_OVERFLOW},{"clip",P_CLIP},{"clip-path",P_CLIP},{"position",P_POSITION},{"box-sizing",P_BOXSIZE},{0,0}};

static void skipws(cs& p){ while(isws(*p)) p++; }
static cs strstr_(cs h,cs n){ for(;*h;h++){ cs a=h,b=n; while(*a&&*b&&lc(*a)==lc(*b)){ a++; b++; } if(!*b) return h; } return 0; }
static int atoi_(cs s){ int v=0; while(isws(*s)) s++; while(isdig(*s)){ if(v<100000) v=v*10+*s-'0'; s++; } return v; }
static bool tok(cs& p,char* out,int cap){          // next value token, respecting (), quotes
  skipws(p); if(!*p) return false; int n=0, d=0; char q=0;
  while(*p&&(d>0||q||!isws(*p))){ char c=*p; if(q){ if(c==q) q=0; } else if(c=='"'||c=='\'') q=c; else if(c=='(') d++; else if(c==')') d--; if(n<cap-1) out[n++]=c; p++; }
  out[n]=0; return n>0; }
static bool num_(cs& p,int& milli){                // number -> *1000
  cs s=p; int sign=1; if(*s=='-'){ sign=-1; s++; } else if(*s=='+') s++; if(!isdig(*s)&&!(*s=='.'&&isdig(s[1]))) return false;
  int v=0; while(isdig(*s)){ if(v<20000) v=v*10+(*s-'0'); s++; } v*=1000; if(*s=='.'){ s++; int m=100; while(isdig(*s)){ v+=(*s-'0')*m; m/=10; s++; } }
  if((*s=='e'||*s=='E')&&(isdig(s[1])||s[1]=='-')) { s++; if(*s=='-') s++; while(isdig(*s)) s++; }
  milli=v*sign; p=s; return true; }
// length: returns false if not a length/percentage/auto. em relative to fs. Percent is stored in tenths of a percent.
static bool parse_len(cs s,L& out,int fs){
  skipws(s); if(istarts(s,"auto")){ out={0,0}; return true; }
  int m; if(!num_(s,m)) return false; cs u=s; int c=m/10;        // c = value*100
  if(*u=='%'){ out={m/100,2}; return true; }
  int px;
  if(istarts(u,"px")||!*u||isws(*u)||*u=='/'||*u==',') px=c*zoom/10000;
  else if(istarts(u,"rem")) px=c*16/100*zoom/100;
  else if(istarts(u,"em")) px=c*fs/100;
  else if(istarts(u,"pt")) px=c*4/3*zoom/10000;
  else if(istarts(u,"vw")) px=c*vw_dp/10000;
  else if(istarts(u,"vh")) px=c*vh_dp/10000;
  else if(istarts(u,"ch")) px=c*fs*55/10000;
  else if(istarts(u,"ex")) px=c*fs/200;
  else return false;
  out={px,1}; return true; }
struct NC { cs n; u32 c; };
static const NC COLORS[]={{"black",0x000000},{"white",0xFFFFFF},{"red",0xFF0000},{"green",0x008000},{"blue",0x0000FF},{"gray",0x808080},{"grey",0x808080},{"silver",0xC0C0C0},{"maroon",0x800000},{"purple",0x800080},
 {"fuchsia",0xFF00FF},{"magenta",0xFF00FF},{"lime",0x00FF00},{"olive",0x808000},{"yellow",0xFFFF00},{"navy",0x000080},{"teal",0x008080},{"aqua",0x00FFFF},{"cyan",0x00FFFF},{"orange",0xFFA500},{"pink",0xFFC0CB},
 {"brown",0xA52A2A},{"gold",0xFFD700},{"darkgray",0xA9A9A9},{"darkgrey",0xA9A9A9},{"lightgray",0xD3D3D3},{"lightgrey",0xD3D3D3},{"darkblue",0x00008B},{"lightblue",0xADD8E6},{"whitesmoke",0xF5F5F5},
 {"orangered",0xFF4500},{"crimson",0xDC143C},{"indigo",0x4B0082},{"violet",0xEE82EE},{"tomato",0xFF6347},{"coral",0xFF7F50},{"salmon",0xFA8072},{"khaki",0xF0E68C},{"beige",0xF5F5DC},{"ivory",0xFFFFF0},
 {"lavender",0xE6E6FA},{"skyblue",0x87CEEB},{"steelblue",0x4682B4},{"royalblue",0x4169E1},{"dodgerblue",0x1E90FF},{"slategray",0x708090},{"slategrey",0x708090},{"darkgreen",0x006400},{"limegreen",0x32CD32},
 {"seagreen",0x2E8B57},{"firebrick",0xB22222},{"chocolate",0xD2691E},{"tan",0xD2B48C},{"wheat",0xF5DEB3},{"gainsboro",0xDCDCDC},{"dimgray",0x696969},{"dimgrey",0x696969},{"darkred",0x8B0000},{"hotpink",0xFF69B4},
 {"turquoise",0x40E0D0},{"plum",0xDDA0DD},{"orchid",0xDA70D6},{"snow",0xFFFAFA},{"aliceblue",0xF0F8FF},{"mintcream",0xF5FFFA},{"honeydew",0xF0FFF0},{"lightyellow",0xFFFFE0},{"lightgreen",0x90EE90},
 {"darkorange",0xFF8C00},{"midnightblue",0x191970},{"cornflowerblue",0x6495ED},{"forestgreen",0x228B22},{"darkslategray",0x2F4F4F},{"rebeccapurple",0x663399},{"lightpink",0xFFB6C1},{"lightsalmon",0xFFA07A},{0,0}};
static int hsl2(int h,int s,int l,int ch){          // integer HSL -> one 0..255 channel
  int c=(l<50?l*2:(100-l)*2)*s/100*255/100; int hh=((h%360)+360)%360, sector=hh/60, f=hh%60; int xv=c*(sector&1?60-f:f)/60; int m=l*255/100-c/2; int r=0,g=0,b=0;
  switch(sector){ case 0:r=c;g=xv;break; case 1:r=xv;g=c;break; case 2:g=c;b=xv;break; case 3:g=xv;b=c;break; case 4:r=xv;b=c;break; default:r=c;b=xv; }
  int v=(ch==0?r:ch==1?g:b)+m; return v<0?0:v>255?255:v; }
static bool parse_color(cs s,Col& out,Col cur){
  skipws(s); if(*s=='#'){ int n=0; u32 v=0; cs q=s+1; while(hexv(*q)>=0&&n<8){ v=v*16+hexv(*q); q++; n++; }
    if(n==3){ int r=(v>>8)&15,g=(v>>4)&15,b=v&15; out=0xFF000000u|(r*17<<16)|(g*17<<8)|(b*17); return true; }
    if(n==4){ int r=(v>>12)&15,g=(v>>8)&15,b=(v>>4)&15,a=v&15; out=((u32)(a*17)<<24)|(r*17<<16)|(g*17<<8)|(b*17); return true; }
    if(n==6){ out=0xFF000000u|v; return true; } if(n==8){ out=((v&255)<<24)|(v>>8); return true; } return false; }
  if(istarts(s,"rgb")||istarts(s,"hsl")){ bool hs=lc(s[0])=='h'; while(*s&&*s!='(') s++; if(!*s) return false; s++; int a[4]={0,0,0,1000}; int k=0;
    while(*s&&*s!=')'&&k<4){ while(isws(*s)||*s==','||*s=='/') s++; int m; if(!num_(s,m)) break; if(*s=='%'){ s++; if(k<3&&!hs) m=m*255/100; else if(k==3) m=m/100; } else if(k==3&&m>1000) m=1000; a[k++]=m; }
    if(k<3) return false;
    int R,G,B; if(hs){ int h=a[0]/1000, S=a[1]/1000, Ls=a[2]/1000; R=hsl2(h,S,Ls,0); G=hsl2(h,S,Ls,1); B=hsl2(h,S,Ls,2); } else { R=a[0]/1000; G=a[1]/1000; B=a[2]/1000; }
    R=R<0?0:R>255?255:R; G=G<0?0:G>255?255:G; B=B<0?0:B>255?255:B; int A=a[3]*255/1000; if(A>255) A=255; out=((u32)A<<24)|(R<<16)|(G<<8)|B; return true; }
  if(ieq(s,"transparent")){ out=0; return true; } if(ieq(s,"currentcolor")){ out=cur; return true; }
  char nm[24]; int n=0; while(isal(*s)&&n<23) nm[n++]=*s++; nm[n]=0; if(*s&&!isws(*s)&&*s!=','&&*s!=')') return false;
  for(const NC* c=COLORS;c->n;c++) if(ieq(c->n,nm)){ out=0xFF000000u|c->c; return true; } return false; }

static cs var_get(cs name,int n){ u32 h=hash_s(name,n); for(int i=0;i<nvars;i++) if(vars[i].h==h) return vars[i].v; return 0; }
static void var_set(cs name,int n,cs v){ u32 h=hash_s(name,n); for(int i=0;i<nvars;i++) if(vars[i].h==h){ vars[i].v=v; return; } if(nvars<192){ vars[nvars].h=h; vars[nvars++].v=v; } }
// replaces var(--x, fallback) in s (up to 3 nested passes) into out
static cs subst(cs s,char* out,int cap){
  if(!strstr_(s,"var(")) return s;
  char tmp[2][400]; int cur=0; str_cpy(tmp[0],s,400);
  for(int pass=0;pass<3;pass++){ cs src=tmp[cur]; char* dst=tmp[1-cur]; int o=0; bool any=false;
    while(*src&&o<398){ if(istarts(src,"var(")){ any=true; src+=4; skipws(src); cs ns=src; while(*src&&*src!=','&&*src!=')') src++; int nl=(int)(src-ns); while(nl>0&&isws(ns[nl-1])) nl--;
        cs v=var_get(ns,nl); cs fb=0; int depth=1; if(*src==','){ src++; fb=src; } while(*src&&depth>0){ if(*src=='(') depth++; else if(*src==')') depth--; if(depth>0) src++; } int fl=fb?(int)(src-fb):0; if(*src==')') src++;
        if(v){ while(*v&&o<398) dst[o++]=*v++; } else if(fb){ for(int i=0;i<fl&&o<398;i++) dst[o++]=fb[i]; } }
      else dst[o++]=*src++; }
    dst[o]=0; cur=1-cur; if(!any) break; }
  str_cpy(out,tmp[cur],cap); return out; }

static int fs_keyword(cs v,int par){
  if(ieq(v,"xx-small")) return 9; if(ieq(v,"x-small")) return 10; if(ieq(v,"small")) return 13; if(ieq(v,"medium")) return 16; if(ieq(v,"large")) return 18;
  if(ieq(v,"x-large")) return 24; if(ieq(v,"xx-large")) return 32; if(ieq(v,"smaller")) return par*5/6; if(ieq(v,"larger")) return par*6/5; return 0; }
static bool is_len_tok(cs t){ L l; return parse_len(t,l,16); }
static void set4(L* a,cs val,int fs){                  // margin / padding shorthand: top right bottom left
  L v[4]; int n=0; char t[40]; cs p=val; while(n<4&&tok(p,t,40)){ if(!parse_len(t,v[n],fs)) return; n++; }
  if(!n) return; if(n==1){ v[1]=v[2]=v[3]=v[0]; } else if(n==2){ v[2]=v[0]; v[3]=v[1]; } else if(n==3) v[3]=v[1];
  a[0]=v[0]; a[1]=v[1]; a[2]=v[2]; a[3]=v[3]; }
static int bwidth(cs t,bool& ok){ ok=true; if(ieq(t,"thin")) return 1; if(ieq(t,"medium")) return 3; if(ieq(t,"thick")) return 5; L l; if(parse_len(t,l,16)&&l.u==1) return l.v; ok=false; return 0; }
static bool is_bstyle(cs t){ return ieq(t,"solid")||ieq(t,"dashed")||ieq(t,"dotted")||ieq(t,"double")||ieq(t,"groove")||ieq(t,"ridge")||ieq(t,"inset")||ieq(t,"outset"); }
static void border_short(Style* s,cs val,int which){      // which: 0 all, 1 top, 2 right, 3 bottom, 4 left
  char t[64]; cs p=val; int w=3; bool none=false; Col c=s->color; bool hc=false;
  while(tok(p,t,64)){ bool ok; int b=bwidth(t,ok); if(ok){ w=b; continue; } if(ieq(t,"none")||ieq(t,"hidden")){ none=true; continue; } if(is_bstyle(t)) continue; Col cc; if(parse_color(t,cc,s->color)){ c=cc; hc=true; } }
  if(none) w=0; (void)hc; if(which==0||which==1) s->bt=w; if(which==0||which==2) s->brt=w; if(which==0||which==3) s->bb=w; if(which==0||which==4) s->bl=w; if(w) s->bcol=c; }
static void first_color_in(cs v,Col& out,Col cur){ char t[160]; cs p=v; while(tok(p,t,160)){ if(istarts(t,"linear-gradient")||istarts(t,"radial-gradient")){ cs q=t; while(*q&&*q!='(') q++; if(*q) q++; char u[64]; int n=0;
      while(*q){ if(*q==','||isws(*q)||*q==')'){ if(n){ u[n]=0; Col c; if(parse_color(u,c,cur)&&(c>>24)>0){ out=c; return; } n=0; } if(*q==')'&&false) break; q++; continue; }
        if(*q=='('){ while(*q&&*q!=')'&&n<62) u[n++]=*q++; if(*q==')'&&n<63) u[n++]=*q++; continue; } if(n<62) u[n++]=*q; q++; } continue; }
    if(istarts(t,"url(")) continue; Col c; if(parse_color(t,c,cur)){ out=c; return; } } }
static void apply(Style* s,int prop,cs val,const Style* par){
  char buf[400]; val=subst(val,buf,400); L l; char t[64]; cs p=val; int fs=s->fs;
  switch(prop){
  case P_DISPLAY:
    if(ieq(val,"none")) s->disp=D_NONE; else if(ieq(val,"block")||ieq(val,"flow-root")||ieq(val,"contents")||ieq(val,"table-caption")) s->disp=D_BLOCK; else if(ieq(val,"inline")) s->disp=D_INLINE;
    else if(ieq(val,"inline-block")) s->disp=D_INLINE_BLOCK; else if(ieq(val,"flex")) s->disp=D_FLEX; else if(ieq(val,"inline-flex")) s->disp=D_INLINE_FLEX; else if(ieq(val,"grid")||ieq(val,"inline-grid")) s->disp=D_GRID;
    else if(ieq(val,"list-item")) s->disp=D_LISTITEM; else if(ieq(val,"table")||ieq(val,"inline-table")) s->disp=D_TABLE; else if(ieq(val,"table-row")) s->disp=D_TROW; else if(ieq(val,"table-cell")) s->disp=D_TCELL;
    else if(istarts(val,"table-")) s->disp=D_NONE; break;
  case P_COLOR: { Col c; if(parse_color(val,c,s->color)) s->color=c; else if(ieq(val,"inherit")&&par) s->color=par->color; break; }
  case P_BGCOLOR: { Col c; if(parse_color(val,c,s->color)) s->bg=c; break; }
  case P_BG: { if(ieq(val,"none")){ s->bg=0; break; } Col c=0; bool got=false; while(tok(p,t,64)){ Col cc; if(istarts(t,"url(")||istarts(t,"linear")||istarts(t,"radial")) continue; if(parse_color(t,cc,s->color)){ c=cc; got=true; } }
      if(got) s->bg=c; else { Col g=0; first_color_in(val,g,s->color); if(g) s->bg=g; } break; }
  case P_FONTSIZE: { int k=fs_keyword(val,par?par->fs:16); if(k){ s->fs=k*zoom/100; break; } if(parse_len(val,l,par?par->fs:16)){ if(l.u==1) s->fs=l.v; else if(l.u==2) s->fs=(par?par->fs:16)*l.v/1000; if(s->fs<6) s->fs=6; if(s->fs>200) s->fs=200; } break; }
  case P_FONT: { while(tok(p,t,64)){ if(ieq(t,"bold")||ieq(t,"bolder")||(isdig(t[0])&&t[1]&&t[2]&&!t[3]&&atoi_(t)>=600)) s->bold=1; else if(ieq(t,"normal")||ieq(t,"lighter")) { }
      else if(ieq(t,"italic")||ieq(t,"oblique")) s->ital=1; else if(isdig(t[0])||t[0]=='.'){ char sz[32]; int n=0; while(t[n]&&t[n]!='/'&&n<31){ sz[n]=t[n]; n++; } sz[n]=0; L z; if(parse_len(sz,z,par?par->fs:16)){ if(z.u==1) s->fs=z.v; else if(z.u==2) s->fs=(par?par->fs:16)*z.v/1000; }
        if(t[n]=='/'){ L h; if(parse_len(t+n+1,h,s->fs)){ if(h.u==1) s->lhpx=h.v; else if(h.u==2) s->lhmul=h.v; else {} } else { int m; cs q=t+n+1; if(num_(q,m)) s->lhmul=m; } } }
      else if(fs_keyword(t,16)){ s->fs=fs_keyword(t,par?par->fs:16)*zoom/100; } else if(strstr_(t,"mono")||strstr_(t,"courier")||strstr_(t,"consolas")||strstr_(t,"menlo")) s->mono=1; } break; }
  case P_FWEIGHT: s->bold=ieq(val,"bold")||ieq(val,"bolder")||(isdig(val[0])&&atoi_(val)>=600); break;
  case P_FSTYLE: s->ital=ieq(val,"italic")||ieq(val,"oblique"); break;
  case P_FFAMILY: { bool m=strstr_(val,"mono")||strstr_(val,"courier")||strstr_(val,"consolas")||strstr_(val,"menlo"); if(m) s->mono=1; else if(strstr_(val,"sans")||strstr_(val,"serif")||strstr_(val,"arial")||strstr_(val,"helvet")||strstr_(val,"system")||strstr_(val,"inter")||strstr_(val,"segoe")) s->mono=0; break; }
  case P_TALIGN: if(ieq(val,"center")) s->align=1; else if(ieq(val,"right")||ieq(val,"end")) s->align=2; else if(ieq(val,"left")||ieq(val,"start")||ieq(val,"justify")) s->align=0; break;
  case P_TDECOR: s->ul=strstr_(val,"underline")!=0; s->strike=strstr_(val,"line-through")!=0; break;
  case P_MARGIN: { L a[4]={s->mt,s->mr,s->mb,s->ml}; set4(a,val,fs); s->mt=a[0]; s->mr=a[1]; s->mb=a[2]; s->ml=a[3]; break; }
  case P_MT: if(parse_len(val,l,fs)) s->mt=l; break; case P_MR: if(parse_len(val,l,fs)) s->mr=l; break; case P_MB: if(parse_len(val,l,fs)) s->mb=l; break; case P_ML: if(parse_len(val,l,fs)) s->ml=l; break;
  case P_PADDING: { L a[4]={s->pt,s->pr,s->pb,s->pl}; set4(a,val,fs); s->pt=a[0]; s->pr=a[1]; s->pb=a[2]; s->pl=a[3]; break; }
  case P_PT: if(parse_len(val,l,fs)) s->pt=l; break; case P_PR: if(parse_len(val,l,fs)) s->pr=l; break; case P_PB: if(parse_len(val,l,fs)) s->pb=l; break; case P_PL: if(parse_len(val,l,fs)) s->pl=l; break;
  case P_BORDER: border_short(s,val,0); break; case P_BORDERT: border_short(s,val,1); break; case P_BORDERR: border_short(s,val,2); break; case P_BORDERB: border_short(s,val,3); break; case P_BORDERL: border_short(s,val,4); break;
  case P_BWIDTH: { L a[4]={Lpx(s->bt),Lpx(s->brt),Lpx(s->bb),Lpx(s->bl)}; char u[40]; cs q=val; L v[4]; int n=0; while(n<4&&tok(q,u,40)){ bool ok; int b=bwidth(u,ok); if(!ok) return; v[n++]=Lpx(b); }
      if(n){ if(n==1){ v[1]=v[2]=v[3]=v[0]; } else if(n==2){ v[2]=v[0]; v[3]=v[1]; } else if(n==3) v[3]=v[1]; s->bt=v[0].v; s->brt=v[1].v; s->bb=v[2].v; s->bl=v[3].v; } (void)a; break; }
  case P_BTW: { bool ok; int b=bwidth(val,ok); if(ok) s->bt=b; break; } case P_BRW: { bool ok; int b=bwidth(val,ok); if(ok) s->brt=b; break; }
  case P_BBW: { bool ok; int b=bwidth(val,ok); if(ok) s->bb=b; break; } case P_BLW: { bool ok; int b=bwidth(val,ok); if(ok) s->bl=b; break; }
  case P_BCOLOR: { Col c; if(tok(p,t,64)&&parse_color(t,c,s->color)) s->bcol=c; break; }
  case P_BSTYLE: if(ieq(val,"none")||ieq(val,"hidden")) s->bt=s->brt=s->bb=s->bl=0; break;
  case P_RADIUS: { if(tok(p,t,64)){ if(parse_len(t,l,fs)){ s->radius=l.u==2?(l.v>=400?999:l.v/20):l.v; } } break; }
  case P_WIDTH: if(parse_len(val,l,fs)) s->w=l; else if(ieq(val,"fit-content")||ieq(val,"max-content")||ieq(val,"min-content")) s->w={0,0}; break;
  case P_HEIGHT: if(parse_len(val,l,fs)) s->h=l; break; case P_MINW: if(parse_len(val,l,fs)) s->minw=l; break;
  case P_MAXW: if(parse_len(val,l,fs)) s->maxw=l; else if(ieq(val,"none")) s->maxw={0,0}; break; case P_MINH: if(parse_len(val,l,fs)) s->minh=l; break;
  case P_LH: { if(ieq(val,"normal")){ s->lhpx=0; s->lhmul=0; break; } int m; cs q=val; if(num_(q,m)&&(!*q||isws(*q))){ s->lhmul=m; s->lhpx=0; } else if(parse_len(val,l,fs)){ if(l.u==1){ s->lhpx=l.v; s->lhmul=0; } else if(l.u==2){ s->lhmul=l.v*10/10; s->lhpx=0; } } break; }
  case P_FDIR: s->fdir=strstr_(val,"column")!=0; break; case P_FWRAP: s->fwrap=ieq(val,"wrap")||ieq(val,"wrap-reverse"); break;
  case P_FFLOW: s->fdir=strstr_(val,"column")!=0; s->fwrap=strstr_(val,"wrap")&&!strstr_(val,"nowrap"); break;
  case P_JC: s->jc=ieq(val,"center")?1:(ieq(val,"flex-end")||ieq(val,"end")||ieq(val,"right"))?2:ieq(val,"space-between")?3:ieq(val,"space-around")?4:ieq(val,"space-evenly")?5:0; break;
  case P_AI: s->ai=ieq(val,"center")?2:(ieq(val,"flex-end")||ieq(val,"end"))?3:(ieq(val,"flex-start")||ieq(val,"start")||ieq(val,"baseline"))?1:0; break;
  case P_GAP: { L a,b; if(tok(p,t,64)&&parse_len(t,a,fs)){ b=a; if(tok(p,t,64)) parse_len(t,b,fs); if(a.u==1) s->rgap=a.v; if(b.u==1) s->cgap=b.v; } break; }
  case P_RGAP: if(parse_len(val,l,fs)&&l.u==1) s->rgap=l.v; break; case P_CGAP: if(parse_len(val,l,fs)&&l.u==1) s->cgap=l.v; break;
  case P_FLEX: { if(ieq(val,"none")){ s->grow=0; s->shrink=0; s->basis={0,0}; break; } if(ieq(val,"auto")){ s->grow=1; s->shrink=1; s->basis={0,0}; break; }
      int k=0; while(tok(p,t,64)){ int m; cs q=t; if(num_(q,m)&&(!*q)){ if(k==0){ s->grow=m/1000; s->shrink=1; s->basis={0,2}; k=1; } else if(k==1){ s->shrink=m/1000; k=2; } else { s->basis=Lpx(m/1000); } } else if(parse_len(t,l,fs)) s->basis=l; } break; }
  case P_GROW: { int m; cs q=val; if(num_(q,m)) s->grow=m/1000; break; } case P_SHRINK: { int m; cs q=val; if(num_(q,m)) s->shrink=m/1000; break; } case P_BASIS: if(parse_len(val,l,fs)) s->basis=l; break;
  case P_WS: s->ws=ieq(val,"nowrap")?1:(ieq(val,"pre")||ieq(val,"pre-wrap")||ieq(val,"break-spaces"))?2:ieq(val,"pre-line")?3:0; break;
  case P_TT: s->tt=ieq(val,"uppercase")?1:ieq(val,"lowercase")?2:ieq(val,"capitalize")?3:0; break;
  case P_LISTSTYLE: s->list=strstr_(val,"none")?0:strstr_(val,"decimal")?2:strstr_(val,"circle")?3:strstr_(val,"square")?4:1; break;
  case P_VIS: s->vis=!ieq(val,"visible"); break; case P_OPACITY: { int m; cs q=val; if(num_(q,m)&&m==0) s->vis=1; break; }
  case P_BOXSIZE: s->bsz=ieq(val,"border-box"); break;
  case P_FLOAT: if(!ieq(val,"none")&&(s->disp==D_BLOCK||s->disp==D_INLINE)) s->disp=D_INLINE_BLOCK; break;
  case P_VALIGN: s->valign=ieq(val,"middle")?1:(ieq(val,"top")||ieq(val,"text-top"))?2:(ieq(val,"bottom")||ieq(val,"text-bottom"))?3:0; break;
  case P_GTC: { int n=0; cs q=val; if(istarts(q,"repeat(")){ q+=7; n=atoi_(q); } else { char u[48]; cs r=q; while(tok(r,u,48)) n++; } s->cols=n>12?12:n; break; }
  case P_OVERFLOW: s->ovf=ieq(val,"hidden")||ieq(val,"clip"); break; case P_CLIP: s->clip=istarts(val,"rect(")||istarts(val,"inset(50"); break;
  default: break; }
}

// ---- selectors
static bool idch(char c){ return isal(c)||isdig(c)||c=='-'||c=='_'||(u8)c>=128; }
static cs ident(cs& p,cs end){ cs s=p; while(p<end&&(idch(*p)||*p=='\\')) { if(*p=='\\'&&p+1<end) p++; p++; } return astr(s,(int)(p-s)); }
static Simple* parse_compound(cs& p,cs end,bool& bad){
  Simple* s=(Simple*)aal(sizeof(Simple)); if(!s){ bad=true; return 0; }
  bool any=false;
  while(p<end){ char c=*p;
    if(c=='*'){ p++; any=true; }
    else if(idch(c)){ cs nm=ident(p,end); int tg=TG_OTHER; for(const TagInfo* t=TAGS;t->n;t++) if(ieq(t->n,nm)){ tg=t->id; break; } s->tag=tg; s->name=nm; any=true; }
    else if(c=='#'){ p++; s->id=ident(p,end); any=true; }
    else if(c=='.'){ p++; cs nm=ident(p,end); if(s->nc<4) s->cls[s->nc++]=nm; any=true; }
    else if(c=='['){ p++; skipws(p); cs k=ident(p,end); skipws(p); u8 op=0; cs v="";
      if(p<end&&*p!=']'){ if(*p=='=') { op=1; p++; } else if(p+1<end&&p[1]=='='){ op=*p=='~'?2:*p=='^'?3:*p=='$'?4:*p=='*'?5:*p=='|'?1:6; p+=2; } skipws(p);
        if(p<end&&(*p=='"'||*p=='\'')){ char q=*p++; cs b=p; while(p<end&&*p!=q) p++; v=astr(b,(int)(p-b)); if(p<end) p++; } else { cs b=p; while(p<end&&*p!=']'&&!isws(*p)) p++; v=astr(b,(int)(p-b)); }
        while(p<end&&*p!=']') p++; }
      if(p<end) p++; if(s->na<3){ s->ak[s->na]=k; s->av[s->na]=v; s->aop[s->na]=op; s->na++; } any=true; }
    else if(c==':'){ p++; bool dbl=p<end&&*p==':'; if(dbl) p++; cs nm=ident(p,end); any=true;
      if(dbl||ieq(nm,"before")||ieq(nm,"after")||ieq(nm,"first-line")||ieq(nm,"first-letter")){ s->never=1; if(p<end&&*p=='(') { int d=0; while(p<end){ if(*p=='(') d++; if(*p==')'){ d--; if(!d){ p++; break; } } p++; } } continue; }
      if(ieq(nm,"first-child")) s->pseudo=1; else if(ieq(nm,"last-child")) s->pseudo=2; else if(ieq(nm,"only-child")) s->pseudo=3; else if(ieq(nm,"root")) s->pseudo=4; else if(ieq(nm,"empty")) s->pseudo=5;
      else if(ieq(nm,"link")||ieq(nm,"any-link")) s->pseudo=6; else if(ieq(nm,"nth-child")||ieq(nm,"nth-of-type")||ieq(nm,"nth-last-child")){ s->pseudo=7; p++; cs b=p; int d=1; while(p<end&&d>0){ if(*p=='(') d++; if(*p==')') d--; if(d>0) p++; }
        if(ieq(nm,"nth-last-child")) s->pseudo=8;
        char t[24]; int n=0; for(cs q=b;q<p&&n<23;q++) if(!isws(*q)) t[n++]=lc(*q); t[n]=0; if(p<end) p++;
        if(!str_eq(t,"odd")&&!str_eq(t,"even")){ int a=0,bb=0; cs q=t; bool hasn=false; int sg=1; if(*q=='-'){ sg=-1; q++; } else if(*q=='+') q++; int v=0; bool hv=false; while(isdig(*q)){ v=v*10+*q-'0'; q++; hv=true; }
          if(*q=='n'){ hasn=true; a=(hv?v:1)*sg; q++; int sg2=1; if(*q=='-'){ sg2=-1; q++; } else if(*q=='+') q++; int w=0; while(isdig(*q)){ w=w*10+*q-'0'; q++; } bb=w*sg2; } else bb=v*sg; (void)hasn; s->pn=a; s->pm=bb; }
        else { s->pn=2; s->pm=t[0]=='o'?1:0; } }
      else if(ieq(nm,"not")){ p++; cs b=p; int d=1; while(p<end&&d>0){ if(*p=='(') d++; if(*p==')') d--; if(d>0) p++; } cs ie=p; if(p<end) p++; cs q=b; bool bd=false; s->neg=parse_compound(q,ie,bd); if(bd||!s->neg) s->never=1; }
      else if(ieq(nm,"is")||ieq(nm,"where")||ieq(nm,"matches")){ p++; cs b=p; int d=1; while(p<end&&d>0){ if(*p=='(') d++; if(*p==')') d--; if(d>0) p++; } cs ie=p; if(p<end) p++; cs q=b; bool bd=false; Simple* in=parse_compound(q,ie,bd); if(!bd&&in){ if(in->tag) { s->tag=in->tag; s->name=in->name; } if(in->id) s->id=in->id; for(int i=0;i<in->nc&&s->nc<4;i++) s->cls[s->nc++]=in->cls[i]; } }
      else s->never=1; }
    else break; }
  if(!any) bad=true; return s; }
static Simple* parse_selector(cs b,cs e,u32& spec){            // right-to-left chain
  spec=0; cs p=b; skipws(p); Simple* prev=0; char comb=0; bool bad=false;
  while(p<e){ skipws(p); if(p>=e) break;
    if(*p=='>'||*p=='+'||*p=='~'){ comb=*p; p++; skipws(p); }
    bool bd=false; Simple* s=parse_compound(p,e,bd); if(bd||!s) return 0; s->prev=prev; s->comb=prev?(comb?comb:' '):0; prev=s; comb=0;
    spec+=(s->id?1u<<16:0)+((u32)(s->nc+s->na+(s->pseudo?1:0))<<8)+(s->tag?1:0); if(s->never) bad=true;
    cs q=p; skipws(q); if(q>=e) break; if(*q=='>'||*q=='+'||*q=='~') { comb=*q; p=q+1; } else { comb=' '; p=q; } }
  return bad?0:prev; }
static void add_rule(Simple* sel,u32 spec,Decl* d,int nd){
  Rule* r=(Rule*)aal(sizeof(Rule)); if(!r) return; r->sel=sel; r->spec=spec; r->order=rule_order++; r->d=d; r->nd=nd; r->ua=css_ua;
  Rule** head; if(sel->id) head=&bk[hash_s(sel->id)&127]; else if(sel->nc) head=&bk[hash_s(sel->cls[0])&127];
  else if(sel->tag&&sel->tag!=TG_OTHER) head=&bk[(1000+sel->tag*7919u)&127]; else if(sel->tag) head=&bk[hash_s(sel->name)&127]; else head=&uni;
  r->nx=*head; *head=r; }
// ---- media queries
static bool media_feature(cs b,cs e){
  char name[32]; int n=0; cs p=b; skipws(p); while(p<e&&(idch(*p))&&n<31) name[n++]=lc(*p++); name[n]=0; skipws(p);
  if(p>=e) return true;
  if(*p=='<'||*p=='>'){ bool le=*p=='<'; p++; bool eq=p<e&&*p=='='; if(eq) p++; L v; if(!parse_len(p,v,16)) return true; int w=ieq(name,"width")?vw_dp:vh_dp; return le?(eq?w<=v.v:w<v.v):(eq?w>=v.v:w>v.v); }
  if(*p!=':') return true; p++; skipws(p); char val[32]; int k=0; while(p<e&&k<31) val[k++]=*p++; val[k]=0; while(k>0&&isws(val[k-1])) val[--k]=0;
  L v; bool isl=parse_len(val,v,16);
  if(ieq(name,"min-width")) return isl&&vw_dp>=v.v; if(ieq(name,"max-width")) return isl&&vw_dp<=v.v; if(ieq(name,"min-height")) return isl&&vh_dp>=v.v; if(ieq(name,"max-height")) return isl&&vh_dp<=v.v;
  if(ieq(name,"width")) return isl&&vw_dp==v.v; if(ieq(name,"orientation")) return ieq(val,"portrait")==(vh_dp>=vw_dp);
  if(ieq(name,"prefers-color-scheme")) return ieq(val,"light"); if(ieq(name,"prefers-reduced-motion")) return ieq(val,"no-preference");
  if(ieq(name,"hover")||ieq(name,"any-hover")||ieq(name,"pointer")||ieq(name,"any-pointer")) return !ieq(val,"none")&&!ieq(val,"coarse")?true:ieq(val,"coarse");
  if(istarts(name,"min-resolution")||istarts(name,"-webkit-min-device-pixel-ratio")) { int m; cs q=val; return num_(q,m)&&m<=1000; }
  if(istarts(name,"max-resolution")||istarts(name,"-webkit-max-device-pixel-ratio")) return true;
  return true; }
static bool media_ok(cs b,cs e){
  while(b<e){ cs c=b; int d=0; while(c<e&&(*c!=','||d)){ if(*c=='(') d++; if(*c==')') d--; c++; }
    cs p=b; bool ok=true, neg=false; while(p<c){ skipws(p); if(p>=c) break;
      if(*p=='('){ int dd=1; cs q=p+1; while(q<c&&dd>0){ if(*q=='(') dd++; if(*q==')') dd--; q++; } if(!media_feature(p+1,q-1)) ok=false; p=q; }
      else { cs q=p; while(q<c&&!isws(*q)&&*q!='(') q++; int n=(int)(q-p); char w[16]; int m=n>15?15:n; for(int i=0;i<m;i++) w[i]=lc(p[i]); w[m]=0;
        if(str_eq(w,"not")) neg=true; else if(str_eq(w,"print")||str_eq(w,"speech")) ok=false; p=q; if(q<c&&*q=='(') continue; } }
    if(neg) ok=!ok; if(ok) return true; b=c+1; }
  return false; }
// ---- stylesheet parser
static void parse_decls(cs b,cs e,Decl* out,int& nd,int cap,bool varsToo){
  cs p=b; nd=0;
  while(p<e){ skipws(p); if(p>=e) break; cs ns=p; while(p<e&&*p!=':'&&*p!=';') p++; if(p>=e||*p==';'){ p++; continue; } cs ne=p; while(ne>ns&&isws(ne[-1])) ne--; p++;
    cs vs=p; int d=0; char q=0; while(p<e&&(d>0||q||*p!=';')){ char c=*p; if(q){ if(c==q) q=0; } else if(c=='"'||c=='\'') q=c; else if(c=='(') d++; else if(c==')') d--; p++; }
    cs ve=p; if(p<e) p++; while(vs<ve&&isws(*vs)) vs++; while(ve>vs&&isws(ve[-1])) ve--;
    bool imp=false; if(ve-vs>=10){ cs t=ve-10; while(t>vs&&isws(t[-1])) t--; }
    { cs q2=ve; while(q2>vs&&q2[-1]!='!') q2--; if(q2>vs&&istarts(q2,"important")){ imp=true; ve=q2-1; while(ve>vs&&isws(ve[-1])) ve--; } }
    int nl=(int)(ne-ns); if(nl>2&&ns[0]=='-'&&ns[1]=='-'){ var_set(ns,nl,astr(vs,(int)(ve-vs))); continue; }
    int id=0; for(const PN* pn=PNAMES;pn->n;pn++){ cs a=pn->n; int L2=0; while(a[L2]) L2++; if(L2==nl){ bool m=true; for(int i=0;i<nl;i++) if(lc(ns[i])!=a[i]){ m=false; break; } if(m){ id=pn->id; break; } } }
    if(!id||nd>=cap) continue; out[nd].prop=id; out[nd].imp=imp; out[nd].val=astr(vs,(int)(ve-vs)); nd++; }
  (void)varsToo; }
static cs skip_block(cs p,cs e){ int d=0; while(p<e){ if(*p=='{') d++; else if(*p=='}'){ d--; if(d<=0) return p+1; } p++; } return e; }
static void parse_css(cs p,cs e,int depth){
  while(p<e){ skipws(p); if(p>=e) break;
    if(p+1<e&&p[0]=='/'&&p[1]=='*'){ p+=2; while(p+1<e&&!(p[0]=='*'&&p[1]=='/')) p++; p+=2; continue; }
    if(p[0]=='<'&&p[1]=='!'){ p+=4; continue; } if(p[0]=='-'&&p[1]=='-'&&p[2]=='>'){ p+=3; continue; }
    if(*p=='}'){ p++; continue; }
    if(*p=='@'){ cs s=p+1; cs nm=s; while(p<e&&*p!='{'&&*p!=';') p++; cs pre=p; int nl=0; while(nm+nl<pre&&idch(nm[nl])) nl++;
      if(p>=e) return; if(*p==';'){ p++; continue; }
      cs bs=p+1, be=skip_block(p,e); cs inner_end=be>bs?be-1:be;
      bool media=nl==5&&istarts(nm,"media"), sup=nl==8&&istarts(nm,"supports"), lay=nl==5&&istarts(nm,"layer"), cont=nl==9&&istarts(nm,"container");
      if(depth<4&&((media&&media_ok(nm+5,pre))||sup||lay)) parse_css(bs,inner_end,depth+1); (void)cont; p=be; continue; }
    cs sb=p; while(p<e&&*p!='{') p++; if(p>=e) return; cs se=p; cs bs=p+1; cs be=skip_block(p,e); cs ie=be>bs?be-1:be; p=be;
    Decl tmp[40]; int nd; parse_decls(bs,ie,tmp,nd,40,true); if(!nd) continue;
    Decl* d=(Decl*)aal(sizeof(Decl)*nd); if(!d) return; memcpy(d,tmp,sizeof(Decl)*nd);
    cs q=sb; while(q<se){ cs c=q; int dp=0; while(c<se&&(*c!=','||dp)){ if(*c=='('||*c=='[') dp++; if(*c==')'||*c==']') dp--; c++; }
      u32 spec; Simple* sel=parse_selector(q,c,spec); if(sel) add_rule(sel,spec,d,nd); q=c+1; } }
}
// ---- matching
static bool has_cls(cs cl,cs t){ if(!cl) return false; int n=0; while(t[n]) n++; for(cs p=cl;*p;){ while(isws(*p)) p++; cs s=p; while(*p&&!isws(*p)) p++; if((int)(p-s)==n){ bool m=true; for(int i=0;i<n;i++) if(s[i]!=t[i]){ m=false; break; } if(m) return true; } } return false; }
static Node* prev_el(Node* n){ Node* l=0; for(Node* c=n->par?n->par->fc:0;c&&c!=n;c=c->nx) if(c->type==N_ELEM) l=c; return l; }
static bool match_simple(Simple* s,Node* n){
  if(n->type!=N_ELEM) return false;
  if(s->tag&&!(n->tag==s->tag&&(s->tag!=TG_OTHER||ieq(n->name,s->name)))) return false;
  if(s->id){ cs v=attr(n,"id"); if(!v||!str_eq(v,s->id)) return false; }
  if(s->nc){ cs c=attr(n,"class"); for(int i=0;i<s->nc;i++) if(!has_cls(c,s->cls[i])) return false; }
  for(int i=0;i<s->na;i++){ cs v=attr(n,s->ak[i]); if(!v) return false; cs w=s->av[i]; int wl=0; while(w[wl]) wl++; int vl=0; while(v[vl]) vl++;
    switch(s->aop[i]){ case 1: if(!str_eq(v,w)) return false; break; case 2: if(!has_cls(v,w)) return false; break; case 3: if(!istarts(v,w)) return false; break;
      case 4: if(wl>vl||!ieq(v+vl-wl,w)) return false; break; case 5: if(!wl||!strstr_(v,w)) return false; break; default: break; } }
  switch(s->pseudo){
    case 1: { for(Node* c=n->par?n->par->fc:0;c;c=c->nx) if(c->type==N_ELEM) return c==n; return false; }
    case 2: { Node* last=0; for(Node* c=n->par?n->par->fc:0;c;c=c->nx) if(c->type==N_ELEM) last=c; return last==n; }
    case 3: { int k=0; for(Node* c=n->par?n->par->fc:0;c;c=c->nx) if(c->type==N_ELEM) k++; return k==1; }
    case 4: return n==root; case 5: return !n->fc; case 6: return n->tag==TG_A&&attr(n,"href")!=0;
    case 7: case 8: { int idx=1; if(s->pseudo==7){ for(Node* c=n->par?n->par->fc:0;c&&c!=n;c=c->nx) if(c->type==N_ELEM) idx++; } else { for(Node* c=n->nx;c;c=c->nx) if(c->type==N_ELEM) idx++; }
      int a=s->pn,b=s->pm; if(a==0) return idx==b; int d=idx-b; return (d%a==0)&&(d/a>=0); }
    default: break; }
  if(s->neg&&match_simple(s->neg,n)) return false;
  return true; }
static bool match_chain(Simple* s,Node* n){
  if(!match_simple(s,n)) return false; if(!s->prev) return true;
  switch(s->comb){ case '>': return n->par&&match_chain(s->prev,n->par);
    case '+': { Node* p=prev_el(n); return p&&match_chain(s->prev,p); }
    case '~': { for(Node* c=n->par?n->par->fc:0;c&&c!=n;c=c->nx) if(c->type==N_ELEM&&match_chain(s->prev,c)) return true; return false; }
    default: for(Node* a=n->par;a;a=a->par) if(match_chain(s->prev,a)) return true; return false; } }

// ---- cascade
static const char UA_CSS[]=
"html,body,div,p,h1,h2,h3,h4,h5,h6,ul,ol,dl,dt,dd,form,blockquote,pre,hr,section,article,nav,header,footer,main,aside,figure,figcaption,fieldset,legend,address,details,summary,center,caption,menu,dir,noscript,hgroup,search{display:block}"
"li{display:list-item}table{display:table}thead,tbody,tfoot{display:table-row-group}tr{display:table-row}td,th{display:table-cell}"
"head,title,meta,link,style,script,base,template,area,param,source,track,svg,option,optgroup,datalist,noembed,iframe,object,canvas,audio,video,embed,dialog,map,picture>source{display:none}"
"img,input,button,select,textarea{display:inline-block}"
"body{margin:8px}h1{font-size:2em;margin:.67em 0;font-weight:bold}h2{font-size:1.5em;margin:.83em 0;font-weight:bold}h3{font-size:1.17em;margin:1em 0;font-weight:bold}h4{margin:1.33em 0;font-weight:bold}"
"h5{font-size:.83em;margin:1.67em 0;font-weight:bold}h6{font-size:.67em;margin:2.33em 0;font-weight:bold}p{margin:1em 0}ul,ol,menu{margin:1em 0;padding-left:40px}ul ul,ol ol,ul ol,ol ul{margin:0}"
"ul{list-style:disc}ol{list-style:decimal}dl{margin:1em 0}dd{margin-left:40px}blockquote{margin:1em 40px}figure{margin:1em 40px}pre{margin:1em 0;white-space:pre;font-family:monospace;font-size:13px}"
"code,kbd,samp,tt{font-family:monospace;font-size:13px}b,strong,th{font-weight:bold}i,em,cite,var,dfn,address{font-style:italic}u,ins{text-decoration:underline}s,strike,del{text-decoration:line-through}"
"a[href]{color:#0000ee;text-decoration:underline}small{font-size:.83em}big{font-size:1.17em}sub,sup{font-size:.75em}mark{background:#ffff00}center{text-align:center}"
"hr{margin:8px 0;border-top:1px solid #9a9a9a;height:1px}table{border-spacing:2px}td,th{padding:1px}th{text-align:center}caption{text-align:center}"
"button{padding:6px 14px;background:#efefef;border:1px solid #767676;border-radius:6px;text-align:center;color:#000}fieldset{margin:0 2px;padding:6px 12px;border:1px solid #999}legend{padding:0 2px}summary{font-weight:bold}[hidden]{display:none}";
static Rule* cand[96]; static int ncand;
static void collect(Rule* r,Node* n){ for(;r&&ncand<96;r=r->nx) if(match_chain(r->sel,n)) cand[ncand++]=r; }
static bool rule_before(Rule* a,Rule* b){ if(a->ua!=b->ua) return a->ua>b->ua; if(a->spec!=b->spec) return a->spec<b->spec; return a->order<b->order; }
static void style_defaults(Style* s,const Style* par){
  if(par){ s->color=par->color; s->fs=par->fs; s->bold=par->bold; s->ital=par->ital; s->ul=par->ul; s->strike=par->strike; s->align=par->align; s->lhpx=par->lhpx; s->lhmul=par->lhmul; s->ws=par->ws; s->tt=par->tt; s->list=par->list; s->vis=par->vis; s->mono=par->mono; }
  else { s->color=0xFF000000; s->fs=16*zoom/100; s->lhmul=0; s->list=1; }
  s->disp=D_INLINE; s->bg=0; s->bcol=0xFF000000;
  s->mt=s->mr=s->mb=s->ml=Lpx(0); s->pt=s->pr=s->pb=s->pl=Lpx(0); }
static void apply_presentational(Node* n,Style* s,const Style* par){
  cs v;
  if((v=attr(n,"bgcolor"))){ Col c; if(parse_color(v,c,s->color)) s->bg=c; }
  if((v=attr(n,"align"))){ if(ieq(v,"center")){ s->align=1; if(n->tag==TG_TABLE||n->tag==TG_IMG||n->tag==TG_DIV){ s->ml={0,0}; s->mr={0,0}; } } else if(ieq(v,"right")) s->align=2; else if(ieq(v,"left")) s->align=0; }
  if(n->tag==TG_FONT){ if((v=attr(n,"color"))){ Col c; if(parse_color(v,c,s->color)) s->color=c; } if((v=attr(n,"size"))){ int k=atoi_(v); static const int FS[8]={13,10,13,16,18,24,32,48}; if(k>=0&&k<8) s->fs=FS[k]*zoom/100; } }
  if(n->tag==TG_IMG||n->tag==TG_TABLE||n->tag==TG_TD||n->tag==TG_TH||n->tag==TG_INPUT){
    if((v=attr(n,"width"))){ L l; if(parse_len(v,l,16)){ if(l.u==1) l.v=l.v*zoom/100; s->w=l; } }
    if((v=attr(n,"height"))){ L l; if(parse_len(v,l,16)){ if(l.u==1) l.v=l.v*zoom/100; s->h=l; } } }
  if(n->tag==TG_TD||n->tag==TG_TH||n->tag==TG_TABLE){ Node* t=n; while(t&&t->tag!=TG_TABLE) t=t->par;
    if(t){ if(n->tag!=TG_TABLE&&(v=attr(t,"cellpadding"))){ int p=atoi_(v)*zoom/100; s->pt=s->pr=s->pb=s->pl=Lpx(p); }
      if((v=attr(t,"border"))&&atoi_(v)>0){ int b=1; if(n->tag==TG_TABLE){ s->bt=s->brt=s->bb=s->bl=atoi_(v)>0?1:0; s->bcol=0xFF808080; } else { s->bt=s->brt=s->bb=s->bl=b; s->bcol=0xFFA0A0A0; } } }
    if((v=attr(n,"valign"))) s->valign=ieq(v,"top")?2:ieq(v,"bottom")?3:1; if(attr(n,"nowrap")) s->ws=1; }
  if(n->tag==TG_TD||n->tag==TG_TH) { if(!s->valign) s->valign=1; }
  (void)par; }
static void compute_style(Node* n,const Style* par){
  if(n->type==N_TEXT){ return; }
  Style* s=(Style*)aal(sizeof(Style)); if(!s) return; n->st=s; style_defaults(s,par);
  ncand=0; collect(uni,n);
  if(n->tag!=TG_OTHER) collect(bk[(1000+n->tag*7919u)&127],n); else collect(bk[hash_s(n->name)&127],n);
  cs id=attr(n,"id"); if(id) collect(bk[hash_s(id)&127],n);
  cs cl=attr(n,"class"); if(cl){ for(cs p=cl;*p;){ while(isws(*p)) p++; cs b=p; while(*p&&!isws(*p)) p++; if(p>b) collect(bk[hash_s(b,(int)(p-b))&127],n); } }
  // drop duplicates (a rule can only sit in one bucket, but several buckets can hash equal): sort then apply
  for(int i=1;i<ncand;i++){ Rule* r=cand[i]; int j=i-1; while(j>=0&&rule_before(r,cand[j])){ cand[j+1]=cand[j]; j--; } cand[j+1]=r; }
  // font-size first (em units depend on it), then everything else
  apply_presentational(n,s,par);
  for(int pass=0;pass<2;pass++){ for(int imp=0;imp<2;imp++){ for(int i=0;i<ncand;i++){ if(i&&cand[i]==cand[i-1]) continue; Rule* r=cand[i];
        for(int k=0;k<r->nd;k++){ Decl& d=r->d[k]; if((int)d.imp!=imp) continue; bool isfs=d.prop==P_FONTSIZE||d.prop==P_FONT; if((pass==0)!=isfs) continue; apply(s,d.prop,d.val,par); } } } }
  cs sty=attr(n,"style"); if(sty){ Decl tmp[24]; int nd; cs e=sty; while(*e) e++; parse_decls(sty,e,tmp,nd,24,false);
    for(int pass=0;pass<2;pass++) for(int k=0;k<nd;k++){ bool isfs=tmp[k].prop==P_FONTSIZE||tmp[k].prop==P_FONT; if((pass==0)!=isfs) continue; apply(s,tmp[k].prop,tmp[k].val,par); } }
  if(s->disp==D_NONE) return;
  if((s->clip&&s->w.u==1&&s->w.v<=2)||(s->ovf&&s->w.u==1&&s->w.v<=2&&s->h.u==1&&s->h.v<=2)) { s->disp=D_NONE; return; }
  if(s->mono&&s->fs>13&&!(n->tag==TG_PRE||n->tag==TG_CODE)) {}
  for(Node* c=n->fc;c;c=c->nx) compute_style(c,s); }
static void compute_all(){
  nvars=0; for(int i=0;i<128;i++) bk[i]=0; uni=0; rule_order=0;
  css_ua=true; parse_css(UA_CSS,UA_CSS+sizeof UA_CSS-1,0); css_ua=false; }
static cs load_css(cs href);
static void gather_css(Node* n){
  for(;n;n=n->nx){ if(n->type!=N_ELEM) continue;
    if(n->tag==TG_STYLE){ for(Node* t=n->fc;t;t=t->nx) if(t->type==N_TEXT){ cs m=attr(n,"media"); if(!m||media_ok(m,m+str_len(m))) parse_css(t->text,t->text+t->tlen,0); } }
    else if(n->tag==TG_LINK){ cs rel=attr(n,"rel"), href=attr(n,"href"), m=attr(n,"media"); if(rel&&href&&strstr_(rel,"stylesheet")&&!strstr_(rel,"alternate")&&(!m||media_ok(m,m+str_len(m)))){ cs css=load_css(href); if(css) parse_css(css,css+str_len(css),0); } }
    if(n->fc) gather_css(n->fc); } }

// ------------------------------------------------------------------ layout
enum { K_RECT, K_BORD, K_TEXT, K_IMG, K_CTRL };
struct DI { u8 k,fs,face,r; u8 bt,brt,bb,bl; int x,y,w,h; Col c; cs s; Node* link; Node* node; };
static DI* dl; static int ndl, dlcap; static DI dummy_di; static Node* cur_link; static int page_h;
static DI* push(int k){ if(ndl>=dlcap) return &dummy_di; DI* d=&dl[ndl++]; memset(d,0,sizeof(DI)); d->k=k; d->link=cur_link; return d; }
// character widths in 1/16 dp, measured once per (size,face) with the real font
struct WC { int fs,face,ts; short w[128]; }; static WC wcs[24]; static int nwc;
static int cwid(int fs,int face,u32 cp){
  if(cp>=128){ char b[5]; int n=0; if(cp<0x800){ b[n++]=0xC0|(cp>>6); b[n++]=0x80|(cp&63); } else if(cp<0x10000){ b[n++]=0xE0|(cp>>12); b[n++]=0x80|((cp>>6)&63); b[n++]=0x80|(cp&63); } else { b[n++]=0xF0|(cp>>18); b[n++]=0x80|((cp>>12)&63); b[n++]=0x80|((cp>>6)&63); b[n++]=0x80|(cp&63); } b[n]=0; return g_measure(b,fs,face)*16; }
  WC* c=0; for(int i=0;i<nwc;i++) if(wcs[i].fs==fs&&wcs[i].face==face&&wcs[i].ts==cfg.textscale){ c=&wcs[i]; break; }
  if(!c){ if(nwc>=24) nwc=0; c=&wcs[nwc++]; c->fs=fs; c->face=face; c->ts=cfg.textscale; for(int i=0;i<128;i++) c->w[i]=-1; }
  if(c->w[cp]<0){ char b[17]; for(int i=0;i<16;i++) b[i]=cp<32?' ':(char)cp; b[16]=0; c->w[cp]=(short)g_measure(b,fs,face); }
  return c->w[cp]; }
static u32 u8dec(cs& p){ u8 c=*p++; if(c<0x80) return c; int n=c>=0xF0?3:c>=0xE0?2:c>=0xC0?1:0; u32 u=c&(0x3F>>n); while(n--&&(*p&0xC0)==0x80) u=(u<<6)|(*p++&0x3F); return u; }
static int facef(const Style* s){ return s->mono?FACE_MONO:s->bold?FACE_BOLD:FACE_UI; }
static int textw16(cs t,int n,const Style* s){ int w=0, f=facef(s); cs e=t+n; while(t<e){ u32 c=u8dec(t); w+=cwid(s->fs,f,c); } return w; }
static int line_h(const Style* s){ if(s->lhpx>0) return s->lhpx; if(s->lhmul>0) return s->fs*s->lhmul/1000; return s->fs*5/4+1; }
static int rl(const L& l,int base){ return l.u==1?l.v:l.u==2?base*l.v/1000:0; }       // resolve length (auto -> 0)
static void shift(int a,int b,int dx,int dy){ for(int i=a;i<b&&i<ndl;i++){ dl[i].x+=dx; dl[i].y+=dy; } }

struct LI { int s,e,h; u8 va; };
struct LB { int x0,w,y,x16,startDI,strut; int nli; LI li[48]; u8 align; bool space, brk; char run[400]; int runlen, run16, runx16; const Style* rs; Node* rlink; int lineno; };
static void lb_init(LB& b,int x,int y,int w,const Style* s){ b.x0=x; b.w=w; b.y=y; b.x16=0; b.startDI=ndl; b.strut=line_h(s); b.nli=0; b.align=s->align; b.space=false; b.brk=true; b.runlen=0; b.run16=0; b.rs=0; b.rlink=0; b.lineno=0; }
static void run_flush(LB& b){
  if(!b.runlen||!b.rs) { b.runlen=0; return; }
  b.run[b.runlen]=0; const Style* s=b.rs; DI* d=push(K_TEXT); d->link=b.rlink; d->s=astr(b.run,b.runlen); d->x=b.x0+(b.runx16>>4); d->y=b.y; d->w=b.run16>>4; d->h=line_h(s); d->fs=s->fs; d->c=s->color;
  d->face=(s->mono?2:s->bold?1:0)|(s->ul||b.rlink?(s->ul?4:0):0)|(s->strike?8:0); if(s->vis) d->fs=0;
  if(b.nli<48) b.li[b.nli++]={ndl-1,ndl,d->h,0}; b.runlen=0; b.run16=0; }
static void line_end(LB& b,bool force=false){
  run_flush(b); int lh=b.nli||force?b.strut:0; for(int i=0;i<b.nli;i++) if(b.li[i].h>lh) lh=b.li[i].h;
  for(int i=0;i<b.nli;i++){ LI& l=b.li[i]; int dy=l.va==1?(lh-l.h)/2:l.va==2?0:lh-l.h; if(l.va==0&&l.h<=b.strut&&false) dy=0; shift(l.s,l.e,0,dy); }
  int tw=b.x16>>4; int dx=b.align==1?(b.w-tw)/2:b.align==2?b.w-tw:0; if(dx>0&&b.nli) shift(b.startDI,ndl,dx,0);
  b.y+=lh; b.x16=0; b.startDI=ndl; b.nli=0; b.space=false; b.brk=true; b.lineno++; }
static int layout_block(Node* n,int x,int y,int cw,int& pend,int forceW=-1);
static int layout_children(Node* n,int x,int y,int w,int& pend);
static int content_w(Node* n,bool minimum);
static int outer_w(Node* n,bool minimum);
static int g_rect_idx;
static bool is_block_level(Node* c){ if(c->type!=N_ELEM||!c->st) return false; int d=c->st->disp; return d==D_BLOCK||d==D_FLEX||d==D_GRID||d==D_LISTITEM||d==D_TABLE||d==D_TROW||d==D_TCELL||d==D_TGROUP; }
static int img_size(Node* n,int avail,int& w,int& h){          // dp size of an <img>
  Style* s=n->st; Img* im=n->img; int iw=im&&im->st==2?im->w:0, ih=im&&im->st==2?im->h:0; int dpi=(int)reg(R_DPI); if(dpi<=0) dpi=320; if(iw){ iw=iw*160/dpi; ih=ih*160/dpi; }
  cs aw=attr(n,"width"), ah=attr(n,"height"); L lw=s->w, lh=s->h;
  w=lw.u?rl(lw,avail):0; h=lh.u?rl(lh,avail):0;
  if(!w&&!lw.u&&aw&&atoi_(aw)>0) w=atoi_(aw)*zoom/100; if(!h&&!lh.u&&ah&&atoi_(ah)>0) h=atoi_(ah)*zoom/100;
  if(!w&&!h){ if(iw){ w=iw; h=ih; } else { w=0; h=0; } }
  else if(w&&!h) h=iw?w*ih/(iw?iw:1):(im&&im->st==3?w/2:w*3/4);
  else if(h&&!w) w=iw?h*iw/(ih?ih:1):h*4/3;
  if(w>avail&&avail>0){ if(h) h=h*avail/w; w=avail; }
  if(s->maxw.u&&w>rl(s->maxw,avail)){ int mw=rl(s->maxw,avail); if(w) h=h*mw/w; w=mw; }
  if(!w&&!h){ w=imin(avail,64); h=48; } return w; }
static void ctrl_size(Node* n,int avail,int& w,int& h){
  cs t=attr(n,"type"); Style* s=n->st; h=30*zoom/100; w=0;
  if(n->tag==TG_TEXTAREA){ w=imin(avail,260*zoom/100); h=90*zoom/100; }
  else if(n->tag==TG_SELECT){ w=imin(avail,170*zoom/100); }
  else if(t&&(ieq(t,"checkbox")||ieq(t,"radio"))){ w=h=18*zoom/100; }
  else if(t&&(ieq(t,"submit")||ieq(t,"button")||ieq(t,"reset"))){ cs v=attr(n,"value"); if(!v) v=ieq(t,"reset")?"Reset":"Submit"; w=textw16(v,str_len(v),s)/16+28; h=imax(32*zoom/100,line_h(s)+14); }
  else { cs sz=attr(n,"size"); w=sz?atoi_(sz)*8*zoom/100+16:imin(avail,220*zoom/100); }
  if(s->w.u) w=rl(s->w,avail); if(s->h.u) h=rl(s->h,avail); if(w>avail&&avail>0) w=avail; }
static bool is_hidden_input(Node* n){ cs t=attr(n,"type"); return n->tag==TG_INPUT&&t&&(ieq(t,"hidden")||ieq(t,"image")); }

// ---- inline flow
struct Box { int ml,mr,mt,mb,pl,pr,pt,pb,bl,br,bt,bb; bool mla,mra; };
static void resolve_box(const Style* s,int cw,Box& x){
  x.mla=s->ml.u==0; x.mra=s->mr.u==0; x.ml=rl(s->ml,cw); x.mr=rl(s->mr,cw); x.mt=rl(s->mt,cw); x.mb=rl(s->mb,cw);
  x.pl=rl(s->pl,cw); x.pr=rl(s->pr,cw); x.pt=rl(s->pt,cw); x.pb=rl(s->pb,cw); x.bl=s->bl; x.br=s->brt; x.bt=s->bt; x.bb=s->bb; }
static void flow_text(LB& b,cs t,int n,const Style* s){
  int fs=s->fs, face=facef(s), sp16=cwid(fs,face,' '); bool pre=s->ws==2, nowrap=s->ws==1||pre, keepnl=s->ws==2||s->ws==3; int i=0;
  while(i<n){
    char c=t[i];
    if(keepnl&&c=='\n'){ line_end(b,true); i++; continue; }
    if(isws(c)&&!pre){ b.space=true; i++; continue; }
    char w[200]; int wl=0, j=i;
    if(pre){ while(j<n&&t[j]!='\n'&&wl<190){ if(t[j]=='\t'){ for(int k=0;k<4&&wl<196;k++) w[wl++]=' '; } else if(t[j]!='\r') w[wl++]=t[j]; j++; } }
    else { while(j<n&&!isws(t[j])&&wl<190){ char ch=t[j]; if(s->tt==1&&ch>='a'&&ch<='z') ch-=32; else if(s->tt==2&&ch>='A'&&ch<='Z') ch+=32; else if(s->tt==3&&wl==0&&ch>='a'&&ch<='z') ch-=32; w[wl++]=ch; j++; }
      while(j<n&&!isws(t[j])&&(t[j]&0xC0)==0x80&&wl<199) w[wl++]=t[j++]; }
    if(!wl){ i=j>i?j:i+1; continue; } w[wl]=0; i=j;
    int w16=textw16(w,wl,s); bool need=b.space&&(b.x16>0||b.runlen)&&!pre; if(b.x16==0) need=false;
    int lim=b.w*16;
    if(!nowrap&&b.x16>0&&b.x16+(need?sp16:0)+w16>lim){ line_end(b); need=false; }
    if(!nowrap&&w16>lim&&b.x16==0){                          // one very long word: break it where it fits
      int pos=0; while(pos<wl){ int k=0, acc=0; cs q=w+pos; while(q<w+wl){ cs q0=q; u32 cp=u8dec(q); int cwv=cwid(fs,face,cp); if(acc+cwv>lim&&k>0){ q=q0; break; } acc+=cwv; k=(int)(q-(w+pos)); }
        if(k<=0) k=1; char tmp[200]; memcpy(tmp,w+pos,k); tmp[k]=0; pos+=k;
        if(b.rs!=s||b.rlink!=cur_link||b.runlen+k>380) { run_flush(b); b.rs=s; b.rlink=cur_link; b.runx16=b.x16; } memcpy(b.run+b.runlen,tmp,k); b.runlen+=k; b.x16+=textw16(tmp,k,s); b.run16=b.x16-b.runx16;
        if(pos<wl) line_end(b); }
      b.space=false; continue; }
    if(b.rs!=s||b.rlink!=cur_link||b.runlen+wl+2>390){ run_flush(b); b.rs=s; b.rlink=cur_link; b.runx16=b.x16+(need?sp16:0); }
    else if(need&&b.runlen) b.run[b.runlen++]=' ';
    if(need) b.x16+=sp16;
    memcpy(b.run+b.runlen,w,wl); b.runlen+=wl; b.x16+=w16; b.run16=b.x16-b.runx16; b.space=false;
    if(b.runlen==wl&&!b.rs) b.rs=s;
  }
  if(n>0&&isws(t[n-1])&&!pre) b.space=true; }
static void fit_line(LB& b,int ow,bool nowrap){ run_flush(b); if(!nowrap&&b.x16>0&&(b.x16>>4)+ow>b.w) line_end(b); }
static void flow_inline(Node* n,LB& b);
static void flow_children(Node* n,LB& b){ for(Node* c=n->fc;c;c=c->nx) flow_inline(c,b); }
static void flow_inline(Node* n,LB& b){
  if(n->type==N_TEXT){ Style* ps=n->par?n->par->st:0; if(ps) flow_text(b,n->text,n->tlen,ps); return; }
  Style* s=n->st; if(!s||s->disp==D_NONE) return; bool nowrap=s->ws==1||s->ws==2;
  if(n->tag==TG_BR){ line_end(b,true); return; }
  if(is_block_level(n)){                                       // block inside inline: break the line, lay it out, continue below
    line_end(b); int pend=0; b.y=layout_block(n,b.x0,b.y,b.w,pend); b.y+=pend; b.startDI=ndl; b.nli=0; b.x16=0; b.space=false; return; }
  if(n->tag==TG_IMG||n->tag==TG_INPUT||n->tag==TG_SELECT||n->tag==TG_TEXTAREA){
    if(is_hidden_input(n)) return; int w,h; Box x; resolve_box(s,b.w,x);
    if(n->tag==TG_IMG) img_size(n,b.w-x.ml-x.mr,w,h); else ctrl_size(n,b.w-x.ml-x.mr,w,h);
    bool sp=b.space&&b.x16>0; fit_line(b,w+x.ml+x.mr+(sp?4:0),nowrap); if(b.x16==0) sp=false; if(sp) b.x16+=cwid(b.rs?b.rs->fs:s->fs,FACE_UI,' ');
    DI* d=push(n->tag==TG_IMG?K_IMG:K_CTRL); d->x=b.x0+(b.x16>>4)+x.ml; d->y=b.y+x.mt; d->w=w; d->h=h; d->node=n; d->c=s->color; d->fs=s->fs; d->r=s->radius>255?255:s->radius; if(s->vis) d->r|=0; 
    if(s->vis) d->k=K_RECT, d->c=0; if(b.nli<48) b.li[b.nli++]={ndl-1,ndl,h+x.mt+x.mb,(u8)(s->valign==1?1:s->valign==2?2:0)};
    b.x16+=(w+x.ml+x.mr)*16; b.space=false; return; }
  if(s->disp==D_INLINE_BLOCK||s->disp==D_INLINE_FLEX||s->disp==D_TABLE||s->disp==D_GRID){
    Box x; resolve_box(s,b.w,x); int ow=outer_w(n,false); if(s->w.u) ow=rl(s->w,b.w)+(s->bsz?0:x.pl+x.pr+x.bl+x.br)+x.ml+x.mr; if(ow>b.w) ow=b.w;
    bool sp=b.space&&b.x16>0; fit_line(b,ow,nowrap); if(b.x16==0) sp=false; if(sp) b.x16+=cwid(s->fs,FACE_UI,' ');
    int i0=ndl; int pend=0; int fw=s->w.u?-1:ow-x.ml-x.mr; int yb=layout_block(n,b.x0+(b.x16>>4),b.y,b.w-(b.x16>>4),pend,fw); int hh=yb-b.y+pend;
    if(b.nli<48) b.li[b.nli++]={i0,ndl,hh,(u8)(s->valign==1?1:s->valign==2?2:0)}; b.x16+=ow*16; b.space=false; return; }
  { Node* saved=cur_link; if(n->tag==TG_A&&attr(n,"href")) cur_link=n;
    Box x; resolve_box(s,b.w,x); bool deco=(s->bg>>24)>0||x.bl||x.br||x.bt||x.bb; int ri=-1, startx=0, startline=b.lineno;
    b.x16+=(x.ml+x.pl+x.bl)*16; if(deco){ run_flush(b); startx=b.x16; ri=ndl; DI* r=push(K_RECT); r->link=0; DI* r2=push(K_RECT); r2->link=0; }
    flow_children(n,b);
    run_flush(b);
    if(deco&&ri>=0&&ri+1<ndl){
      if(b.lineno==startline){ int lh=line_h(s); int rx=b.x0+(startx>>4)-x.pl-x.bl, ry=b.y-x.pt-x.bt, rw=((b.x16-startx)>>4)+x.pl+x.pr+x.bl+x.br, rh=lh+x.pt+x.pb+x.bt+x.bb;
        DI* r=&dl[ri]; r->x=rx; r->y=ry; r->w=rw; r->h=rh; r->c=s->bg; r->r=s->radius>255?255:s->radius;
        DI* r2=&dl[ri+1]; if(x.bl||x.br||x.bt||x.bb){ r2->k=K_BORD; r2->x=rx; r2->y=ry; r2->w=rw; r2->h=rh; r2->c=s->bcol; r2->bt=x.bt; r2->brt=x.br; r2->bb=x.bb; r2->bl=x.bl; r2->r=r->r; }
        if(b.nli<46&&ri>=b.startDI){ b.li[b.nli++]={ri,ri+2,lh,0}; } }
      else { dl[ri].c=0; dl[ri+1].c=0; } }
    b.x16+=(x.mr+x.pr+x.br)*16; cur_link=saved; }
}

// ---- intrinsic widths (max-content / min-content)
static int text_extent(cs t,int n,const Style* s,bool minimum){
  int fs=s->fs, face=facef(s), best=0, cur=0, sp=cwid(fs,face,' '); bool pre=s->ws==2||s->ws==1; int i=0;
  while(i<n){ if(isws(t[i])){ if(t[i]=='\n'&&s->ws>=2){ if(cur>best) best=cur; cur=0; } else if(!minimum&&cur>0) cur+=sp; if(minimum&&!pre){ if(cur>best) best=cur; cur=0; } i++; continue; }
    int j=i; while(j<n&&!isws(t[j])) j++; int w=textw16(t+i,j-i,s); cur+=w; if(minimum&&!pre){ if(cur>best) best=cur; cur=0; } i=j; }
  if(cur>best) best=cur; return (best+15)/16; }
static int content_w(Node* n,bool minimum){
  int best=0, run=0;
  for(Node* c=n->fc;c;c=c->nx){
    if(c->type==N_TEXT){ int w=text_extent(c->text,c->tlen,n->st,minimum); if(minimum){ if(w>best) best=w; } else run+=w; continue; }
    Style* s=c->st; if(!s||s->disp==D_NONE) continue;
    if(c->tag==TG_BR){ if(run>best) best=run; run=0; continue; }
    int w=outer_w(c,minimum); bool blk=is_block_level(c);
    if(blk){ if(run>best) best=run; run=0; if(w>best) best=w; }
    else if(minimum){ if(w>best) best=w; } else run+=w; }
  if(run>best) best=run; return best; }
static int outer_w(Node* n,bool minimum){
  Style* s=n->st; if(!s) return 0; Box x; resolve_box(s,0,x); int ex=x.pl+x.pr+x.bl+x.br, mg=x.ml+x.mr; int w;
  if(n->tag==TG_IMG){ int a,h; img_size(n,4000,a,h); return a+mg; }
  if(n->tag==TG_INPUT||n->tag==TG_SELECT||n->tag==TG_TEXTAREA){ if(is_hidden_input(n)) return 0; int a,h; ctrl_size(n,4000,a,h); return a+mg; }
  if(s->w.u==1&&!minimum){ w=s->w.v+(s->bsz?0:ex); return w+mg; }
  if(n->tag==TG_TABLE||s->disp==D_TABLE){ int tot=0; for(Node* r=n->fc;r;r=r->nx){ Node* rows[2]={r,0}; (void)rows; Node* rr=r; if(rr->type!=N_ELEM) continue;
      auto rowsum=[&](Node* tr){ int sum=0; for(Node* cc=tr->fc;cc;cc=cc->nx) if(cc->type==N_ELEM&&cc->st&&cc->st->disp!=D_NONE) sum+=outer_w(cc,minimum); return sum; };
      if(rr->tag==TG_TR||(rr->st&&rr->st->disp==D_TROW)){ int t2=rowsum(rr); if(t2>tot) tot=t2; }
      else for(Node* tr=rr->fc;tr;tr=tr->nx) if(tr->type==N_ELEM){ int t2=rowsum(tr); if(t2>tot) tot=t2; } }
    return tot+ex+mg; }
  if(s->disp==D_FLEX||s->disp==D_INLINE_FLEX||s->disp==D_GRID){ int sum=0,mx=0,cnt=0; for(Node* c=n->fc;c;c=c->nx){ if(c->type==N_ELEM&&(!c->st||c->st->disp==D_NONE)) continue; int cw2=c->type==N_TEXT?text_extent(c->text,c->tlen,s,minimum):outer_w(c,minimum); if(c->type==N_TEXT&&!cw2) continue; sum+=cw2; if(cw2>mx) mx=cw2; cnt++; }
    w=(s->fdir||minimum)?mx:sum+(cnt>1?(cnt-1)*s->cgap:0); }
  else w=content_w(n,minimum);
  if(s->w.u==1&&minimum) w=imax(w,0);
  if(s->maxw.u==1&&w>s->maxw.v) w=s->maxw.v; if(s->minw.u==1&&w<s->minw.v) w=s->minw.v;
  return w+ex+mg; }

// ---- block layout
static int list_index(Node* li){ int k=1; cs st=li->par?attr(li->par,"start"):0; if(st) k=atoi_(st); for(Node* c=li->par?li->par->fc:0;c&&c!=li;c=c->nx) if(c->type==N_ELEM&&c->st&&c->st->disp==D_LISTITEM) k++; return k; }
static int layout_flex(Node* n,int x,int y,int w);
static int layout_table(Node* n,int x,int y,int w);
static int layout_children(Node* n,int x,int y,int w,int& pend){
  Style* ps=n->st; int cy=y; Node* c=n->fc; pend=0;
  while(c){
    bool inl=c->type==N_TEXT||(c->st&&c->st->disp!=D_NONE&&!is_block_level(c));
    if(c->type==N_ELEM&&(!c->st||c->st->disp==D_NONE)){ c=c->nx; continue; }
    if(!inl){ cy=layout_block(c,x,cy,w,pend); c=c->nx; continue; }
    // gather a run of inline-level children
    cy+=pend; pend=0; LB b; lb_init(b,x,cy,w,ps); int startDI=ndl; bool any=false;
    while(c&&(c->type==N_TEXT||(c->st&&c->st->disp!=D_NONE&&!is_block_level(c))||(c->type==N_ELEM&&c->st&&c->st->disp==D_NONE))){
      if(c->type==N_TEXT){ bool ws=true; for(int i=0;i<c->tlen;i++) if(!isws(c->text[i])){ ws=false; break; } if(!ws||ps->ws>=2) any=true; }
      else if(c->st&&c->st->disp!=D_NONE) any=true;
      flow_inline(c,b); c=c->nx; }
    line_end(b); (void)startDI; if(any||b.y>cy) cy=b.y; }
  return cy; }
static int layout_block(Node* n,int x,int y,int cw,int& pend,int forceW){
  Style* s=n->st; Box bx; resolve_box(s,cw,bx); int d=s->disp; Node* savedLink=cur_link; if(n->tag==TG_A&&attr(n,"href")) cur_link=n;
  int extra=bx.pl+bx.pr+bx.bl+bx.br, w;
  if(forceW>=0) w=forceW-extra; else if(s->w.u){ w=rl(s->w,cw-bx.ml-bx.mr); if(!s->bsz) {} else w-=extra; } else w=cw-bx.ml-bx.mr-extra;
  if(s->maxw.u==1||s->maxw.u==2){ int mw=rl(s->maxw,cw); if(s->maxw.u&&!(s->maxw.u==0)){ if(!s->bsz) { if(w>mw) w=mw; } else if(w+extra>mw) w=mw-extra; } }
  if(s->minw.u){ int mw=rl(s->minw,cw); if(!s->bsz){ if(w<mw) w=mw; } else if(w+extra<mw) w=mw-extra; }
  if(d==D_TABLE&&forceW<0&&!s->w.u){ int ow=outer_w(n,false)-bx.ml-bx.mr-extra; if(ow>=0&&ow<w) w=ow; }
  if(w<0) w=0; int bw=w+extra; int mlx=bx.ml;
  if(forceW<0&&bw+bx.ml+bx.mr<cw){ if(bx.mla&&bx.mra) mlx=(cw-bw)/2; else if(bx.mla&&s->ml.u==0&&s->mr.u!=0) mlx=cw-bw-bx.mr; }
  if(forceW<0&&s->ml.u==0&&s->mr.u==0&&bw<cw&&d!=D_TCELL&&(s->w.u||s->maxw.u)){ mlx=(cw-bw)/2; }
  int mt=bx.mt; int tm=(mt<0||pend<0)?mt+pend:imax(mt,pend); y+=tm; pend=0;
  int bxl=x+mlx; bool paint=(s->bg>>24)>0||bx.bl||bx.br||bx.bt||bx.bb; int ri=-1;
  if(paint){ ri=ndl; DI* r=push(K_RECT); r->link=0; DI* r2=push(K_RECT); r2->link=0; }
  int cx=bxl+bx.bl+bx.pl, cyy=y+bx.bt+bx.pt; int inner;
  if(d==D_LISTITEM&&s->list){ int fsz=s->fs; DI* m=push(K_TEXT); char* lab; Str t; if(s->list==2){ t.d(list_index(n)).c('.'); lab=astr(t.b,t.n); } else lab=(char*)(s->list==3?"\xE2\x97\x8B":s->list==4?"\xE2\x96\xAA":"\xE2\x80\xA2");
    int lw=textw16(lab,str_len(lab),s)/16; m->s=lab; m->x=cx-lw-(s->list==2?6:8); m->y=cyy; m->w=lw; m->h=line_h(s); m->fs=fsz; m->c=s->color; m->face=s->mono?2:s->bold?1:0; m->link=0; if(s->vis) m->fs=0; }
  int cp=0;
  if(d==D_FLEX||d==D_INLINE_FLEX||(d==D_GRID&&s->cols>0)) inner=layout_flex(n,cx,cyy,w);
  else if(d==D_TABLE) inner=layout_table(n,cx,cyy,w);
  else { inner=layout_children(n,cx,cyy,w,cp); }
  bool selfBottom=bx.pb==0&&bx.bb==0&&d!=D_TCELL&&d!=D_INLINE_BLOCK&&d!=D_INLINE_FLEX&&forceW<0; int h;
  if(selfBottom){ h=inner-y; } else { inner+=cp; cp=0; h=inner-y+bx.pb+bx.bb; }
  if(selfBottom&&false) {}
  int ch=h; if(s->h.u==1){ int hh=s->h.v+(s->bsz?0:bx.pt+bx.pb+bx.bt+bx.bb); if(hh>ch) ch=hh; }
  if(s->minh.u==1){ int hh=s->minh.v+(s->bsz?0:bx.pt+bx.pb+bx.bt+bx.bb); if(hh>ch) ch=hh; } else if(s->minh.u==2&&n->par==root){ int hh=vh_dp*s->minh.v/1000; if(hh>ch&&hh<vh_dp*3) ch=hh; }
  h=ch;
  if(ri>=0){ DI* r=&dl[ri]; if(ri+1<ndl){ r->x=bxl; r->y=y; r->w=bw; r->h=h; r->c=s->bg; r->r=s->radius>255?255:s->radius; if(s->vis) r->c=0;
      DI* r2=&dl[ri+1]; if(bx.bl||bx.br||bx.bt||bx.bb){ r2->k=K_BORD; r2->x=bxl; r2->y=y; r2->w=bw; r2->h=h; r2->c=s->bcol; r2->bt=bx.bt; r2->brt=bx.br; r2->bb=bx.bb; r2->bl=bx.bl; r2->r=r->r; if(s->vis) r2->c=0; } } }
  g_rect_idx=ri; cur_link=savedLink;
  { int a2=bx.mb, b2=selfBottom?cp:0; pend=(a2<0||b2<0)?a2+b2:imax(a2,b2); }
  return y+h; }

// ---- flexbox (and grid with a column count, as wrapping flex)
struct FI { Node* n; int basis,grow,shrink,w,h,ml,mr,mt,mb,i0,i1,ri; bool mla,mra,text; };
static int layout_flex(Node* n,int x,int y,int w){
  Style* s=n->st; bool col=s->fdir&&s->disp!=D_GRID; bool grid=s->disp==D_GRID; bool wrap=s->fwrap||grid;
  FI items[60]; int ni=0;
  for(Node* c=n->fc;c&&ni<60;c=c->nx){
    FI& f=items[ni]; memset(&f,0,sizeof f);
    if(c->type==N_TEXT){ bool ws=true; for(int i=0;i<c->tlen;i++) if(!isws(c->text[i])){ ws=false; break; } if(ws) continue; f.n=c; f.text=true; f.basis=text_extent(c->text,c->tlen,s,false)+1; f.shrink=1; ni++; continue; }
    Style* cs_=c->st; if(!cs_||cs_->disp==D_NONE) continue; if(c->tag==TG_INPUT&&is_hidden_input(c)) continue;
    Box bx; resolve_box(cs_,w,bx); f.n=c; f.ml=bx.ml; f.mr=bx.mr; f.mt=bx.mt; f.mb=bx.mb; f.mla=bx.mla; f.mra=bx.mra; f.grow=cs_->grow; f.shrink=cs_->shrink?cs_->shrink:(cs_->grow?1:1);
    int ex=bx.pl+bx.pr+bx.bl+bx.br;
    if(grid){ f.basis=(w-(s->cols-1)*s->cgap)/s->cols; f.grow=0; }
    else if(cs_->basis.u&&!(cs_->basis.u==2&&cs_->basis.v==0&&cs_->grow)){ f.basis=rl(cs_->basis,w)+(cs_->bsz?0:ex); }
    else if(cs_->basis.u==2&&cs_->grow){ f.basis=ex; }
    else if(cs_->w.u){ f.basis=rl(cs_->w,w)+(cs_->bsz?0:ex); }
    else f.basis=outer_w(c,false)-bx.ml-bx.mr;
    if(f.basis<0) f.basis=0; ni++; }
  if(!ni) return y;
  int gap=s->cgap, rgap=s->rgap, cy=y;
  if(col){                                                      // column: stack, align decides the width
    for(int i=0;i<ni;i++){ FI& f=items[i]; int pend=0; int fw=-1; Style* cs_=f.n->st; if(f.text){ LB b; lb_init(b,x,cy,w,s); flow_text(b,f.n->text,f.n->tlen,s); line_end(b); cy=b.y; continue; }
      if(s->ai==2||s->ai==3){ fw=imin(f.basis,w-f.ml-f.mr); } int top=ndl; int yb=layout_block(f.n,x+((s->ai==3&&fw>=0)?w-fw-f.mr:(s->ai==2&&fw>=0)?(w-fw)/2-f.ml:0),cy,w,pend,(cs_->w.u&&fw<0)?-1:fw); (void)top; cy=yb+pend+(i<ni-1?rgap:0); }
    return cy; }
  int i=0; bool firstLine=true;
  while(i<ni){
    int j=i, sum=0; while(j<ni){ int need=items[j].basis+items[j].ml+items[j].mr; if(wrap&&j>i&&sum+gap+need>w) break; sum+=(j>i?gap:0)+need; j++; }
    int cnt=j-i, free=w-sum; int totalGrow=0; int totalShrink=0; int autoM=0;
    for(int k=i;k<j;k++){ totalGrow+=items[k].grow; totalShrink+=items[k].shrink*items[k].basis; if(items[k].mla) autoM++; if(items[k].mra) autoM++; }
    for(int k=i;k<j;k++) items[k].w=items[k].basis;
    if(free>0&&totalGrow>0){ int rem=free; for(int k=i;k<j;k++){ int add=free*items[k].grow/totalGrow; items[k].w+=add; rem-=add; } for(int k=j-1;k>=i&&rem>0;k--) if(items[k].grow){ items[k].w+=rem; rem=0; } free=0; }
    else if(free<0&&!wrap){ int deficit=-free; for(int k=i;k<j;k++){ if(!items[k].shrink||!totalShrink) continue; int cut=deficit*(items[k].shrink*items[k].basis)/(totalShrink>0?(int)totalShrink:1); int minw=items[k].text?0:outer_w(items[k].n,true)-items[k].ml-items[k].mr; int nw=items[k].w-cut; if(nw<minw) nw=imin(items[k].w,minw); if(nw<0) nw=0; items[k].w=nw; }
      sum=0; for(int k=i;k<j;k++) sum+=items[k].w+items[k].ml+items[k].mr; sum+=(cnt-1)*gap; free=w-sum; if(free<0) free=0; }
    int off=0, between=0; if(autoM>0&&free>0){ } else if(s->jc==1) off=free/2; else if(s->jc==2) off=free; else if(s->jc==3&&cnt>1) between=free/(cnt-1); else if(s->jc==4&&cnt>0){ between=free/cnt; off=between/2; } else if(s->jc==5&&cnt>0){ between=free/(cnt+1); off=between; }
    int autoEach=autoM>0&&free>0?free/autoM:0;
    int px=x+off, lineH=0; if(!firstLine) cy+=rgap;
    for(int k=i;k<j;k++){ FI& f=items[k]; int ml=f.ml, mr=f.mr; if(f.mla&&autoEach) ml=autoEach; if(f.mra&&autoEach) mr=autoEach; Style* cs_=f.n->st; f.i0=ndl;
      if(f.text){ LB b; lb_init(b,px+ml,cy,f.w,s); flow_text(b,f.n->text,f.n->tlen,s); line_end(b); f.h=b.y-cy; f.ri=-1; }
      else { int pend=0; int yb=layout_block(f.n,px,cy,f.w+ml+mr,pend,f.w-0); (void)yb; f.h=yb-cy+pend; f.ri=g_rect_idx; if(ml!=f.ml){ shift(f.i0,ndl,ml-f.ml,0); } }
      f.i1=ndl; if(f.h+f.mt>lineH) lineH=f.h+f.mt; px+=ml+f.w+mr+gap+between; }
    for(int k=i;k<j;k++){ FI& f=items[k]; int dy=0; if(s->ai==2) dy=(lineH-f.h-f.mt)/2; else if(s->ai==3) dy=lineH-f.h-f.mt; if(dy>0) shift(f.i0,f.i1,0,dy);
      if(s->ai==0&&f.ri>=0&&f.n->st&&f.n->st->h.u==0&&f.ri<ndl){ int target=lineH-f.mt-f.mb; if(target>dl[f.ri].h){ dl[f.ri].h=target; if(f.ri+1<ndl&&dl[f.ri+1].k==K_BORD) dl[f.ri+1].h=target; } } }
    cy+=lineH; firstLine=false; i=j; }
  return cy; }

// ---- tables
static int layout_table(Node* t,int x,int y,int w){
  struct Cell { Node* n; int col,span,rspan; };
  Node* rows[80]; int nr=0; Node* caption=0;
  for(Node* c=t->fc;c&&nr<80;c=c->nx){ if(c->type!=N_ELEM||!c->st) continue; if(c->tag==TG_CAPTION){ caption=c; continue; }
    if(c->st->disp==D_TROW||c->tag==TG_TR) rows[nr++]=c; else if(c->st->disp==D_TGROUP||c->tag==TG_THEAD||c->tag==TG_TBODY||c->tag==TG_TFOOT){ for(Node* r=c->fc;r&&nr<80;r=r->nx) if(r->type==N_ELEM&&r->st&&(r->st->disp==D_TROW||r->tag==TG_TR)) rows[nr++]=r; } }
  int cy=y; if(caption){ int pend=0; cy=layout_block(caption,x,cy,w,pend)+pend; }
  if(!nr) return cy;
  Cell (*cells)[14]=(Cell(*)[14])kalloc(sizeof(Cell)*14*nr); if(!cells) return cy; int ncell[80]; int cmax[14]={0}, cmin[14]={0}; int ncol=0;
  for(int r=0;r<nr;r++){ int col=0; ncell[r]=0; for(Node* c=rows[r]->fc;c;c=c->nx){ if(c->type!=N_ELEM||!c->st||c->st->disp==D_NONE) continue; if(ncell[r]>=14) break; cs sp=attr(c,"colspan"); int span=sp?atoi_(sp):1; if(span<1) span=1; if(span>14-col) span=14-col; if(span<1) break;
      cells[r][ncell[r]++]={c,col,span,1}; col+=span; if(col>ncol) ncol=col; } }
  for(int r=0;r<nr;r++) for(int k=0;k<ncell[r];k++){ Cell& c=cells[r][k]; if(c.span!=1) continue; int mx=outer_w(c.n,false), mn=outer_w(c.n,true); if(mx>cmax[c.col]) cmax[c.col]=mx; if(mn>cmin[c.col]) cmin[c.col]=mn; }
  for(int r=0;r<nr;r++) for(int k=0;k<ncell[r];k++){ Cell& c=cells[r][k]; if(c.span==1) continue; int mx=outer_w(c.n,false), have=0; for(int q=0;q<c.span;q++) have+=cmax[c.col+q]; if(mx>have) for(int q=0;q<c.span;q++) cmax[c.col+q]+=(mx-have)/c.span; }
  Style* ts=t->st; int tw=w; int sumMax=0, sumMin=0; for(int c=0;c<ncol;c++){ sumMax+=cmax[c]; sumMin+=cmin[c]; }
  if(ts->w.u) tw=imin(w,rl(ts->w,w)); else if(sumMax<w) tw=sumMax; else tw=w;
  int colw[14]; if(sumMax<=tw){ int extra=tw-sumMax; for(int c=0;c<ncol;c++) colw[c]=cmax[c]+(sumMax?extra*cmax[c]/sumMax:extra/(ncol?ncol:1)); }
  else if(tw>sumMin&&sumMax>sumMin){ for(int c=0;c<ncol;c++) colw[c]=cmin[c]+(cmax[c]-cmin[c])*(tw-sumMin)/(sumMax-sumMin); } else for(int c=0;c<ncol;c++) colw[c]=cmin[c];
  int tx=x; if(ts->ml.u==0&&ts->mr.u==0&&tw<w) tx=x+(w-tw)/2;
  for(int r=0;r<nr;r++){
    Style* rs=rows[r]->st; int rri=ndl; DI* rr=push(K_RECT); rr->link=0; int ry=cy, px=tx, rowH=0; int idx0[14], idx1[14], hh[14], cri[14], nc=ncell[r];
    for(int k=0;k<nc;k++){ Cell& c=cells[r][k]; int cwid_=0; for(int q=0;q<c.span;q++) cwid_+=colw[c.col+q]; int pend=0; idx0[k]=ndl; int yb=layout_block(c.n,px,ry,cwid_,pend,cwid_); cri[k]=g_rect_idx; hh[k]=yb-ry; idx1[k]=ndl; if(hh[k]>rowH) rowH=hh[k]; px+=cwid_; }
    for(int k=0;k<nc;k++){ Style* cs_=cells[r][k].n->st; int dy=cs_->valign==1?(rowH-hh[k])/2:cs_->valign==3?rowH-hh[k]:0; if(dy>0) shift(idx0[k],idx1[k],0,dy);
      if(cri[k]>=0&&cri[k]<ndl){ dl[cri[k]].h=rowH; if(cri[k]+1<ndl&&dl[cri[k]+1].k==K_BORD) dl[cri[k]+1].h=rowH; if(dy>0){ dl[cri[k]].y-=dy; if(cri[k]+1<ndl&&dl[cri[k]+1].k==K_BORD) dl[cri[k]+1].y-=dy; } } }
    if((rs->bg>>24)>0){ DI* r2=&dl[rri]; r2->x=tx; r2->y=ry; r2->w=px-tx; r2->h=rowH; r2->c=rs->bg; }
    cy+=rowH; }
  kfree(cells); return cy; }

// ------------------------------------------------------------------ URLs, fetch, page loading
static char cur_url[320]; static u32 canvas_bg=0xFFFFFFFF; static int arena_mark; static bool css_budget_over;
static int n_css_loaded; static u32 load_t0;
static void url_encode(char* out,int cap,cs in){ int o=0; for(;*in&&o<cap-4;in++){ u8 c=*in; if(isal(c)||isdig(c)||c=='-'||c=='_'||c=='.'||c=='~') out[o++]=c; else if(c==' ') out[o++]='+'; else { out[o++]='%'; out[o++]="0123456789ABCDEF"[c>>4]; out[o++]="0123456789ABCDEF"[c&15]; } } out[o]=0; }
static void resolve(cs base,cs rel,char* out,int cap){
  out[0]=0; while(isws(*rel)) rel++; int rn=str_len(rel); while(rn>0&&isws(rel[rn-1])) rn--; char r[400]; if(rn>399) rn=399; memcpy(r,rel,rn); r[rn]=0;
  if(!r[0]){ str_cpy(out,base,cap); return; }
  if(istarts(r,"http://")||istarts(r,"https://")){ str_cpy(out,r,cap); return; }
  if(istarts(r,"javascript:")||istarts(r,"mailto:")||istarts(r,"tel:")||istarts(r,"data:")||istarts(r,"about:blank")) return;
  if(r[0]=='#'){ str_cpy(out,base,cap); for(char* q=out;*q;q++) if(*q=='#'){ *q=0; break; } return; }
  char origin[200]; int o=0; cs p=base; while(*p&&o<190){ origin[o++]=*p++; if(o>=3&&origin[o-1]=='/'&&origin[o-2]=='/'){ while(*p&&*p!='/'&&o<198) origin[o++]=*p++; break; } } origin[o]=0;
  if(r[0]=='/'&&r[1]=='/'){ char sch[8]; int k=0; for(cs q=base;*q&&*q!=':'&&k<6;q++) sch[k++]=*q; sch[k]=0; Str t; t.s(sch).c(':').s(r); str_cpy(out,t.b,cap); if(rn+k+2>=95) { int n2=0; for(int i=0;sch[i];i++) out[n2++]=sch[i]; out[n2++]=':'; for(int i=0;r[i]&&n2<cap-1;i++) out[n2++]=r[i]; out[n2]=0; } return; }
  char path[320]; cs pa=base+o; int pl=0; while(*pa&&*pa!='?'&&*pa!='#'&&pl<318) path[pl++]=*pa++; path[pl]=0; if(!path[0]){ path[0]='/'; path[1]=0; pl=1; }
  char joined[640]; int j=0; if(r[0]=='/'){ str_cpy(joined,r,640); }
  else if(r[0]=='?'){ str_cpy(joined,path,640); j=str_len(joined); for(int i=0;r[i]&&j<638;i++) joined[j++]=r[i]; joined[j]=0; }
  else { int ls=pl; while(ls>0&&path[ls-1]!='/') ls--; for(int i=0;i<ls&&j<630;i++) joined[j++]=path[i]; for(int i=0;r[i]&&j<638;i++) joined[j++]=r[i]; joined[j]=0; }
  // normalise ./ and ../ in the path part
  char np[640]; int n=0; int i=0; int qs=0; while(joined[qs]&&joined[qs]!='?'&&joined[qs]!='#') qs++;
  while(i<qs){ if(joined[i]=='/'&&joined[i+1]=='.'&&joined[i+2]=='/'&&i+2<qs){ i+=2; continue; } if(joined[i]=='/'&&joined[i+1]=='.'&&joined[i+2]=='.'&&(joined[i+3]=='/'||i+3>=qs)){ if(n>0) n--; while(n>0&&np[n-1]!='/') n--; if(n>0) n--; i+=3; if(i>=qs) np[n++]='/'; continue; }
    np[n++]=joined[i++]; }
  while(joined[qs]&&n<638) np[n++]=joined[qs++]; np[n]=0;
  int k=0; for(int q=0;origin[q]&&k<cap-1;q++) out[k++]=origin[q]; for(int q=0;np[q]&&k<cap-1;q++) out[k++]=np[q]; out[k]=0; }
static bool fetch_cmd(cs prefix,int maxw,cs url){
  char cmd[1500]; int n=0; for(cs p=prefix;*p&&n<40;p++) cmd[n++]=*p; if(maxw>0){ Str t; t.d(maxw).c(','); for(int i=0;t.b[i];i++) cmd[n++]=t.b[i]; } for(cs p=url;*p&&n<1480;p++) cmd[n++]=*p; cmd[n]=0; return modem(cmd); }
static void loading_ui(cs what){
  int top=page(0), W=SW(), H=SH(); g_rect(0,top,W,H-top-44,0,canvas_bg|0xFF000000u); int cy=H/2-20;
  g_arc(W/2,cy,20,4,rgb(90,80,210),(millis()/3)%360,110); g_center(W/2,cy+40,"Loading",15,rgb(60,60,70),FACE_BOLD,W-30); g_center(W/2,cy+62,what,12,rgb(120,120,130),FACE_UI,W-30); }
// returns buffer (kalloc'd, NUL-terminated) or 0; *kind: 1 html/text, 2 css, 3 image
static char* fetch_blocking(cs url,int* outlen,int maxlen,bool showUi,int imgw=0){
  if(!fetch_cmd(imgw?"AT+IMG=":"AT+FETCH=",imgw,url)) return 0; u32 t0=millis();
  for(;;){ int st=(int)reg(R_NET_STATE); if(st!=1) break; if(showUi){ loading_ui(url); if(!frame()){ modem("AT+FETCHCANCEL"); return 0; } } else task_sleep(30); if(millis()-t0>30000){ modem("AT+FETCHCANCEL"); return 0; } }
  if((int)reg(R_NET_STATE)!=2) return 0; int sz=(int)reg(R_NET_SIZE); if(sz>maxlen) sz=maxlen; char* b=(char*)kalloc(sz+2); if(!b) return 0;
  reg(R_NET_DST)=(u32)b; reg(R_NET_OFF)=0; reg(R_NET_GO)=(u32)sz; b[sz]=0; if(outlen) *outlen=sz; return b; }
static cs load_css(cs href){
  if(n_css_loaded>=8) return 0; char u[400]; resolve(cur_url,href,u,400); if(!u[0]) return 0; n_css_loaded++;
  int n; char* b=fetch_blocking(u,&n,400000,true); if(!b) return 0; char* c=astr(b,n); kfree(b); return c; }

// ---- images and controls are set up once per page load
static void setup_nodes(Node* n){
  for(;n;n=n->nx){ if(n->type!=N_ELEM) continue;
    if(n->tag==TG_IMG){ cs src=attr(n,"src"); if(!src||!*src||istarts(src,"data:")){ cs ds=attr(n,"data-src"); if(!ds) ds=attr(n,"data-lazy-src"); if(ds) src=ds; }
      Img* im=(Img*)aal(sizeof(Img)); if(im){ char* u=(char*)aal(400); if(src&&u){ resolve(cur_url,src,u,400); } im->url=u&&u[0]?u:0; im->st=im->url?0:3; n->img=im; } }
    if(n->tag==TG_INPUT||n->tag==TG_BUTTON){ cs v=attr(n,"value"); if(v&&n->val){ int k=str_len(v); if(k>130) k=130; memcpy(n->val,v,k); n->val[k]=0; } if(attr(n,"checked")) n->chk=1; }
    if(n->tag==TG_SELECT&&n->val){ Node* pick=0; for(Node* o=n->fc;o;o=o->nx){ Node* cand=o; if(o->tag==TG_OTHER&&o->fc) cand=o; for(Node* q=cand->tag==TG_OPTION?cand:cand->fc;q;q=cand->tag==TG_OPTION?0:q->nx){ if(q->tag!=TG_OPTION) continue; if(!pick||attr(q,"selected")) pick=q; } }
      if(pick){ cs v=attr(pick,"value"); Node* t=pick->fc; cs lab=t&&t->type==N_TEXT?t->text:""; if(!v) v=lab; str_cpy(n->val,v,60); str_cpy(n->val+64,lab,64); } }
    if(n->fc) setup_nodes(n->fc); } }
static void restyle_and_layout(){
  ar_used=arena_mark; ar_oom=false; vw_dp=SW(); vh_dp=SH();
  if(root){ if(root->st==0||true){ compute_style(root,0); } }
  ndl=0; cur_link=0; page_h=0; canvas_bg=0xFFFFFFFF;
  if(!root||!root->st) return;
  Node* body=0; for(Node* c=root->fc;c;c=c->nx) if(c->tag==TG_BODY) body=c;
  if((root->st->bg>>24)>0) canvas_bg=root->st->bg; else if(body&&body->st&&(body->st->bg>>24)>0) canvas_bg=body->st->bg;
  int pend=0; int W=SW(); int yb=layout_block(root,0,0,W,pend); page_h=yb+pend; if(page_h<0) page_h=0; }
static Node* body_of_root(){ for(Node* c=root?root->fc:0;c;c=c->nx) if(c->tag==TG_BODY) return c; return 0; }
static void error_page(char* html,int cap,cs title,cs msg,cs url){
  Str a; (void)a; int n=0; auto add=[&](cs s){ while(*s&&n<cap-2) html[n++]=*s++; };
  add("<html><head><title>"); add(title); add("</title><style>body{margin:0;background:#f4f5f9;color:#222}.c{max-width:480px;margin:0 auto;padding:60px 20px}h1{font-size:24px;margin:16px 0 8px}p{color:#555;margin:6px 0}.u{color:#888;font-size:13px}</style></head><body><div class=c><h1>");
  add(title); add("</h1><p>"); add(msg); add("</p><p class=u>"); for(cs q=url;*q&&n<cap-40;q++){ if(*q=='<'||*q=='&') continue; html[n++]=*q; } add("</p></div></body></html>"); html[n]=0; }
static void home_html(char* h,int cap){
  int n=0; auto add=[&](cs s){ while(*s&&n<cap-2) h[n++]=*s++; };
  add("<html><head><title>Fly Browser</title><style>body{margin:0;background:#f4f5f9;color:#222}.w{max-width:560px;margin:0 auto;padding:36px 16px}h1{text-align:center;font-size:34px;margin:28px 0 4px;color:#4b3fd1}"
      ".s{text-align:center;color:#777;margin:0 0 22px}form{display:flex;gap:8px}.g{display:flex;flex-wrap:wrap;gap:12px;margin-top:26px}.t{flex:1 1 150px;background:#fff;border-radius:14px;padding:14px 16px;color:#222;border:1px solid #e3e5ee}"
      ".t b{display:block;margin-bottom:3px}.t span{color:#888;font-size:13px}h2{font-size:15px;color:#777;margin:26px 0 0}a{text-decoration:none}</style></head><body><div class=w><h1>Fly Browser</h1><p class=s>Search the web or type an address</p>"
      "<form action=\"https://html.duckduckgo.com/html/\"><input type=text name=q placeholder=\"Search DuckDuckGo\"><input type=submit value=\"Search\"></form><div class=g>"
      "<a class=t href=\"https://en.wikipedia.org/wiki/Special:Random\"><b>Wikipedia</b><span>Random article</span></a><a class=t href=\"https://lite.cnn.com\"><b>CNN Lite</b><span>Text news</span></a>"
      "<a class=t href=\"https://news.ycombinator.com\"><b>Hacker News</b><span>Tech links</span></a><a class=t href=\"https://text.npr.org\"><b>NPR</b><span>Text news</span></a>"
      "<a class=t href=\"https://example.com\"><b>Example</b><span>example.com</span></a><a class=t href=\"https://www.bbc.com/news\"><b>BBC News</b><span>World news</span></a></div>");
  char* bm=(char*)kalloc(3000); if(bm){ int k=fs_read("/sd/bookmarks.txt",bm,2999); if(k>0){ bm[k]=0; add("<h2>Bookmarks</h2><div class=g>"); int cnt=0; for(char* s=bm;*s&&cnt<12;){ char* e=s; while(*e&&*e!='\n') e++; char z=*e; *e=0; char* tab=s; while(*tab&&*tab!='\t') tab++; if(*tab){ *tab=0; add("<a class=t href=\""); add(s); add("\"><b>"); for(cs q=tab+1;*q&&n<cap-80;q++){ if(*q!='<'&&*q!='&') h[n++]=*q; } add("</b><span>"); for(cs q=s;*q&&n<cap-80&&q-s<40;q++){ if(*q!='<'&&*q!='&'&&*q!='"') h[n++]=*q; } add("</span></a>"); cnt++; } if(!z) break; s=e+1; } add("</div>"); } kfree(bm); }
  add("</div></body></html>"); h[n]=0; }
static int arena_cap_for(int htmlLen){ int c=3*1024*1024+htmlLen*14; if(c>14*1024*1024) c=14*1024*1024; return c; }
static char title_buf[64];
static bool load_page(cs url,bool showUi){
  char* html=0; int hl=0; bool owned=false; load_t0=millis(); n_css_loaded=0;
  char eb[1400]; nvars=0;
  if(str_eq(url,"about:home")){ html=(char*)kalloc(9000); if(html){ home_html(html,9000); hl=str_len(html); owned=true; } }
  else { html=fetch_blocking(url,&hl,1200000,showUi); owned=html!=0; if(!html){ error_page(eb,sizeof eb,"Page could not be loaded","Check the address and your Wi-Fi or network connection, then try again.",url); html=eb; hl=str_len(eb); } }
  if(ar_b){ kfree(ar_b); ar_b=0; } ar_cap=arena_cap_for(hl); ar_b=(char*)kalloc(ar_cap); while(!ar_b&&ar_cap>1500000){ ar_cap=ar_cap*3/4; ar_b=(char*)kalloc(ar_cap); } if(!ar_b){ if(owned) kfree(html); return false; }
  ar_used=0; ar_oom=false; nodes_n=0; doc_title=0; str_cpy(cur_url,url,320); root=0;
  parse_html(html,hl); if(owned) kfree(html);
  if(!doc_title){ doc_title=""; }
  { int k=0; cs t=doc_title; while(*t&&k<62){ if(*t=='\n'||*t=='\r') { t++; continue; } if(isws(*t)&&k&&title_buf[k-1]==' '){ t++; continue; } title_buf[k++]=isws(*t)?' ':*t; t++; } title_buf[k]=0; }
  compute_all(); if(root){ gather_css(root->fc); setup_nodes(root); }
  arena_mark=ar_used; restyle_and_layout(); return true; }

// ------------------------------------------------------------------ painting
static int scroll_y;
static const char* ctrl_text(Node* n){ return n->val&&n->val[0]?n->val:0; }
static void draw_ctrl(DI* d,int sy){
  Node* n=d->node; Style* s=n->st; int x=d->x, w=d->w, h=d->h; cs t=attr(n,"type"); int fs=d->fs>13?d->fs:13; if(fs>18) fs=16;
  Col bc=s->bt?s->bcol:0xFF767676; Col bg=(s->bg>>24)?s->bg:0xFFFFFFFF; int r=s->radius?(s->radius>h/2?h/2:s->radius):6;
  if(n->tag==TG_INPUT&&t&&(ieq(t,"checkbox")||ieq(t,"radio"))){ bool rad=ieq(t,"radio"); if(rad){ g_disc(x+w/2,sy+h/2,w/2,bc); g_disc(x+w/2,sy+h/2,w/2-1,0xFFFFFFFF); if(n->chk) g_disc(x+w/2,sy+h/2,w/4+1,0xFF3B5BDB); }
    else { g_rect(x,sy,w,h,3,n->chk?0xFF3B5BDB:bc); g_rect(x+1,sy+1,w-2,h-2,2,n->chk?0xFF3B5BDB:0xFFFFFFFF); if(n->chk) icon_n("check-lg",x+w/2,sy+h/2,w-2,0xFFFFFFFF); } return; }
  if(n->tag==TG_INPUT&&t&&(ieq(t,"submit")||ieq(t,"button")||ieq(t,"reset"))){ cs v=ctrl_text(n); if(!v) v=ieq(t,"reset")?"Reset":"Submit"; Col b2=(s->bg>>24)?s->bg:0xFFEFEFEF; g_rect(x,sy,w,h,r,bc); g_rect(x+1,sy+1,w-2,h-2,r>0?r-1:0,b2); g_center(x+w/2,sy+(h-fs*5/4)/2,v,fs,s->color,FACE_UI,w-8); return; }
  g_rect(x,sy,w,h,r,bc); g_rect(x+1,sy+1,w-2,h-2,r>0?r-1:0,bg);
  if(n->tag==TG_SELECT){ g_text(x+8,sy+(h-fs*5/4)/2,n->val?n->val+64:"",fs,s->color,FACE_UI,w-32); icon_n("chevron-down",x+w-14,sy+h/2,12,0xFF666666); return; }
  cs v=ctrl_text(n); bool ph=!v; if(ph) v=attr(n,"placeholder"); if(!v) v="";
  if(t&&ieq(t,"password")&&!ph){ char m[40]; int k=0; for(cs q=v;*q&&k<38;q++) m[k++]='*'; m[k]=0; g_text(x+8,sy+(h-fs*5/4)/2,m,fs,s->color,FACE_UI,w-16); return; }
  if(n->tag==TG_TEXTAREA){ g_clip(x+4,sy+4,w-8,h-8); g_text(x+8,sy+6,v,fs,ph?0xFF999999:s->color,FACE_UI,0); g_clip(0,0,0,0); g_noclip(); return; }
  g_text(x+8,sy+(h-fs*5/4)/2,v,fs,ph?0xFF999999:s->color,FACE_UI,w-16); }
static void paint(int top,int vh){
  int W=SW(); g_clip(0,top,W,vh); g_rect(0,top,W,vh,0,canvas_bg|0xFF000000u);
  for(int i=0;i<ndl;i++){ DI* d=&dl[i]; int sy=d->y-scroll_y+top; if(sy>top+vh||sy+d->h<top) continue; if(d->x>W||d->x+d->w<0) continue;
    switch(d->k){
      case K_RECT: if((d->c>>24)&&d->w>0&&d->h>0) g_rect(d->x,sy,d->w,d->h,d->r,d->c); break;
      case K_BORD: { if(!(d->c>>24)) break; int x=d->x,w=d->w,h=d->h; Col c=d->c; if(d->bt) g_rect(x,sy,w,d->bt,0,c); if(d->bb) g_rect(x,sy+h-d->bb,w,d->bb,0,c); if(d->brt) g_rect(x+w-d->brt,sy+d->bt,d->brt,h-d->bt-d->bb,0,c); if(d->bl) g_rect(x,sy+d->bt,d->bl,h-d->bt-d->bb,0,c); break; }
      case K_TEXT: { if(!d->fs||!d->s) break; int ty=sy+(d->h-d->fs*5/4)/2; int face=d->face&2?FACE_MONO:d->face&1?FACE_BOLD:FACE_UI; g_text(d->x,ty,d->s,d->fs,d->c,face,0);
        if(d->face&4) g_rect(d->x,ty+d->fs*9/8,d->w,1,0,d->c); if(d->face&8) g_rect(d->x,ty+d->fs*5/8,d->w,1,0,d->c); break; }
      case K_IMG: { Img* im=d->node->img; if(im&&im->st==2&&im->px) g_blita(im->px,im->w,im->h,d->x,sy,d->w,d->h);
        else { g_rect(d->x,sy,d->w,d->h,d->r,0xFFE9EAF0); int sz=imin(imin(d->w,d->h)-6,28); if(sz>=10) icon_n(im&&im->st==3?"image-alt":"image",d->x+d->w/2,sy+d->h/2,sz,0xFFB0B3C0); } break; }
      case K_CTRL: draw_ctrl(d,sy); break; } }
  g_noclip(); }

// ------------------------------------------------------------------ forms and links
static Node* find_form(Node* n){ for(Node* p=n;p;p=p->par) if(p->tag==TG_FORM) return p; return 0; }
static void collect_form(Node* f,Node* clicked,char* q,int cap,int& n){
  for(Node* c=f->fc;c;c=c->nx){ if(c->type==N_ELEM&&c->st&&c->st->disp!=D_NONE||c->type==N_ELEM){
      cs name=attr(c,"name"); cs t=attr(c,"type"); bool add=false; cs val=0;
      if(c->tag==TG_INPUT&&name){ if(t&&(ieq(t,"submit")||ieq(t,"button")||ieq(t,"image")||ieq(t,"reset"))){ add=c==clicked; val=c->val; } else if(t&&(ieq(t,"checkbox")||ieq(t,"radio"))){ add=c->chk; val=c->val&&c->val[0]?c->val:"on"; } else { add=true; val=c->val?c->val:""; } }
      else if(c->tag==TG_TEXTAREA&&name){ add=true; val=c->val?c->val:""; } else if(c->tag==TG_SELECT&&name){ add=true; val=c->val?c->val:""; } else if(c->tag==TG_BUTTON&&name&&c==clicked){ add=true; val=c->val?c->val:""; }
      if(add&&val){ if(n&&n<cap-1) q[n++]='&'; char e1[120], e2[400]; url_encode(e1,120,name); url_encode(e2,400,val); for(int i=0;e1[i]&&n<cap-2;i++) q[n++]=e1[i]; q[n++]='='; for(int i=0;e2[i]&&n<cap-2;i++) q[n++]=e2[i]; } }
    if(c->fc) collect_form(c,clicked,q,cap,n); } }
static bool build_submit_url(Node* form,Node* clicked,char* out,int cap){
  cs act=attr(form,"action"); char base[400]; resolve(cur_url,act?act:"",base,400); if(!base[0]) return false; for(char* p=base;*p;p++) if(*p=='#'){ *p=0; break; } for(char* p=base;*p;p++) if(*p=='?'){ *p=0; break; }
  char q[900]; int n=0; collect_form(form,clicked,q,900,n); q[n]=0; Str dummy; (void)dummy; int o=0; for(char* p=base;*p&&o<cap-4;p++) out[o++]=*p; out[o++]='?'; for(int i=0;i<n&&o<cap-1;i++) out[o++]=q[i]; out[o]=0; return true; }

// ------------------------------------------------------------------ the app
struct Tab { char url[320]; char title[48]; char hist[10][320]; int hn, hi; int scroll; };
static Tab tabs[4]; static int ntabs=1, curtab=0; static bool booted;
static void hist_push(Tab& t,cs url){ if(t.hn>0&&t.hi>=0&&str_eq(t.hist[t.hi],url)) return; if(t.hi<t.hn-1) t.hn=t.hi+1; if(t.hn>=10){ for(int i=1;i<10;i++) memcpy(t.hist[i-1],t.hist[i],320); t.hn=9; } str_cpy(t.hist[t.hn++],url,320); t.hi=t.hn-1; }
static void search_or_url(cs in,char* out,int cap){
  char b[320]; str_cpy(b,in,320); int n=str_len(b); while(n>0&&isws(b[n-1])) b[--n]=0; cs s=b; while(isws(*s)) s++;
  if(!*s){ str_cpy(out,"about:home",cap); return; }
  if(istarts(s,"http://")||istarts(s,"https://")||str_eq(s,"about:home")){ str_cpy(out,s,cap); return; }
  bool hasSpace=false, hasDot=false; for(cs p=s;*p;p++){ if(isws(*p)) hasSpace=true; if(*p=='.') hasDot=true; }
  if(!hasSpace&&(hasDot||istarts(s,"localhost"))){ Str t; t.s("https://"); str_cpy(out,"https://",cap); int k=8; for(cs p=s;*p&&k<cap-1;p++) out[k++]=*p; out[k]=0; return; }
  char enc[300]; url_encode(enc,300,s); str_cpy(out,"https://html.duckduckgo.com/html/?q=",cap); int k=str_len(out); for(int i=0;enc[i]&&k<cap-1;i++) out[k++]=enc[i]; out[k]=0; }
static void host_of(cs url,char* out,int cap){ out[0]=0; cs p=url; if(str_eq(url,"about:home")){ str_cpy(out,"Fly Browser",cap); return; } if(istarts(p,"https://")) p+=8; else if(istarts(p,"http://")) p+=7; int k=0; if(istarts(p,"www.")) p+=4; while(*p&&*p!='/'&&k<cap-1) out[k++]=*p++; while(*p&&k<cap-1) out[k++]=*p++; out[k]=0; }
static void bookmark_add(){ if(str_eq(cur_url,"about:home")) return; char line[420]; Str t; (void)t; int n=0; for(cs p=cur_url;*p&&n<330;p++) line[n++]=*p; line[n++]='\t'; for(cs p=title_buf[0]?title_buf:cur_url;*p&&n<400;p++) line[n++]=(*p=='\n'||*p=='\t')?' ':*p; line[n++]='\n'; line[n]=0; fs_write("/sd/bookmarks.txt",line,n,true); notify("Bookmarked",title_buf[0]?title_buf:cur_url); }
static void navigate(cs url,bool push){
  Tab& t=tabs[curtab]; scroll_y=0; if(!load_page(url,true)){ message("Out of memory","Close some apps or tabs and try again."); return; }
  if(push) hist_push(t,cur_url); str_cpy(t.url,cur_url,320); str_cpy(t.title,title_buf[0]?title_buf:cur_url,48); }
static void start_image_if_idle(int top,int vh,bool& relayoutNeeded);
static Node* img_inflight; static u32 last_relayout;
static void image_pump(int top,int vh,bool& needRelayout){
  (void)top;
  if(img_inflight){ int st=(int)reg(R_NET_STATE); if(st==1) return; Img* im=img_inflight->img; if(st==2&&(int)reg(R_NET_KIND)==3){ int w=(int)reg(R_NET_W), h=(int)reg(R_NET_H); u32 bytes=(u32)w*h*4;
        u32* px=bytes&&bytes<2500000?(u32*)kalloc(bytes):0; if(px&&heap_free()>1500000){ reg(R_NET_DST)=(u32)px; reg(R_NET_OFF)=0; reg(R_NET_GO)=bytes; bool known=img_inflight->st&&false; (void)known; im->px=px; im->w=w; im->h=h; im->st=2;
          cs aw=attr(img_inflight,"width"), ah=attr(img_inflight,"height"); Style* is=img_inflight->st; if(!((aw&&ah)||(is&&is->w.u&&is->h.u))) needRelayout=true; } else { if(px) kfree(px); im->st=3; } }
      else im->st=3; img_inflight=0; return; }
  int W=SW(); int dpi=(int)reg(R_DPI); if(dpi<=0) dpi=320;
  for(int i=0;i<ndl;i++){ DI* d=&dl[i]; if(d->k!=K_IMG||!d->node->img) continue; Img* im=d->node->img; if(im->st!=0) continue;
    if(d->y+d->h<scroll_y-300||d->y>scroll_y+vh+900) continue; int mw=d->w*dpi/160; if(mw>900) mw=900; if(mw<8) mw=8; (void)W;
    if(!fetch_cmd("AT+IMG=",mw,im->url)){ im->st=3; continue; } im->st=1; img_inflight=d->node; return; } }
static void tabs_menu(){
  cs it[6]; static char lab[4][60]; int n=0; for(int i=0;i<ntabs;i++){ Str s; s.d(i+1).s(i==curtab?"  * ":"  ").s(tabs[i].title[0]?tabs[i].title:"New tab"); str_cpy(lab[i],s.b,60); it[n++]=lab[i]; }
  if(ntabs<4) it[n++]="New tab"; it[n++]="Close this tab"; int a=menu("Tabs",it,n);
  if(a<0) return;
  if(a<ntabs){ if(a!=curtab){ tabs[curtab].scroll=scroll_y; curtab=a; navigate(tabs[a].url[0]?tabs[a].url:"about:home",false); scroll_y=tabs[a].scroll; } return; }
  bool canNew=ntabs<4; if(canNew&&a==ntabs){ tabs[curtab].scroll=scroll_y; curtab=ntabs++; memset(&tabs[curtab],0,sizeof(Tab)); tabs[curtab].hi=-1; navigate("about:home",true); return; }
  if(ntabs>1){ for(int i=curtab;i<ntabs-1;i++) tabs[i]=tabs[i+1]; ntabs--; if(curtab>=ntabs) curtab=ntabs-1; navigate(tabs[curtab].url[0]?tabs[curtab].url:"about:home",false); } else navigate("about:home",true); }
static void go_hist(int d){ Tab& t=tabs[curtab]; int ni=t.hi+d; if(ni<0||ni>=t.hn) return; t.hi=ni; navigate(t.hist[ni],false); }
static void apply_zoom(int z){ if(z<60) z=60; if(z>200) z=200; zoom=z; restyle_and_layout(); }
static void page_info(){
  Str s; s.s("Size: ").d((int)ar_used/1024).s(" KB, ").d(nodes_n).s(" nodes, ").d(ndl).s(" boxes\nZoom: ").d(zoom).s("%\nLoaded in ").d((int)(millis()-load_t0)).s(" ms"); char t[420]; int n=0; for(cs p=cur_url;*p&&n<300;p++) t[n++]=*p; t[n++]='\n'; t[n++]='\n'; for(cs p=s.b;*p&&n<418;p++) t[n++]=*p; t[n]=0; message("Page info",t); }
static void browser_menu(){
  static const char* const it[]={"New tab","Bookmark this page","Bookmarks","Zoom in","Zoom out","Copy address","Page info","Wi-Fi settings"}; static const int ic[]={I_PLUS,I_NOTE,I_FOLDER,I_SEARCH,I_SEARCH,I_FILE,I_GEAR,I_GLOBE};
  int a=menu("Browser",it,8,ic);
  if(a==0&&ntabs<4){ tabs[curtab].scroll=scroll_y; curtab=ntabs++; memset(&tabs[curtab],0,sizeof(Tab)); tabs[curtab].hi=-1; navigate("about:home",true); }
  else if(a==1) bookmark_add(); else if(a==2){ navigate("about:home",true); } else if(a==3) apply_zoom(zoom+15); else if(a==4) apply_zoom(zoom-15);
  else if(a==5){ reg(R_CLIP_SET)=(u32)cur_url; notify("Copied","Address copied."); } else if(a==6) page_info(); else if(a==7) wifi_screen(); }
static void click_ctrl(Node* n){
  cs t=attr(n,"type"); Node* form=find_form(n); char buf[132]; cs title=attr(n,"placeholder"); if(!title) title=attr(n,"name"); if(!title) title="Edit";
  if(n->tag==TG_INPUT&&t&&ieq(t,"checkbox")){ n->chk^=1; return; }
  if(n->tag==TG_INPUT&&t&&ieq(t,"radio")){ cs nm=attr(n,"name"); if(form&&nm){ struct R{ static void clr(Node* p,cs nm,Node* keep){ for(Node* c=p->fc;c;c=c->nx){ if(c->tag==TG_INPUT&&c!=keep){ cs tn=attr(c,"name"), tt=attr(c,"type"); if(tn&&tt&&ieq(tt,"radio")&&str_eq(tn,nm)) c->chk=0; } if(c->fc) clr(c,nm,keep); } } }; R::clr(form,nm,n); } n->chk=1; return; }
  if(n->tag==TG_INPUT&&t&&(ieq(t,"submit")||ieq(t,"image"))){ char u[1500]; if(form&&build_submit_url(form,n,u,1500)){ char* f=u; navigate(f,true); } return; }
  if(n->tag==TG_INPUT&&t&&ieq(t,"reset")){ return; }
  if(n->tag==TG_SELECT){ static const char* opts[24]; static char labs[24][48]; static char vals[24][64]; int k=0; for(Node* c=n->fc;c&&k<24;c=c->nx){ Node* o=c; if(o->tag!=TG_OPTION) { for(Node* q=o->fc;q&&k<24;q=q->nx){ if(q->tag!=TG_OPTION) continue; Node* tx=q->fc; cs lab=tx&&tx->type==N_TEXT?tx->text:""; cs v=attr(q,"value"); str_cpy(labs[k],lab,48); str_cpy(vals[k],v?v:lab,64); opts[k]=labs[k]; k++; } continue; }
        Node* tx=o->fc; cs lab=tx&&tx->type==N_TEXT?tx->text:""; cs v=attr(o,"value"); str_cpy(labs[k],lab,48); str_cpy(vals[k],v?v:lab,64); opts[k]=labs[k]; k++; }
    if(k){ int a=menu(title,opts,k); if(a>=0&&n->val){ str_cpy(n->val,vals[a],60); str_cpy(n->val+64,labs[a],64); } } return; }
  if(n->tag==TG_INPUT||n->tag==TG_TEXTAREA){ str_cpy(buf,n->val?n->val:"",132); int mode=t&&ieq(t,"number")?1:0; if(prompt(title,buf,130,mode)){ if(n->val){ str_cpy(n->val,buf,131); }
      if(n->tag==TG_INPUT&&form){ int texts=0, subs=0; struct C{ static void cnt(Node* p,int& tx,int& sb){ for(Node* c=p->fc;c;c=c->nx){ if(c->tag==TG_INPUT){ cs tt=attr(c,"type"); if(!tt||ieq(tt,"text")||ieq(tt,"search")||ieq(tt,"email")||ieq(tt,"url")||ieq(tt,"password")||ieq(tt,"number")||ieq(tt,"tel")) tx++; else if(ieq(tt,"submit")) sb++; } if(c->tag==TG_BUTTON) sb++; if(c->fc) cnt(c,tx,sb); } } }; C::cnt(form,texts,subs);
        if(texts==1){ char u[1500]; if(build_submit_url(form,0,u,1500)) navigate(u,true); } } } return; }
}
static void on_tap_page(int px,int py){
  int ax=px, ay=py+scroll_y; for(int i=ndl-1;i>=0;i--){ DI* d=&dl[i]; if(ax<d->x||ax>=d->x+d->w||ay<d->y||ay>=d->y+d->h) continue;
    if(d->k==K_CTRL){ click_ctrl(d->node); return; }
    if(d->link&&(d->k==K_TEXT||d->k==K_IMG||d->k==K_RECT)){ Node* l=d->link;
      if(l->tag==TG_A){ cs href=attr(l,"href"); if(href){ char u[400]; resolve(cur_url,href,u,400); if(u[0]){ bool same=true; for(int q=0;u[q]||cur_url[q];q++) if(u[q]!=cur_url[q]){ same=false; break; } if(!same||!str_eq(u,cur_url)){ if(href[0]=='#'){ return; } navigate(u,true); } } } return; }
      if(l->tag==TG_BUTTON){ cs t=attr(l,"type"); if(!t||ieq(t,"submit")){ Node* f=find_form(l); char u[1500]; if(f&&build_submit_url(f,l,u,1500)) navigate(u,true); } return; } } } }
void app_web(){
  ui_reset(); ar_b=0; root=0; ndl=0; img_inflight=0; ntabs=1; curtab=0; memset(tabs,0,sizeof tabs); tabs[0].hi=-1; zoom=100; nwc=0;   // every launch starts clean: the heap is freed when the task ends
  dlcap=24000; dl=(DI*)kalloc(sizeof(DI)*dlcap); if(!dl){ message("Out of memory","Close an app and try again."); return; }
  vw_dp=SW(); vh_dp=SH(); int lastW=SW();
  if(!root) navigate("about:home",true); else restyle_and_layout();
  bool needRelayout=false;
  for(;;){
    int W=SW(), H=SH(); int top=page(0); (void)H;
    int tbH=44, bt=top; int vtop=bt+tbH, vh=bottom()-vtop;
    if(W!=lastW){ lastW=W; restyle_and_layout(); }
    // content first, toolbar on top
    int maxs=page_h-vh; if(maxs<0) maxs=0; scroll_y-=in.scroll; if(in.key==K_DOWN) scroll_y+=60; if(in.key==K_UP) scroll_y-=60;
    if(scroll_y>maxs) scroll_y=maxs; if(scroll_y<0) scroll_y=0;
    paint(vtop,vh);
    if(maxs>0){ int bh=vh*vh/(page_h>0?page_h:1); if(bh<24) bh=24; int by=vtop+(vh-bh)*scroll_y/maxs; g_rect(W-4,by,3,bh,1,0x66000000); }
    // toolbar
    g_rect(0,bt,W,tbH,0,0xFFFFFFFF); g_rect(0,bt+tbH-1,W,1,0,0xFFE2E4EC);
    bool narrow=W<380; int bwid=narrow?34:38; int x=4; bool canB=tabs[curtab].hi>0, canF=tabs[curtab].hi<tabs[curtab].hn-1;
    icon_n("arrow-left",x+bwid/2,bt+22,18,canB?0xFF30303a:0xFFB5B7C2); if(hit(x,bt,bwid,tbH)&&canB){ go_hist(-1); continue; } x+=bwid;
    if(!narrow){ icon_n("arrow-right",x+bwid/2,bt+22,18,canF?0xFF30303a:0xFFB5B7C2); if(hit(x,bt,bwid,tbH)&&canF){ go_hist(1); continue; } x+=bwid; }
    int rx=W-4; int mbx=rx-bwid; icon_n("three-dots-vertical",mbx+bwid/2,bt+22,18,0xFF30303a); if(hit(mbx,bt,bwid,tbH)){ browser_menu(); continue; }
    int tbx=mbx-bwid; g_rect(tbx+bwid/2-9,bt+13,18,18,5,0xFF30303a); g_rect(tbx+bwid/2-7,bt+15,14,14,3,0xFFFFFFFF); { Str c; c.d(ntabs); g_center(tbx+bwid/2,bt+14,c.b,11,0xFF30303a,FACE_BOLD); } if(hit(tbx,bt,bwid,tbH)){ tabs_menu(); continue; }
    int ax=x+2, aw=tbx-ax-2; g_rect(ax,bt+6,aw,32,16,0xFFF0F1F6);
    bool secure=istarts(cur_url,"https://"); bool home=str_eq(cur_url,"about:home"); char host[80]; host_of(cur_url,host,80);
    icon_n(home?"search":secure?"lock-fill":"unlock-fill",ax+17,bt+22,13,secure||home?0xFF3E8E5B:0xFFC25B3A); g_text(ax+32,bt+12,home?"Search or type address":host,14,home?0xFF8A8DA0:0xFF30303a,FACE_UI,aw-58);
    icon_n("arrow-clockwise",ax+aw-17,bt+22,14,0xFF666a7a);
    if(hit(ax+aw-34,bt,34,tbH)){ navigate(cur_url,false); continue; }
    if(hit(ax,bt,aw-34,tbH)){ char buf[320]; str_cpy(buf,home?"":cur_url,320); if(prompt("Search or enter address",buf,300,0)){ char u[400]; search_or_url(buf,u,400); navigate(u,true); } continue; }
    // page taps
    if(in.tap&&in.y>=vtop&&in.y<vtop+vh){ int tx=in.x, ty=in.y-vtop; in.tap=false; on_tap_page(tx,ty); continue; }
    // lazy images
    needRelayout=false; image_pump(vtop,vh,needRelayout); if(needRelayout&&millis()-last_relayout>500){ last_relayout=millis(); restyle_and_layout(); }
    if(!frame()){ Tab& t=tabs[curtab]; if(t.hi>0){ go_hist(-1); continue; } if(img_inflight){ modem("AT+FETCHCANCEL"); img_inflight=0; } return; }
  }
}
