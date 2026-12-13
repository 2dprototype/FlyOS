// Host services for the OS drivers: HTTPS fetch + image decode (browser), Wi-Fi control, DNS/ping, Bluetooth probe.
// Everything slow runs on a worker thread; the OS polls registers/AT commands, so the emulator never stalls.
#pragma once
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <string>
#include <vector>
#include "net.h"
#define STB_IMAGE_IMPLEMENTATION
#define STBI_NO_STDIO
#define STBI_NO_LINEAR
#define STBI_NO_HDR
#include "../third_party/stb/stb_image.h"
#ifdef _WIN32
  #include <winhttp.h>
  #ifndef WINHTTP_OPTION_DECOMPRESSION
    #define WINHTTP_OPTION_DECOMPRESSION 118
    #define WINHTTP_DECOMPRESSION_FLAG_ALL 3
  #endif
#endif

#ifdef _WIN32
static DWORD WINAPI job_tramp(LPVOID q){ auto* fn=(std::function<void()>*)q; (*fn)(); delete fn; return 0; }
#endif
inline void spawn_job(std::function<void()> f){
  auto* p=new std::function<void()>(std::move(f));
#ifdef _WIN32
  CreateThread(0,0,job_tramp,p,0,0);
#else
  std::thread([p]{ (*p)(); delete p; }).detach();
#endif
}
static inline std::string trim_(std::string s){ size_t a=s.find_first_not_of(" \t\r\n"), z=s.find_last_not_of(" \t\r\n"); return a==std::string::npos?"":s.substr(a,z-a+1); }
static inline bool safe_arg(const std::string& s,bool allowSpace=true){      // for anything that reaches a shell
  if(s.empty()||s.size()>64) return false;
  for(unsigned char c:s){ if(c<32||c==127) return false; if(strchr("\"'`$%&|<>^\\;(){}!*?~",c)) return false; if(c==' '&&!allowSpace) return false; }
  return true; }
static inline std::string xml_esc(const std::string& s){ std::string o; for(char c:s){ switch(c){ case '&':o+="&amp;";break; case '<':o+="&lt;";break; case '>':o+="&gt;";break; case '"':o+="&quot;";break; case '\'':o+="&apos;";break; default:o+=c; } } return o; }

