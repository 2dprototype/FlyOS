// Host bridge: real network status, battery, and a phone network over UDP.
// Every FlyOS instance (same PC or same LAN) is a "handset" with a number; calls, SMS and voice are real packets.
// Number 600 is a built-in echo/test service (like a carrier test line).
#pragma once
#ifdef _WIN32
  #ifndef WIN32_LEAN_AND_MEAN
  #define WIN32_LEAN_AND_MEAN
  #endif
  #include <winsock2.h>
  #include <ws2tcpip.h>
  #include <iphlpapi.h>
  #include <wlanapi.h>
  #include <windows.h>
  typedef SOCKET usock_t;
  #define BAD_USOCK INVALID_SOCKET
  inline void usock_nb(usock_t s){ u_long m=1; ioctlsocket(s,FIONBIO,&m); }
  inline void usock_close(usock_t s){ closesocket(s); }
#else
  #include <sys/socket.h>
  #include <netinet/in.h>
  #include <arpa/inet.h>
  #include <ifaddrs.h>
  #include <net/if.h>
  #include <fcntl.h>
  #include <unistd.h>
  typedef int usock_t;
  #define BAD_USOCK (-1)
  inline void usock_nb(usock_t s){ fcntl(s,F_SETFL,fcntl(s,F_GETFL)|O_NONBLOCK); }
  inline void usock_close(usock_t s){ close(s); }
#endif
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <map>
#include <string>
#include <vector>
#ifndef _WIN32
#include <thread>
#include <chrono>
#endif

struct HostInfo {                       // refreshed in the background
  char type[8]="none";                  // wifi | eth | none
  char name[48]="";                     // SSID or adapter
  char ip[24]="";
  int signal=0;                         // 0..100
  int battery=-1, charging=0;           // -1 = no battery (desktop)
  char host[40]="host";
};

struct HostMon {
  HostInfo buf[2]; std::atomic<int> cur{0}; std::atomic<bool> run{true};
#ifdef _WIN32
  HANDLE th=0;
#else
  std::thread th;
#endif
  static std::string sh(const char* cmd){
    std::string out;
#ifdef _WIN32
    FILE* p=_popen(cmd,"r");
#else
    FILE* p=popen(cmd,"r");
#endif
    if(!p) return out; char b[256]; while(fgets(b,sizeof b,p)) out+=b;
#ifdef _WIN32
    _pclose(p);
#else
    pclose(p);
#endif
    return out; }
  static std::string val(const std::string& txt,const char* key){       // "  Key   : value"
    size_t i=0; while((i=txt.find(key,i))!=std::string::npos){
      size_t ls=txt.rfind('\n',i); ls=ls==std::string::npos?0:ls+1;
      if(txt.find_first_not_of(" \t",ls)==i){ size_t c=txt.find(':',i), e=txt.find('\n',i);
        if(c!=std::string::npos&&c<e){ std::string v=txt.substr(c+1,e-c-1); size_t a=v.find_first_not_of(" \t"), z=v.find_last_not_of(" \t\r"); return a==std::string::npos?"":v.substr(a,z-a+1); } }
      i+=strlen(key); }
    return ""; }
  static void fill(HostInfo& h){
    HostInfo n; 
#ifdef _WIN32
    char hn[40]; DWORD sz=sizeof hn; if(GetComputerNameA(hn,&sz)) snprintf(n.host,sizeof n.host,"%s",hn);
    SYSTEM_POWER_STATUS ps; if(GetSystemPowerStatus(&ps)&&ps.BatteryLifePercent<=100&&!(ps.BatteryFlag&128)){ n.battery=ps.BatteryLifePercent; n.charging=ps.ACLineStatus==1; }
    ULONG len=0; GetAdaptersAddresses(AF_INET,GAA_FLAG_SKIP_ANYCAST|GAA_FLAG_SKIP_MULTICAST|GAA_FLAG_SKIP_DNS_SERVER,0,0,&len);
    std::vector<char> mem(len+64); IP_ADAPTER_ADDRESSES* a=(IP_ADAPTER_ADDRESSES*)mem.data();
    bool gotwifi=false;
    if(GetAdaptersAddresses(AF_INET,GAA_FLAG_SKIP_ANYCAST|GAA_FLAG_SKIP_MULTICAST|GAA_FLAG_SKIP_DNS_SERVER,0,a,&len)==NO_ERROR)
      for(;a;a=a->Next){
        if(a->OperStatus!=IfOperStatusUp||!a->FirstUnicastAddress||a->IfType==IF_TYPE_SOFTWARE_LOOPBACK) continue;
        if(!a->FirstGatewayAddress) continue;                       // not the route to the world
        sockaddr_in* sa=(sockaddr_in*)a->FirstUnicastAddress->Address.lpSockaddr; inet_ntop(AF_INET,&sa->sin_addr,n.ip,sizeof n.ip);
        bool wifi=a->IfType==IF_TYPE_IEEE80211; snprintf(n.type,sizeof n.type,"%s",wifi?"wifi":"eth");
        WideCharToMultiByte(CP_UTF8,0,a->FriendlyName,-1,n.name,sizeof n.name,0,0); n.signal=100; gotwifi=wifi; if(wifi) break; }
    if(gotwifi){ HANDLE wh=0; DWORD wv; if(WlanOpenHandle(2,0,&wv,&wh)==ERROR_SUCCESS){ PWLAN_INTERFACE_INFO_LIST il=0;
        if(WlanEnumInterfaces(wh,0,&il)==ERROR_SUCCESS&&il){ for(DWORD i=0;i<il->dwNumberOfItems;i++){ PWLAN_CONNECTION_ATTRIBUTES ca=0; DWORD cs=0; WLAN_OPCODE_VALUE_TYPE ot;
            if(WlanQueryInterface(wh,&il->InterfaceInfo[i].InterfaceGuid,wlan_intf_opcode_current_connection,0,&cs,(PVOID*)&ca,&ot)==ERROR_SUCCESS&&ca){
              if(ca->isState==wlan_interface_state_connected){ int L=ca->wlanAssociationAttributes.dot11Ssid.uSSIDLength; if(L>40) L=40; memcpy(n.name,ca->wlanAssociationAttributes.dot11Ssid.ucSSID,L); n.name[L]=0; n.signal=(int)ca->wlanAssociationAttributes.wlanSignalQuality; WlanFreeMemory(ca); break; } WlanFreeMemory(ca); } }
          WlanFreeMemory(il); } WlanCloseHandle(wh,0); } }
#else
    gethostname(n.host,sizeof n.host);
    ifaddrs* ifa=0; if(!getifaddrs(&ifa)){ for(ifaddrs* p=ifa;p;p=p->ifa_next){
        if(!p->ifa_addr||p->ifa_addr->sa_family!=AF_INET||!(p->ifa_flags&IFF_UP)||(p->ifa_flags&IFF_LOOPBACK)) continue;
        inet_ntop(AF_INET,&((sockaddr_in*)p->ifa_addr)->sin_addr,n.ip,sizeof n.ip); snprintf(n.type,sizeof n.type,"eth"); snprintf(n.name,sizeof n.name,"%s",p->ifa_name); n.signal=100; break; }
      freeifaddrs(ifa); }
#endif
    h=n; }
  void loop(){ while(run){ for(int i=0;i<50&&run;i++){
#ifdef _WIN32
        Sleep(100);
#else
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
#endif
      } if(!run) break; int nx=1-cur.load(); fill(buf[nx]); cur=nx; } }
  void start(){ fill(buf[0]);
#ifdef _WIN32
    th=CreateThread(0,0,[](LPVOID p)->DWORD{ ((HostMon*)p)->loop(); return 0; },this,0,0);
#else
    th=std::thread([this]{ loop(); });
#endif
  }
  HostInfo get(){ return buf[cur.load()]; }
  ~HostMon(){ run=false;
#ifdef _WIN32
    if(th) TerminateThread(th,0);
#else
    if(th.joinable()) th.join();
#endif
  }
};

