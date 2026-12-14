// FlyEmu: SDL3 front end. The window is the device screen; it renders at the monitor's real pixels.
#include <filesystem>
#include "board.h"               // first: winsock2.h must precede windows.h
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <memory>

struct Profile { const char* name; int w,h; };          // size in dp
static const Profile PROFILES[]={ {"Phone",360,720}, {"Compact",320,480}, {"Feature phone",240,320},
                                  {"Phone landscape",720,360}, {"Tablet",800,600}, {"Desktop",1100,700} };
static const int NPROF=6;
static const float DENSITIES[]={0,1.0f,1.5f,2.0f,3.0f};   // 0 = match the monitor

struct App {
  Gpu gpu; std::unique_ptr<Board> bd; std::string dir;
  SDL_Window* win=nullptr; SDL_Renderer* ren=nullptr; SDL_Texture* tex=nullptr; SDL_AudioStream* audio=nullptr; SDL_AudioStream* music=nullptr; SDL_AudioStream* vmic=nullptr; SDL_AudioStream* vspk=nullptr;
  int profile=0, dens=0; uint64_t origin=0; int texW=0,texH=0; bool down=false;
  SDL_FRect view{0,0,1,1};

  bool boot(){
    bd.reset(new Board(gpu)); origin=SDL_GetTicks();
    { std::string sh=dir+"FlyOS-Share"; std::error_code ec; std::filesystem::create_directories(std::filesystem::u8path(sh+"/Music"),ec); bd->hostfs.root=sh; }
    return bd->load(dir+"flyos.bin",dir+"sd.img");
  }
  // pick the window size for a profile, respecting the monitor's scale and usable area
  void fit(){
    const Profile& p=PROFILES[profile];
    float scale=SDL_GetWindowDisplayScale(win); if(scale<=0) scale=1;
    float pd=SDL_GetWindowPixelDensity(win); if(pd<=0) pd=1;
    float s=scale/pd; SDL_Rect area;
    if(SDL_GetDisplayUsableBounds(SDL_GetDisplayForWindow(win),&area))
      s=SDL_min(s,SDL_min(area.w*0.95f/p.w,area.h*0.90f/p.h));
    SDL_SetWindowSize(win,(int)(p.w*s),(int)(p.h*s));
    SDL_SetWindowPosition(win,SDL_WINDOWPOS_CENTERED,SDL_WINDOWPOS_CENTERED);
    SDL_SyncWindow(win); layout(); title();
  }
  // recompute render density from the real output size (handles resize and moving between monitors)
  void layout(){
    const Profile& p=PROFILES[profile]; int ow=p.w,oh=p.h; SDL_GetRenderOutputSize(ren,&ow,&oh);
    float k=SDL_min((float)ow/p.w,(float)oh/p.h);
    float d=DENSITIES[dens]>0?DENSITIES[dens]:k;
    if(gpu.dpW!=p.w||gpu.dpH!=p.h||SDL_fabsf(gpu.density-d)>0.001f) gpu.resize(p.w,p.h,d);
    view={(ow-p.w*k)/2,(oh-p.h*k)/2,p.w*k,p.h*k};
  }
  void title(){
    char t[128]; SDL_snprintf(t,sizeof t,"FlyOS  |  %s %dx%d dp  |  %d dpi%s  |  F6 device  F7 density",
      PROFILES[profile].name,PROFILES[profile].w,PROFILES[profile].h,(int)(160*gpu.density+0.5f),dens?"":" (auto)");
    SDL_SetWindowTitle(win,t);
  }
  void upload(){
    if(texW!=gpu.W||texH!=gpu.H){
      if(tex) SDL_DestroyTexture(tex);
      tex=SDL_CreateTexture(ren,SDL_PIXELFORMAT_ARGB8888,SDL_TEXTUREACCESS_STREAMING,gpu.W,gpu.H);
      SDL_SetTextureScaleMode(tex,SDL_SCALEMODE_LINEAR); texW=gpu.W; texH=gpu.H;
    }
    SDL_UpdateTexture(tex,nullptr,gpu.front.data(),gpu.W*4);
    Uint8 b=(Uint8)(bd->bright*255/100); SDL_SetTextureColorMod(tex,b,b,b);
  }
  void pump_music(){                         // keeps ~250 ms of decoded music queued in the host audio device
    if(!music) return; AudioDev& a=bd->audio;
    if(a.flush.exchange(false)) SDL_ClearAudioStream(music);
    int queued=SDL_GetAudioStreamQueued(music); a.latency=queued/4;
    while(a.state==AudioDev::PLAYING&&queued<44100){ int16_t buf[1764*2]; int n=a.pull(buf,1764); if(n<=0) break; SDL_PutAudioStreamData(music,buf,n*4); queued+=n*4; }
  }
  void beep(uint32_t v){
    if(!audio) return; int hz=v>>16, ms=v&0xFFFF; if(hz<50||hz>8000||ms>2000) return;
    std::vector<float> s(48000*ms/1000);
    for(size_t i=0;i<s.size();i++){ float env=SDL_min(1.0f,SDL_min(i/200.0f,(s.size()-i)/600.0f));
      s[i]=0.15f*env*SDL_sinf(6.2831853f*hz*i/48000.0f); }
    SDL_PutAudioStreamData(audio,s.data(),(int)(s.size()*4));
  }
  // real voice path: microphone -> UDP -> peer speaker (8 kHz mono). No mic or speaker on the host = that direction is silent.
  void voice(){
    bool act=bd->net.state==PhoneNet::ACTIVE;
    SDL_AudioSpec sp={SDL_AUDIO_S16,1,8000};
    if(act&&!vspk&&!vmic){
      vspk=SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK,&sp,nullptr,nullptr); if(vspk) SDL_ResumeAudioStreamDevice(vspk);
      vmic=SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_RECORDING,&sp,nullptr,nullptr); if(vmic) SDL_ResumeAudioStreamDevice(vmic);
    }
    if(!act&&(vspk||vmic)){ if(vspk) SDL_DestroyAudioStream(vspk); if(vmic) SDL_DestroyAudioStream(vmic); vspk=vmic=nullptr; }
    if(vmic){ int16_t b[160]; while(SDL_GetAudioStreamAvailable(vmic)>=320){ if(SDL_GetAudioStreamData(vmic,b,320)!=320) break; bd->net.mic(b,160); } }
    while(!bd->net.audio_rx.empty()){ auto& v=bd->net.audio_rx.front(); if(vspk&&act) SDL_PutAudioStreamData(vspk,v.data(),(int)(v.size()*2)); bd->net.audio_rx.pop_front(); }
  }
  void screenshot(){
    SDL_Surface* s=SDL_CreateSurfaceFrom(gpu.W,gpu.H,SDL_PIXELFORMAT_ARGB8888,gpu.front.data(),gpu.W*4);
    if(!s) return;
    std::string name=dir+"screenshot-"+std::to_string(SDL_GetTicks())+".bmp";
    if(SDL_SaveBMP(s,name.c_str())) SDL_Log("saved %s",name.c_str());
    SDL_DestroySurface(s);
  }
  static int button(SDL_Keycode k){
    switch(k){ case SDLK_UP: return BTN_UP; case SDLK_DOWN: return BTN_DOWN; case SDLK_LEFT: return BTN_LEFT;
      case SDLK_RIGHT: return BTN_RIGHT; case SDLK_RETURN: return BTN_A; case SDLK_ESCAPE: return BTN_B; default: return 0; }
  }
  void keydown(SDL_Keycode k,SDL_Keymod mod){
    bd->buttons|=button(k);
    switch(k){
      case SDLK_UP: bd->key(K_UP); break; case SDLK_DOWN: bd->key(K_DOWN); break;
      case SDLK_LEFT: bd->key(K_LEFT); break; case SDLK_RIGHT: bd->key(K_RIGHT); break;
      case SDLK_RETURN: case SDLK_KP_ENTER: bd->key(K_ENTER); break;
      case SDLK_ESCAPE: bd->event(EV_BACK,0); break;
      case SDLK_TAB: bd->key(K_TAB); break;
      case SDLK_BACKSPACE: bd->key(K_BACKSPACE); break; case SDLK_DELETE: bd->key(K_DELETE); break;
      case SDLK_HOME: case SDLK_F4: bd->key(K_HOME); break; case SDLK_F3: bd->key(K_RECENTS); break;
      case SDLK_F5: bd->net.hangup(); boot(); break;
      case SDLK_F6: profile=(profile+1)%NPROF; fit(); break;
      case SDLK_F7: dens=(dens+1)%5; layout(); title(); break;
      case SDLK_F12: screenshot(); break;
      case SDLK_V: if(mod&SDL_KMOD_CTRL){ char* c=SDL_GetClipboardText(); if(c){ text(c); SDL_free(c); } } break;
      default: break;
    }
  }
  void text(const char* t){                    // UTF-8 -> one key event per code point
    int n=0; while(*t && n++<200){ uint32_t c=Gpu::utf8(t); if(c>=32&&c!=127) bd->key(c); }
  }
  void pointer(int type,float x,float y){
    const Profile& p=PROFILES[profile];
    bd->pointer(type,(int)((x-view.x)*p.w/view.w),(int)((y-view.y)*p.h/view.h));
  }
  void step(){
    uint64_t now=SDL_GetTicks()-origin;
    if(now>bd->ms()+100){ origin+=now-bd->ms()-100; now=bd->ms()+100; }   // never try to catch up more than 100 ms
    SDL_Time t; SDL_DateTime d;
    if(SDL_GetCurrentTime(&t) && SDL_TimeToDateTime(t,&d,true)){
      bd->clock_s=d.hour*3600+d.minute*60+d.second; bd->clock_date=d.year*10000+d.month*100+d.day; }
    while(bd->power && bd->ms()<now){ bd->run(bd->cpu.cycles+HZ/200); bd->service(); }
    voice(); pump_music();
    while(!bd->beeps.empty()){ beep(bd->beeps.front()); bd->beeps.pop_front(); }
    if(!bd->clipboard.empty()){ SDL_SetClipboardText(bd->clipboard.c_str()); bd->clipboard.clear(); }
    if(!bd->power && bd->reboot){ bd->net.hangup(); boot(); }
  }
};

