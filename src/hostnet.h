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
  #include <wlanapi.h>
  #ifndef WLAN_AVAILABLE_NETWORK_HAS_PROFILE
    #define WLAN_AVAILABLE_NETWORK_HAS_PROFILE 0x00000002
  #endif
  #ifndef WLAN_AVAILABLE_NETWORK_INCLUDE_ALL_ADHOC_PROFILES
    #define WLAN_AVAILABLE_NETWORK_INCLUDE_ALL_ADHOC_PROFILES 0x00000001
  #endif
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
  static bool decode_image(const unsigned char* data,size_t n,int maxw,std::vector<uint32_t>& px_,int& w_,int& h_){
    int iw,ih,nn; unsigned char* d=stbi_load_from_memory(data,(int)n,&iw,&ih,&nn,4); if(!d) return false;
    int ow=iw,oh=ih; if(ow>maxw){ oh=std::max(1,ih*maxw/iw); ow=maxw; } if(oh>1200){ ow=std::max(1,ow*1200/oh); oh=1200; }
    px_.assign((size_t)ow*oh,0);
    for(int y=0;y<oh;y++) for(int x=0;x<ow;x++){            // box filter
      int x0=x*iw/ow, x1=std::max(x0+1,(x+1)*iw/ow), y0=y*ih/oh, y1=std::max(y0+1,(y+1)*ih/oh); unsigned a=0,r=0,g2=0,b=0,cnt=0;
      for(int yy=y0;yy<y1;yy++) for(int xx=x0;xx<x1;xx++){ unsigned char* p=d+((size_t)yy*iw+xx)*4; a+=p[3]; r+=p[0]*p[3]; g2+=p[1]*p[3]; b+=p[2]*p[3]; cnt++; }
      unsigned A=a/cnt; if(a){ r/=a; g2/=a; b/=a; } px_[(size_t)y*ow+x]=(A<<24)|(r<<16)|(g2<<8)|b; }
    stbi_image_free(d); w_=ow; h_=oh; return true; }
  void start(const std::string& url,int maxw){                  // maxw>0: want a decoded image
    int g=++gen; state=1; body.clear(); px.clear(); kind=0; w=h=0;
    spawn_job([this,url,maxw,g]{
      std::string out,ct; bool ok=http(url,out,ct); std::vector<uint32_t> px_; std::string body_; int kind_=0,w_=0,h_=0;
      for(char& c:ct) c=(char)tolower((unsigned char)c);
      if(ok&&maxw>0){ if(!decode_image((const unsigned char*)out.data(),out.size(),maxw,px_,w_,h_)) ok=false; else kind_=3; }
      else if(ok){ kind_=ct.find("css")!=std::string::npos?2:(ct.find("html")!=std::string::npos||ct.find("text")!=std::string::npos||ct.empty())?1:4; body_=std::move(out); }
      if(g!=gen) return; px=std::move(px_); body=std::move(body_); kind=kind_; w=w_; h=h_; state=ok?2:3; });
  }
  void start_image_bytes(std::vector<uint8_t> bytes,int maxw){  // cover art and local images
    int g=++gen; state=1; body.clear(); px.clear(); kind=0; w=h=0;
    spawn_job([this,g,maxw,b=std::move(bytes)]{ std::vector<uint32_t> px_; int w_=0,h_=0; bool ok=decode_image(b.data(),b.size(),maxw,px_,w_,h_); if(g!=gen) return; px=std::move(px_); kind=3; w=w_; h=h_; state=ok?2:3; }); }
  void start_file(const std::string& full,uint64_t off,uint64_t len){
    int g=++gen; state=1; body.clear(); px.clear(); kind=0; w=h=0;
    spawn_job([this,g,full,off,len]{ std::string b; bool ok=false; FILE* f=fopen(full.c_str(),"rb"); if(f){ fseek(f,0,SEEK_END); long long sz=ftell(f); if((long long)off<=sz){ fseek(f,(long)off,SEEK_SET); uint64_t want=std::min<uint64_t>(len?len:(uint64_t)sz,std::min<uint64_t>((uint64_t)sz-off,24u<<20)); b.resize(want); size_t got=fread(&b[0],1,want,f); b.resize(got); ok=true; } fclose(f); }
      if(g!=gen) return; body=std::move(b); kind=4; state=ok?2:3; }); }
  uint32_t size() const { return kind==3?(uint32_t)px.size()*4:(uint32_t)body.size(); }
  const uint8_t* data() const { return kind==3?(const uint8_t*)px.data():(const uint8_t*)body.data(); }
};

