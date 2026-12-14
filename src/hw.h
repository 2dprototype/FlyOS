// FlyBoard 3 hardware definition (shared by the OS and the emulator)
#pragma once
#include <stdint.h>
#define RAM_SIZE   0x2000000u    // 32 MB
#define LOAD_ADDR  0x1000u
#define APP_ADDR   0x1F00000u    // loadable .fly programs
#define APP_MAX    0x40000u
#define MMIO 0xF0000000u
enum {
  R_UART_TX=0x00, R_TIMER_MS=0x08, R_BUTTONS=0x0C, R_POWER=0x10, R_RTC=0x18, R_GUARD=0x1C,
  R_INPUT=0x20,                       // next input event, 0 = none
  R_SCR_W=0x24, R_SCR_H=0x28,         // screen size in dp (density independent units)
  R_DPI=0x2C, R_BRIGHT=0x30, R_TEXTSCALE=0x34, R_FONT=0x38, R_FONTS=0x3C,
  R_BEEP=0x40,                        // (frequency<<16)|milliseconds
  R_CLIP_SET=0x44,                    // address of a string for the host clipboard
  R_VEC_TIMER=0x50, R_VEC_SYS=0x54, R_VEC_YIELD=0x58, R_VEC_FAULT=0x5C,
  R_DISK_LBA=0x60, R_DISK_ADDR=0x64, R_DISK_CMD=0x68,
  R_MODEM_TX=0x70, R_MODEM_RX=0x74, R_EVENT_RX=0x78, R_DATE=0x7C,
  R_NET_STATE=0xB0,                   // host fetch: 0 idle, 1 busy, 2 done, 3 failed
  R_NET_SIZE=0xB4, R_NET_DST=0xB8, R_NET_OFF=0xBC, R_NET_GO=0xC0, R_NET_KIND=0xC4, R_NET_W=0xC8, R_NET_H=0xCC,
  AUD_CMD=0xD0, AUD_ADDR=0xD4, AUD_LEN=0xD8, AUD_ARG=0xDC,   // music device: 1 play 2 pause 3 stop 4 seek(ms) 5 open from RAM 6 open /host file
  AUD_STATE=0xE0, AUD_POS=0xE4, AUD_DUR=0xE8, AUD_VOL=0xEC, AUD_BANDS=0xF0,   // state 0 idle 1 loading 2 playing 3 paused 4 ended 5 error; 16 spectrum bytes at AUD_BANDS..+15
  G_ARG=0x80,                         // 8 argument registers: 0x80..0x9C
  G_CMD=0xA0, G_RESULT=0xA4
};
// GPU commands. Coordinates are dp unless noted; colours are 0xAARRGGBB.
enum {
  GC_RECT=1,     // x y w h radius colour
  GC_GRAD,       // x y w h radius colour0 colour1 horizontal
  GC_LINE,       // x0 y0 x1 y1 width colour          (all lengths in 1/16 dp)
  GC_RING,       // cx cy r width colour              (width 0 = disc)
  GC_ARC,        // cx cy r width colour startDeg sweepDeg   (0 = 12 o'clock)
  GC_HEX,        // cx cy r colour0 colour1
  GC_TEXT,       // x y sizeDp colour face string maxWidth
  GC_MEASURE,    // sizeDp face string
  GC_BLUR,       // x y w h radius
  GC_CLIP,       // x y w h
  GC_NOCLIP,
  GC_WALL,       // style dark accent
  GC_BLIT,       // src srcW srcH x y w h
  GC_LAYER,      // yOffsetDp alpha(0..256)
  GC_FONTNAME,   // index destination(24 bytes)
  GC_PRESENT,
  GC_PATH        // icon addr cx*16 cy*16 size*16 colour   (filled, anti-aliased polygon icon from icons.fic)
};
enum { FACE_UI=0, FACE_BOLD, FACE_LIGHT, FACE_MONO };
// input events: type<<24 | payload
enum { EV_KEY=1, EV_DOWN, EV_MOVE, EV_UP, EV_WHEEL, EV_BACK };
// key codes above the Unicode range used by the OS
enum { K_BACKSPACE=8, K_ENTER=10, K_UP=0x110000, K_DOWN, K_LEFT, K_RIGHT, K_HOME, K_RECENTS, K_DELETE, K_TAB };
enum { BTN_UP=1, BTN_DOWN=2, BTN_LEFT=4, BTN_RIGHT=8, BTN_A=16, BTN_B=32 };