struct Peer { std::string ip; int port; int seen; };

struct PhoneNet {
  usock_t s=BAD_USOCK; int port=0, tick=0; std::string number; bool ok=false;
  std::map<std::string,Peer> peers; std::deque<std::string> urc;            // lines for the OS
  // call state
  enum { IDLE, DIALING, RINGING, ACTIVE } state=IDLE; std::string remote; bool echo=false;
  std::deque<std::vector<int16_t>> audio_rx;                                // to speaker
  std::deque<std::vector<int16_t>> echo_q;
  bool net_up=true;                                                         // set by the board from HostMon
  static bool isnum(const std::string& n){ if(n.empty()||n.size()>20) return false; for(char c:n) if(!((c>='0'&&c<='9')||c=='+'||c=='*'||c=='#')) return false; return true; }
  static std::string norm(std::string n){ if(n.size()>3&&n.compare(0,3,"+88")==0) n=n.substr(3); return n; }

  bool start(const std::string& host,const std::string& forced){
    s=socket(AF_INET,SOCK_DGRAM,0); if(s==BAD_USOCK) return false;
    int on=1; setsockopt(s,SOL_SOCKET,SO_BROADCAST,(const char*)&on,sizeof on); usock_nb(s);
    for(int k=0;k<10;k++){ sockaddr_in a{}; a.sin_family=AF_INET; a.sin_addr.s_addr=htonl(INADDR_ANY); a.sin_port=htons(47200+k);
      if(!bind(s,(sockaddr*)&a,sizeof a)){ port=47200+k; break; } }
    if(!port){ usock_close(s); s=BAD_USOCK; return false; }
    if(!forced.empty()) number=forced; else { unsigned h=2166136261u; for(char c:host) h=(h^(unsigned char)c)*16777619u; h=(h^(unsigned)port)*16777619u;
      char b[24]; snprintf(b,sizeof b,"017%08u",h%100000000u); number=b; }
    ok=true; return true; }
  void sendto_(const std::string& ip,int p,const std::string& d){ if(!ok) return; sockaddr_in a{}; a.sin_family=AF_INET; a.sin_port=htons(p); inet_pton(AF_INET,ip.c_str(),&a.sin_addr);
    sendto(s,d.data(),(int)d.size(),0,(sockaddr*)&a,sizeof a); }
  void hello(){ std::string m="FLYHELLO|"+number; for(int k=0;k<10;k++){ if(47200+k==port) continue; sendto_("127.0.0.1",47200+k,m); if(net_up) sendto_("255.255.255.255",47200+k,m); } }
  bool find(const std::string& n,Peer& p){ auto it=peers.find(norm(n)); if(it==peers.end()) return false; p=it->second; return true; }
  bool reachable(){ return ok&&net_up; }