// ------------------------------------------------------------------ Wi-Fi
// Windows: talks to the WLAN service directly (wlanapi). No shell, no text parsing, so it works on every language of
// Windows, with any SSID or password characters, and without administrator rights.
struct WifiNet { std::string ssid, sec; int sig=0; bool saved=false, open=false; };
#ifdef _WIN32
struct WlanSess {
  HANDLE h=0; GUID guid{}; bool ok=false;
  WlanSess(){ DWORD v; if(WlanOpenHandle(2,0,&v,&h)!=ERROR_SUCCESS){ h=0; return; }
    PWLAN_INTERFACE_INFO_LIST l=0; if(WlanEnumInterfaces(h,0,&l)==ERROR_SUCCESS&&l){ for(DWORD i=0;i<l->dwNumberOfItems;i++){ guid=l->InterfaceInfo[i].InterfaceGuid; ok=true; if(l->InterfaceInfo[i].isState==wlan_interface_state_connected) break; } WlanFreeMemory(l); } }
  ~WlanSess(){ if(h) WlanCloseHandle(h,0); }
  bool current(std::string& ssid,int& sig){
    if(!ok) return false; PWLAN_CONNECTION_ATTRIBUTES a=0; DWORD sz=0; WLAN_OPCODE_VALUE_TYPE t;
    if(WlanQueryInterface(h,&guid,wlan_intf_opcode_current_connection,0,&sz,(PVOID*)&a,&t)!=ERROR_SUCCESS||!a) return false;
    bool c=a->isState==wlan_interface_state_connected; if(c){ ssid.assign((const char*)a->wlanAssociationAttributes.dot11Ssid.ucSSID,a->wlanAssociationAttributes.dot11Ssid.uSSIDLength); sig=(int)a->wlanAssociationAttributes.wlanSignalQuality; }
    WlanFreeMemory(a); return c; }
};
static inline std::wstring widen(const std::string& s){ if(s.empty()) return L""; int n=MultiByteToWideChar(CP_UTF8,0,s.data(),(int)s.size(),0,0); std::wstring w(n,0); MultiByteToWideChar(CP_UTF8,0,s.data(),(int)s.size(),&w[0],n); return w; }
static inline std::string profile_name(const std::string& ssid){ std::string n; for(char c:ssid) n+=strchr("\\/:*?\"<>|",c)||(unsigned char)c<32?'_':c; return n.empty()?"wifi":n; }
#endif
struct Wifi {
  std::atomic<int> scan{0}, job{0};             // scan: 0 none 1 busy 2 ready | job: 0 idle 1 busy 2 ok 3 failed
  std::vector<WifiNet> nets; std::string msg, scanmsg; std::atomic<bool> radio{true};
  void do_scan(const std::string& connected){
    if(scan==1) return; scan=1;
    spawn_job([this,connected]{
      std::vector<WifiNet> v; std::string note;
#ifdef _WIN32
      WlanSess s; if(!s.ok) note="No Wi-Fi adapter found on this PC";
      else { WlanScan(s.h,&s.guid,0,0,0); Sleep(2200);
        std::vector<std::string> prof; PWLAN_PROFILE_INFO_LIST pl=0; if(WlanGetProfileList(s.h,&s.guid,0,&pl)==ERROR_SUCCESS&&pl){ for(DWORD i=0;i<pl->dwNumberOfItems;i++){ std::wstring w(pl->ProfileInfo[i].strProfileName); int n=WideCharToMultiByte(CP_UTF8,0,w.c_str(),-1,0,0,0,0); std::string u(n>0?n-1:0,0); if(n>1) WideCharToMultiByte(CP_UTF8,0,w.c_str(),-1,&u[0],n,0,0); prof.push_back(u); } WlanFreeMemory(pl); }
        PWLAN_AVAILABLE_NETWORK_LIST l=0; DWORD r=WlanGetAvailableNetworkList(s.h,&s.guid,WLAN_AVAILABLE_NETWORK_INCLUDE_ALL_ADHOC_PROFILES,0,&l);
        if(r==ERROR_ACCESS_DENIED) note="Windows blocked the scan. Turn on Settings > Privacy > Location";
        else if(r!=ERROR_SUCCESS||!l) note="Wi-Fi scan failed (code "+std::to_string((int)r)+")";
        else { for(DWORD i=0;i<l->dwNumberOfItems;i++){ WLAN_AVAILABLE_NETWORK& e=l->Network[i]; if(!e.dot11Ssid.uSSIDLength||e.dot11BssType!=dot11_BSS_type_infrastructure) continue;
            WifiNet n; n.ssid.assign((const char*)e.dot11Ssid.ucSSID,e.dot11Ssid.uSSIDLength); n.sig=(int)e.wlanSignalQuality;
            int a=(int)e.dot11DefaultAuthAlgorithm; bool secure=e.bSecurityEnabled!=0;
            n.sec=!secure?"Open":a==DOT11_AUTH_ALGO_80211_OPEN?"WEP":a==DOT11_AUTH_ALGO_WPA_PSK?"WPA-Personal":a==DOT11_AUTH_ALGO_RSNA_PSK?"WPA2-Personal":a==9?"WPA3-Personal":a==10?"Enhanced Open":(a==DOT11_AUTH_ALGO_WPA||a==DOT11_AUTH_ALGO_RSNA||a==8)?"Enterprise":"WPA2-Personal";
            n.open=!secure; n.saved=(e.dwFlags&WLAN_AVAILABLE_NETWORK_HAS_PROFILE)!=0; if(!n.saved) for(auto& p:prof) if(p==profile_name(n.ssid)||p==n.ssid) n.saved=true;
            bool dup=false; for(auto& o:v) if(o.ssid==n.ssid){ if(n.sig>o.sig) o=n; dup=true; break; } if(!dup) v.push_back(n); }
          WlanFreeMemory(l); if(v.empty()) note="No networks in range"; } }
#else
      if(getenv("FLYOS_FAKE_WIFI")){ v={{"Home-5G","WPA2-Personal",92,true,false},{"Cafe Guest","Open",71,false,true},{"Office","WPA3-Personal",58,false,false},{"FlyNet","WPA2-Personal",34,false,false},{"Neighbour","WPA2-Personal",12,false,false}}; }
      else note="Wi-Fi control needs the Windows build";
#endif
      std::sort(v.begin(),v.end(),[&](const WifiNet& a,const WifiNet& b){ if((a.ssid==connected)!=(b.ssid==connected)) return a.ssid==connected; return a.sig>b.sig; });
      nets=std::move(v); scanmsg=note; scan=2; });
  }
  void connect(const std::string& ssid,const std::string& pass,const std::string& sec){
    if(job==1) return; job=1; msg="";
    if(ssid.empty()||ssid.size()>32){ msg="Invalid network name"; job=3; return; }
    if(sec=="Enterprise"||sec=="WEP"){ msg=sec=="WEP"?"WEP networks are not supported":"Enterprise (802.1X) networks are not supported"; job=3; return; }
    if(!pass.empty()&&(pass.size()<8||pass.size()>63)){ msg="Password must be 8 to 63 characters"; job=3; return; }
    spawn_job([=]{
#ifdef _WIN32
      WlanSess s; if(!s.ok){ msg="No Wi-Fi adapter found on this PC"; job=3; return; }
      std::string pname=profile_name(ssid); bool created=false;
      if(!pass.empty()||sec=="Open"||sec=="Enhanced Open"){
        std::string hex; char hb[4]; for(unsigned char c:ssid){ snprintf(hb,sizeof hb,"%02X",c); hex+=hb; }
        std::string auth=sec=="Open"?"open":sec=="Enhanced Open"?"OWE":sec.find("WPA3")!=std::string::npos?"WPA3SAE":sec=="WPA-Personal"?"WPAPSK":"WPA2PSK", enc=sec=="Open"?"none":sec=="WPA-Personal"?"TKIP":"AES";
        std::string x="<?xml version=\"1.0\"?><WLANProfile xmlns=\"http://www.microsoft.com/networking/WLAN/profile/v1\"><name>"+xml_esc(pname)+"</name><SSIDConfig><SSID><hex>"+hex+"</hex><name>"+xml_esc(ssid)+"</name></SSID></SSIDConfig><connectionType>ESS</connectionType><connectionMode>auto</connectionMode><MSM><security><authEncryption><authentication>"+auth+"</authentication><encryption>"+enc+"</encryption><useOneX>false</useOneX></authEncryption>";
        if(!pass.empty()) x+="<sharedKey><keyType>passphrase</keyType><protected>false</protected><keyMaterial>"+xml_esc(pass)+"</keyMaterial></sharedKey>";
        x+="</security></MSM></WLANProfile>";
        DWORD reason=0; std::wstring wx=widen(x); DWORD r=WlanSetProfile(s.h,&s.guid,WLAN_PROFILE_USER,wx.c_str(),0,TRUE,0,&reason);
        if(r!=ERROR_SUCCESS){ msg="Windows rejected the network settings (code "+std::to_string((int)r)+")"; job=3; return; } created=true; }
      std::wstring wp=widen(pname); WLAN_CONNECTION_PARAMETERS cp{}; cp.wlanConnectionMode=wlan_connection_mode_profile; cp.strProfile=wp.c_str(); cp.dot11BssType=dot11_BSS_type_infrastructure; cp.dwFlags=0;
      DWORD r=WlanConnect(s.h,&s.guid,&cp,0); if(r!=ERROR_SUCCESS){ msg="Could not start connecting (code "+std::to_string((int)r)+")"; if(created&&!pass.empty()) WlanDeleteProfile(s.h,&s.guid,wp.c_str(),0); job=3; return; }
      bool ok=false; for(int i=0;i<40&&!ok;i++){ Sleep(400); std::string cur; int sg; if(s.current(cur,sg)&&cur==ssid) ok=true; }
      if(ok){ msg="Connected"; job=2; }
      else { msg=pass.empty()?"Could not connect to this network":"Could not connect. Check the password and try again."; if(created&&!pass.empty()) WlanDeleteProfile(s.h,&s.guid,wp.c_str(),0); job=3; }
#else
      if(getenv("FLYOS_FAKE_WIFI")){ std::this_thread::sleep_for(std::chrono::milliseconds(900)); msg="Connected"; job=2; } else { msg="Wi-Fi control needs the Windows build"; job=3; }
#endif
    }); }
  void disconnect(){ job=1; spawn_job([this]{
#ifdef _WIN32
    WlanSess s; if(s.ok) WlanDisconnect(s.h,&s.guid,0);
#endif
    msg="Disconnected"; job=2; }); }
  void forget(const std::string& ssid){ job=1; spawn_job([this,ssid]{
#ifdef _WIN32
    WlanSess s; if(s.ok){ std::wstring w=widen(profile_name(ssid)); WlanDeleteProfile(s.h,&s.guid,w.c_str(),0); if(widen(ssid)!=w){ std::wstring w2=widen(ssid); WlanDeleteProfile(s.h,&s.guid,w2.c_str(),0); } }
#endif
    msg="Forgotten"; job=2; }); }
};