// ------------------------------------------------------------------ fetch
struct Fetch {
  std::atomic<int> state{0}, gen{0};            // 0 idle 1 busy 2 done 3 failed; gen drops results of cancelled jobs
  std::string body; int kind=0, w=0, h=0; std::vector<uint32_t> px;
  static bool parse(const std::string& url,bool& https,std::string& host,int& port,std::string& path){
    size_t i=0; https=false; port=80;
    if(url.compare(0,8,"https://")==0){ https=true; port=443; i=8; } else if(url.compare(0,7,"http://")==0) i=7; else return false;
    size_t e=url.find_first_of("/?#",i); std::string hp=url.substr(i,e==std::string::npos?std::string::npos:e-i);
    path=e==std::string::npos?"/":url.substr(e); if(path[0]!='/') path="/"+path; size_t h=path.find('#'); if(h!=std::string::npos) path.resize(h);
    size_t c=hp.rfind(':'); if(c!=std::string::npos){ port=atoi(hp.c_str()+c+1); hp.resize(c); } host=hp; return !host.empty()&&host.size()<200; }
  static bool http(const std::string& url,std::string& out,std::string& ctype){
    const char* root=getenv("FLYOS_TESTROOT");                    // offline test sites for the headless runner
    if(root&&url.compare(0,16,"http://fly.test/")==0){ std::string p=std::string(root)+"/"+url.substr(16); size_t q=p.find_first_of("?#"); if(q!=std::string::npos) p.resize(q);
      if(p.find("..")!=std::string::npos) return false; FILE* f=fopen(p.c_str(),"rb"); if(!f) return false; char b[4096]; size_t n; while((n=fread(b,1,sizeof b,f))>0) out.append(b,n); fclose(f);
      size_t d=p.rfind('.'); std::string e=d==std::string::npos?"":p.substr(d); ctype=e==".css"?"text/css":e==".png"?"image/png":e==".jpg"?"image/jpeg":e==".gif"?"image/gif":"text/html"; return true; }
    bool https; std::string host,path; int port; if(!parse(url,https,host,port,path)) return false;
#ifdef _WIN32
    std::wstring wh(host.begin(),host.end()), wp(path.begin(),path.end());
    HINTERNET s=WinHttpOpen(L"Mozilla/5.0 (FlyOS 3; FlyBrowser) AppleWebKit/537.36",WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,0,0,0); if(!s) return false;
    DWORD dec=WINHTTP_DECOMPRESSION_FLAG_ALL; WinHttpSetOption(s,WINHTTP_OPTION_DECOMPRESSION,&dec,sizeof dec);
    WinHttpSetTimeouts(s,5000,5000,8000,12000);
    HINTERNET c=WinHttpConnect(s,wh.c_str(),(INTERNET_PORT)port,0); HINTERNET r=0; bool ok=false;
    if(c){ r=WinHttpOpenRequest(c,L"GET",wp.c_str(),0,WINHTTP_NO_REFERER,WINHTTP_DEFAULT_ACCEPT_TYPES,https?WINHTTP_FLAG_SECURE:0);
      if(r){ const wchar_t* hd=L"Accept: text/html,text/css,image/*,*/*;q=0.8\r\nAccept-Language: en\r\n";
        if(WinHttpSendRequest(r,hd,(DWORD)-1,0,0,0,0)&&WinHttpReceiveResponse(r,0)){
          DWORD sc=0,sz=sizeof sc; WinHttpQueryHeaders(r,WINHTTP_QUERY_STATUS_CODE|WINHTTP_QUERY_FLAG_NUMBER,0,&sc,&sz,0);
          wchar_t ct[128]={0}; sz=sizeof ct; if(WinHttpQueryHeaders(r,WINHTTP_QUERY_CONTENT_TYPE,0,ct,&sz,0)) for(int i=0;ct[i];i++) ctype+=(char)ct[i];
          DWORD n; char b[8192]; while(out.size()<(3u<<20)&&WinHttpReadData(r,b,sizeof b,&n)&&n) out.append(b,n);
          ok=sc>=200&&sc<400; } } }
    if(r) WinHttpCloseHandle(r); if(c) WinHttpCloseHandle(c); WinHttpCloseHandle(s); return ok;
#else
    for(unsigned char ch:url) if(ch<33||strchr("'\"`$\\;|&<>(){}",ch)) return false;
    char tmp[]="/tmp/flyfetchXXXXXX"; int fd=mkstemp(tmp); if(fd<0) return false; close(fd);
    std::string cmd="curl -sL --compressed -m 15 --max-filesize 3000000 -A 'Mozilla/5.0 (FlyOS 3; FlyBrowser)' -o "+std::string(tmp)+" -w '%{http_code} %{content_type}' '"+url+"' 2>/dev/null";
    std::string r=HostMon::sh(cmd.c_str()); int code=atoi(r.c_str()); size_t sp=r.find(' '); ctype=sp==std::string::npos?"":trim_(r.substr(sp+1));
    FILE* f=fopen(tmp,"rb"); if(f){ char b[4096]; size_t n; while(out.size()<(3u<<20)&&(n=fread(b,1,sizeof b,f))>0) out.append(b,n); fclose(f); } remove(tmp); return code>=200&&code<400;
#endif
  }
  void start(const std::string& url,int maxw){                  // maxw>0: want a decoded image
    int g=++gen; state=1; body.clear(); px.clear(); kind=0; w=h=0;
    spawn_job([this,url,maxw,g]{
      std::string out,ct; bool ok=http(url,out,ct); std::vector<uint32_t> px_; std::string body_; int kind_=0,w_=0,h_=0;
      for(char& c:ct) c=(char)tolower((unsigned char)c);
      if(ok&&maxw>0){ int iw,ih,n; unsigned char* d=stbi_load_from_memory((const unsigned char*)out.data(),(int)out.size(),&iw,&ih,&n,4);
        if(!d){ ok=false; } else {
          int ow=iw,oh=ih; if(ow>maxw){ oh=std::max(1,ih*maxw/iw); ow=maxw; } if(oh>1200){ ow=std::max(1,ow*1200/oh); oh=1200; }
          px_.assign((size_t)ow*oh,0);
          for(int y=0;y<oh;y++) for(int x=0;x<ow;x++){            // box filter
            int x0=x*iw/ow, x1=std::max(x0+1,(x+1)*iw/ow), y0=y*ih/oh, y1=std::max(y0+1,(y+1)*ih/oh); unsigned a=0,r=0,g2=0,b=0,cnt=0;
            for(int yy=y0;yy<y1;yy++) for(int xx=x0;xx<x1;xx++){ unsigned char* p=d+((size_t)yy*iw+xx)*4; a+=p[3]; r+=p[0]*p[3]; g2+=p[1]*p[3]; b+=p[2]*p[3]; cnt++; }
            unsigned A=a/cnt; if(a){ r/=a; g2/=a; b/=a; } px_[(size_t)y*ow+x]=(A<<24)|(r<<16)|(g2<<8)|b; }
          stbi_image_free(d); w_=ow; h_=oh; kind_=3; } }
      else if(ok){ kind_=ct.find("css")!=std::string::npos?2:(ct.find("html")!=std::string::npos||ct.find("text")!=std::string::npos||ct.empty())?1:4; body_=std::move(out); }
      if(g!=gen) return; px=std::move(px_); body=std::move(body_); kind=kind_; w=w_; h=h_; state=ok?2:3; });
  }
  uint32_t size() const { return kind==3?(uint32_t)px.size()*4:(uint32_t)body.size(); }
  const uint8_t* data() const { return kind==3?(const uint8_t*)px.data():(const uint8_t*)body.data(); }
};

