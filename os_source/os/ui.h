#pragma once
#include "gfx.h"
// ---- settings, persisted on the SD card ----
struct Config { u32 magic; int dark,accent,wall,family,textscale,bright,dnd,sound,alarm_min,alarm_on,autolock,highscore; u32 pinhash; int airplane,bt; };
extern Config cfg; void config_load(); void config_save(); void config_apply();
u32 pin_hash(const char* pin);
// ---- theme ----
struct Theme { Col bg,card,card2,text,dim,accent,accent2,danger,ok,line,onacc; };
extern Theme th; extern const char* const ACCENT_NAMES[6]; enum { NTHEMES=6, NWALLS=4 };
// real host-backed device state (refreshed by phoned from the modem)
struct NetStat { int type; char name[32]; char ip[24]; int sig; int bat; int chg; int peers; char number[24]; char host[40]; int btpresent,bton; };
extern NetStat netst; void net_refresh(); int ws_state(int i); extern volatile int call_remote; void net_details();
// ---- input (one snapshot per frame) ----
struct Input { bool tap,down,back,enter; int x,y,px,py,scroll; int key; char chars[24]; int nchars; };
extern Input in;
bool hit(int x,int y,int w,int h);                 // was this rect tapped?
// ---- frames and focus (each app is its own task; only the focused one draws) ----
bool frame();                                      // present + read input; false when Back was pressed
void ui_reset();                                   // swallow pending input and start the screen transition
extern volatile int fg_pid, shell_pid; extern volatile bool want_recents, want_lock, shade_open;
void go_home();
// ---- icons ----
enum Icon { I_PHONE,I_CHAT,I_USER,I_GLOBE,I_FOLDER,I_NOTE,I_TERM,I_CALC,I_CLOCK,I_CAL,I_BRUSH,I_GAME,I_CUBE,I_PULSE,I_GEAR,
  I_BACK,I_HOME,I_RECENTS,I_BELL,I_BULB,I_MOON,I_LOCK,I_SEARCH,I_PLUS,I_TRASH,I_CHECK,I_CLOSE,I_RIGHT,I_LEFT,I_BKSP,I_SEND,I_POWER,I_FILE,I_COUNT };
void icon(int id,int cx,int cy,int size,Col c);     // classic ids, drawn with the SVG icon pack (outline)
void iconf(int id,int cx,int cy,int size,Col c);    // same ids, filled variant (app tiles)
void icon_n(const char* name,int cx,int cy,int size,Col c);   // any of the 2078 pack icons by name, e.g. "wifi", "cloud-sun"
const unsigned char* icon_find(const char* name); int icon_count();
// ---- widgets ----
int  page(const char* title);                      // wallpaper + status bar + header; returns content top
int  bottom();                                     // content bottom (above the nav bar)
void card(int x,int y,int w,int h);
bool button(int x,int y,int w,int h,const char* label,bool primary=false,int ic=-1);
bool icon_button(int cx,int cy,int ic,bool filled=false);
int  chips(int y,const char* const* names,int n,int current);        // segmented control
struct List { int scroll=0,sel=-1; };
struct Row { const char* title; const char* sub; const char* value; int icon; const char* iname=0; };   // iname: any pack icon by name
typedef Row (*row_fn)(int i,void* ctx);
int  list(List& l,int y0,int y1,int n,row_fn fn,void* ctx=0,const char* empty="Nothing here yet");
int  menu(const char* title,const char* const* items,int n,const int* icons=0);   // -1 = back
void message(const char* title,const char* text);
bool confirm(const char* title,const char* text);
bool prompt(const char* title,char* out,int cap,int mode=0);         // 0 text, 1 number, 2 PIN
bool keyboard(char* buf,int cap,int y,bool newline);                 // on-screen keys; true if edited
int  keyboard_height();
void text_block(const char* s,int x,int y,int w,int size,Col c,int& endy,int maxlines=200,int face=FACE_UI);
void clock_str(char* out,int minutes);
// ---- notifications ----
struct Note { char title[24]; char body[64]; u32 minute; };
extern Note notes_log[8]; extern int notes_count, unread;
void notify(const char* title,const char* body);
void beep(int hz,int ms);
// ---- phone service ----
bool modem(const char* cmd,char* reply=0,int max=0);
extern volatile int ringing, alarm_ring; extern char caller[24]; extern volatile u32 timer_end;
void phone_service(void*); void call_screen(const char* number,bool incoming); void send_sms(const char* number,const char* text);
void contact_name(const char* number,char* out,int cap);
// ---- apps ----
void wifi_screen(); void radio_apply(); void app_phone(); void app_messages(); void app_contacts(); void app_web(); void app_files(); void app_notes(); void app_terminal();
void app_calc(); void app_clock(); void app_calendar(); void app_paint(); void app_game(); void app_studio(); void app_monitor(); void app_settings();
void edit_file(const char* path);
void app_music(); void music_play_path(const char* path); bool music_active(); void music_media_card(int x,int y,int w); void view_image(const char* path); void view_text(const char* path);
bool file_type_is(const char* name,const char* kind);   // kind: "audio" "image" "text"
void lockscreen();