// ------------------------------------------------------------------ PC shared folder (/host inside the OS)
#include <filesystem>
struct HostFS {
  std::string root;                                              // empty = disabled
  bool full(const std::string& rel,std::string& out) const {
    if(root.empty()) return false; std::string r; for(char c:rel) r+=c=='\\'?'/':c;
    for(unsigned char c:r) if(c<32||c==':'||c=='*'||c=='?'||c=='"'||c=='<'||c=='>'||c=='|') return false;
    size_t i=0; while(i<r.size()){ size_t e=r.find('/',i); if(e==std::string::npos) e=r.size(); std::string seg=r.substr(i,e-i); if(seg==".."||seg==".") return false; i=e+1; }
    while(!r.empty()&&r[0]=='/') r.erase(0,1); out=root; if(!r.empty()) out+="/"+r; return true; }
  std::string ls(const std::string& rel){
    namespace fs=std::filesystem; std::string p; if(!full(rel,p)) return "ERROR\n"; std::error_code ec; std::string r; int n=0;
    for(auto& e:fs::directory_iterator(fs::u8path(p),ec)){ if(n++>500) break; std::error_code e2; bool d=e.is_directory(e2); uint64_t sz=d?0:e.file_size(e2); long long mt=0; auto t=e.last_write_time(e2); if(!e2) mt=(long long)std::chrono::duration_cast<std::chrono::seconds>(t.time_since_epoch()).count()+ (long long)0;
      std::string nm=e.path().filename().u8string(); if(nm.find('|')!=std::string::npos||nm.find('\n')!=std::string::npos) continue; r+=(d?"d|":"f|")+nm+"|"+std::to_string(sz)+"|"+std::to_string(mt)+"\n"; }
    if(ec) return "ERROR\n"; return r+"OK\n"; }
  std::string stat(const std::string& rel){ namespace fs=std::filesystem; std::string p; if(!full(rel,p)) return "ERROR\n"; std::error_code ec; auto st=fs::status(fs::u8path(p),ec); int ty=ec||!fs::exists(st)?0:fs::is_directory(st)?2:1; uint64_t sz=ty==1?fs::file_size(fs::u8path(p),ec):0; return "+HSTAT:"+std::to_string(ty)+"|"+std::to_string(sz)+"\nOK\n"; }
  bool mkdir(const std::string& rel){ namespace fs=std::filesystem; std::string p; if(!full(rel,p)) return false; std::error_code ec; return fs::create_directories(fs::u8path(p),ec)&&!ec; }
  bool del(const std::string& rel){ namespace fs=std::filesystem; std::string p; if(!full(rel,p)||p==root) return false; std::error_code ec; auto st=fs::status(fs::u8path(p),ec); if(ec||!fs::exists(st)) return false; if(fs::is_directory(st)&&!fs::is_empty(fs::u8path(p),ec)) return false; return fs::remove(fs::u8path(p),ec)&&!ec; }
  bool ren(const std::string& a,const std::string& b){ namespace fs=std::filesystem; std::string pa,pb; if(!full(a,pa)||!full(b,pb)||pa==root) return false; std::error_code ec; if(fs::exists(fs::u8path(pb),ec)) return false; fs::rename(fs::u8path(pa),fs::u8path(pb),ec); return !ec; }
  bool put(const std::string& rel,const uint8_t* d,size_t n,bool app){ std::string p; if(!full(rel,p)) return false; FILE* f=fopen(p.c_str(),app?"ab":"wb"); if(!f) return false; bool ok=!n||fwrite(d,1,n,f)==n; fclose(f); return ok; }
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