// ------------------------------------------------------------------ Wi-Fi
struct WifiNet { std::string ssid, sec; int sig=0; bool saved=false, open=false; };
struct Wifi {
  std::atomic<int> scan{0}, job{0};             // scan: 0 none 1 busy 2 ready | job: 0 idle 1 busy 2 ok 3 failed
  std::vector<WifiNet> nets; std::string msg; std::atomic<bool> radio{true};
  static std::string sh_(const std::string& c){ return HostMon::sh(c.c_str()); }
  void do_scan(const std::string& connected){
    if(scan==1) return; scan=1;
    spawn_job([this,connected]{
      std::vector<WifiNet> v;
#ifdef _WIN32
      std::string t=sh_("netsh wlan show networks mode=bssid 2>nul"), pr=sh_("netsh wlan show profiles 2>nul");
      WifiNet cur; bool have=false; size_t i=0;
      while(i<t.size()){ size_t e=t.find('\n',i); std::string ln=trim_(t.substr(i,e==std::string::npos?std::string::npos:e-i)); i=e==std::string::npos?t.size():e+1;
        size_t c=ln.find(':'); if(c==std::string::npos) continue; std::string k=trim_(ln.substr(0,c)), val=trim_(ln.substr(c+1));
        if(k.compare(0,4,"SSID")==0&&k.find("BSSID")==std::string::npos){ if(have&&!cur.ssid.empty()) v.push_back(cur); cur=WifiNet(); cur.ssid=val; have=true; }
        else if(k=="Authentication"){ cur.sec=val; cur.open=val=="Open"; }
        else if(k=="Signal"&&cur.sig==0) cur.sig=atoi(val.c_str()); }
      if(have&&!cur.ssid.empty()) v.push_back(cur);
      for(auto& n:v) n.saved=pr.find(": "+n.ssid+"\n")!=std::string::npos||pr.find(": "+n.ssid+"\r")!=std::string::npos;
#else
      if(getenv("FLYOS_FAKE_WIFI")){ v={{"Home-5G","WPA2-Personal",92,true,false},{"Cafe Guest","Open",71,false,true},{"Office","WPA3-Personal",58,false,false},{"FlyNet","WPA2-Personal",34,false,false},{"Neighbour","WPA2-Personal",12,false,false}}; }
#endif
      std::sort(v.begin(),v.end(),[&](const WifiNet& a,const WifiNet& b){ if((a.ssid==connected)!=(b.ssid==connected)) return a.ssid==connected; return a.sig>b.sig; });
      nets=std::move(v); scan=2; });
  }
  void connect(const std::string& ssid,const std::string& pass,const std::string& sec){
    if(job==1) return; job=1;
    if(!safe_arg(ssid)||(pass.size()&&(pass.size()<8||pass.size()>63))){ msg=pass.size()?"Password must be 8 to 63 characters":"Name has unsupported characters"; job=3; return; }
    spawn_job([=]{
#ifdef _WIN32
      bool ok=false;
      if(!pass.empty()||sec=="Open"){
        std::string auth=sec=="Open"?"open":sec.find("WPA3")!=std::string::npos?"WPA3SAE":"WPA2PSK", enc=sec=="Open"?"none":"AES";
        std::string x="<?xml version=\"1.0\"?><WLANProfile xmlns=\"http://www.microsoft.com/networking/WLAN/profile/v1\"><name>"+xml_esc(ssid)+"</name><SSIDConfig><SSID><name>"+xml_esc(ssid)+"</name></SSID></SSIDConfig><connectionType>ESS</connectionType><connectionMode>auto</connectionMode><MSM><security><authEncryption><authentication>"+auth+"</authentication><encryption>"+enc+"</encryption><useOneX>false</useOneX></authEncryption>";
        if(sec!="Open") x+="<sharedKey><keyType>passphrase</keyType><protected>false</protected><keyMaterial>"+xml_esc(pass)+"</keyMaterial></sharedKey>";
        x+="</security></MSM></WLANProfile>";
        char tp[MAX_PATH]; GetTempPathA(MAX_PATH,tp); std::string f=std::string(tp)+"flyos_wifi.xml"; FILE* fp=fopen(f.c_str(),"wb");
        if(fp){ fwrite(x.data(),1,x.size(),fp); fclose(fp); sh_("netsh wlan add profile filename=\""+f+"\" user=current 2>nul"); remove(f.c_str()); } }
      std::string r=sh_("netsh wlan connect name=\""+ssid+"\" 2>&1"); ok=r.find("successfully")!=std::string::npos;
      msg=ok?"Connecting":"Could not connect"; job=ok?2:3;
#else
      if(getenv("FLYOS_FAKE_WIFI")){ std::this_thread::sleep_for(std::chrono::milliseconds(900)); msg="Connected"; job=2; } else { msg="Wi-Fi control needs Windows"; job=3; }
#endif
    }); }
  void disconnect(){ job=1; spawn_job([this]{
#ifdef _WIN32
    sh_("netsh wlan disconnect 2>nul");
#endif
    msg="Disconnected"; job=2; }); }
  void forget(const std::string& ssid){ if(!safe_arg(ssid)){ job=3; return; } job=1; spawn_job([this,ssid]{
#ifdef _WIN32
    sh_("netsh wlan delete profile name=\""+ssid+"\" 2>nul");
#endif
    msg="Forgotten"; job=2; }); }
};

// ------------------------------------------------------------------ misc probes
struct Probe {
  std::atomic<int> bt{-1}; std::string btname;
  void start(){ spawn_job([this]{
#ifdef _WIN32
    std::string r=HostMon::sh("powershell -NoProfile -Command \"(Get-PnpDevice -Class Bluetooth -Status OK -ErrorAction SilentlyContinue | Select-Object -First 1).FriendlyName\" 2>nul");
    btname=trim_(r); bt=btname.empty()?0:1;
#else
    bt=getenv("FLYOS_FAKE_WIFI")?1:0; if(bt) btname="Bluetooth Adapter";
#endif
  }); }
};
static inline std::string dns_lookup(const std::string& host){
  if(!safe_arg(host,false)) return ""; addrinfo hints{}, *res=nullptr; hints.ai_family=AF_INET; hints.ai_socktype=SOCK_STREAM;
  if(getaddrinfo(host.c_str(),0,&hints,&res)||!res) return ""; char b[24]=""; inet_ntop(AF_INET,&((sockaddr_in*)res->ai_addr)->sin_addr,b,sizeof b); freeaddrinfo(res); return b; }