  // ---- modem-facing operations ----
  bool sms(const std::string& to,const std::string& text){
    if(!reachable()) return false; std::string t=norm(to);
    if(t=="600"){ urc.push_back("+CMT:600| Echo: "+text); return true; }
    Peer p; if(!find(t,p)) return false; sendto_(p.ip,p.port,"FLYSMS|"+number+"|"+text); return true; }
  // returns "" on success, else reason
  std::string dial(const std::string& to){
    if(!ok) return "NO PHONE NETWORK"; if(!net_up) return "NO SERVICE (no network)"; if(state!=IDLE) return "BUSY";
    std::string t=norm(to); remote=t; echo=false;
    if(t=="600"){ echo=true; state=ACTIVE; urc.push_back("+ANSWER"); return ""; }
    Peer p; if(!find(t,p)) return "NUMBER NOT REACHABLE"; sendto_(p.ip,p.port,"FLYRING|"+number); state=DIALING; ringtimer=0; return ""; }
  int ringtimer=0;
  void answer(){ Peer p; if(state==RINGING&&find(remote,p)){ sendto_(p.ip,p.port,"FLYANS|"+number); state=ACTIVE; } }
  void hangup(){ Peer p; if(state!=IDLE&&!echo&&find(remote,p)) sendto_(p.ip,p.port,"FLYBYE|"+number); state=IDLE; echo=false; audio_rx.clear(); echo_q.clear(); }
  void mic(const int16_t* d,int n){
    if(state!=ACTIVE) return; std::vector<int16_t> v(d,d+n);
    if(echo){ echo_q.push_back(v); if(echo_q.size()>25){ audio_rx.push_back(echo_q.front()); echo_q.pop_front(); } return; }
    Peer p; if(!find(remote,p)) return; std::string m="FLYAUD|"; m.append((const char*)d,n*2); sendto_(p.ip,p.port,m); }

  void poll(){
    if(!ok) return;
    if(++tick%200==1) hello();                                              // ~every 2 s at 100 Hz polling
    if(state==DIALING&&++ringtimer>3000){ urc.push_back("+NOANSWER"); hangup(); }
    for(auto it=peers.begin();it!=peers.end();){ if(++it->second.seen>1500) it=peers.erase(it); else ++it; }
    char b[2048]; sockaddr_in from; 
    for(int guard=0;guard<64;guard++){
#ifdef _WIN32
      int fl=sizeof from;
#else
      socklen_t fl=sizeof from;
#endif
      int n=(int)recvfrom(s,b,sizeof b,0,(sockaddr*)&from,&fl); if(n<=0) break;
      std::string m(b,n); char ipb[24]; inet_ntop(AF_INET,&from.sin_addr,ipb,sizeof ipb); std::string ip=ipb;
      auto field=[&](size_t from_)->std::string{ size_t e=m.find('|',from_); return m.substr(from_,e==std::string::npos?std::string::npos:e-from_); };
      if(m.compare(0,9,"FLYHELLO|")==0){ std::string num=m.substr(9); if(num!=number&&isnum(num)) peers[num]={ip,(int)ntohs(from.sin_port),0}; }
      else if(m.compare(0,7,"FLYSMS|")==0){ std::string num=field(7); size_t e=m.find('|',7); if(isnum(num)&&e!=std::string::npos){ std::string t=m.substr(e+1,200); for(char& c:t) if(c=='\n'||c=='|') c=' '; urc.push_back("+CMT:"+num+"| "+t); } }
      else if(m.compare(0,8,"FLYRING|")==0){ std::string num=field(8); if(!isnum(num)) continue;
        if(state!=IDLE){ sendto_(ip,ntohs(from.sin_port),"FLYBYE|"+number); continue; }
        peers[num]={ip,(int)ntohs(from.sin_port),0}; remote=num; state=RINGING; echo=false; urc.push_back("+CLIP:"+num); }
      else if(m.compare(0,7,"FLYANS|")==0){ if(state==DIALING){ state=ACTIVE; urc.push_back("+ANSWER"); } }
      else if(m.compare(0,7,"FLYBYE|")==0){ std::string num=field(7); if(state!=IDLE&&num==remote){ bool was=state==RINGING; state=IDLE; audio_rx.clear(); urc.push_back(was?"NOCARRIER":"+HANGUP"); } }
      else if(m.compare(0,7,"FLYAUD|")==0){ if(state==ACTIVE&&n>7){ std::vector<int16_t> v((n-7)/2); memcpy(v.data(),b+7,v.size()*2); audio_rx.push_back(v); if(audio_rx.size()>50) audio_rx.pop_front(); } }
    }
  }
};