int main(int argc,char** argv){
  (void)argc; (void)argv;
#ifdef _WIN32
  WSADATA wsa; WSAStartup(MAKEWORD(2,2),&wsa);
#endif
  if(!SDL_Init(SDL_INIT_VIDEO)){ SDL_Log("SDL_Init failed: %s",SDL_GetError()); return 1; }
  static App app;
  if(!SDL_CreateWindowAndRenderer("FlyOS",360,720,SDL_WINDOW_RESIZABLE|SDL_WINDOW_HIGH_PIXEL_DENSITY,&app.win,&app.ren)){
    SDL_Log("window: %s",SDL_GetError()); return 1; }
  SDL_AudioSpec spec={SDL_AUDIO_F32,1,48000};
  if(SDL_InitSubSystem(SDL_INIT_AUDIO)){
    app.audio=SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK,&spec,nullptr,nullptr);
    if(app.audio) SDL_ResumeAudioStreamDevice(app.audio);
    SDL_AudioSpec ms={SDL_AUDIO_S16,2,44100}; app.music=SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK,&ms,nullptr,nullptr); if(app.music) SDL_ResumeAudioStreamDevice(app.music);
  }
  SDL_StartTextInput(app.win);
  const char* base=SDL_GetBasePath(); app.dir=base?base:"";
  if(!app.gpu.loadFonts(app.dir+"fonts")){
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR,"FlyOS","No fonts found in the fonts folder next to flyemu.exe. Run build.bat.",app.win); return 1; }
  app.fit();
  if(!app.boot()){
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR,"FlyOS","flyos.bin not found next to flyemu.exe. Run build.bat.",app.win); return 1; }
  bool quit=false;
  while(!quit){
    SDL_Event e;
    while(SDL_PollEvent(&e)){
      SDL_ConvertEventToRenderCoordinates(app.ren,&e);
      switch(e.type){
        case SDL_EVENT_QUIT: quit=true; break;
        case SDL_EVENT_KEY_DOWN: app.keydown(e.key.key,e.key.mod); break;
        case SDL_EVENT_KEY_UP: app.bd->buttons&=~App::button(e.key.key); break;
        case SDL_EVENT_TEXT_INPUT: app.text(e.text.text); break;
        case SDL_EVENT_MOUSE_BUTTON_DOWN:
          if(e.button.button==SDL_BUTTON_RIGHT) app.bd->event(EV_BACK,0);
          else { app.down=true; app.pointer(EV_DOWN,e.button.x,e.button.y); } break;
        case SDL_EVENT_MOUSE_MOTION: if(app.down) app.pointer(EV_MOVE,e.motion.x,e.motion.y); break;
        case SDL_EVENT_MOUSE_BUTTON_UP: if(app.down){ app.down=false; app.pointer(EV_UP,e.button.x,e.button.y); } break;
        case SDL_EVENT_MOUSE_WHEEL: app.bd->event(EV_WHEEL,(uint32_t)(int)(e.wheel.y*48)); break;
        case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED: case SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED:
          app.layout(); app.title(); break;
        default: break;
      }
    }
    app.step();
    app.upload();
    SDL_SetRenderDrawColor(app.ren,8,7,18,255); SDL_RenderClear(app.ren);
    SDL_RenderTexture(app.ren,app.tex,nullptr,&app.view);
    SDL_RenderPresent(app.ren);
    SDL_Delay(8);
  }
  SDL_Quit();
#ifdef _WIN32
  WSACleanup();
#endif
  return 0;
}
