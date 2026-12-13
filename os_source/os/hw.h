// FlyBoard 2 hardware definition (shared by the OS and the emulator)
#pragma once
#include <stdint.h>
#define RAM_SIZE   0x400000u     // 4 MB
#define LOAD_ADDR  0x1000u
#define APP_ADDR   0x300000u     // loadable .fly programs
#define APP_MAX    0x40000u
#define SCR_W 160
#define SCR_H 128
#define MMIO 0xF0000000u
enum {
  R_UART_TX=0x00, R_UART_RX=0x04, R_TIMER_MS=0x08, R_BUTTONS=0x0C, R_POWER=0x10, R_KEY=0x14,
  R_RTC=0x18, R_GUARD=0x1C,
  G_FB=0x20, G_PAL_IDX=0x24, G_PAL_RGB=0x28, G_PRESENT=0x2C,
  G_DST=0x30, G_X=0x34, G_Y=0x38, G_W=0x3C, G_H=0x40, G_COLOR=0x44, G_FILL=0x48,
  R_VEC_TIMER=0x50, R_VEC_SYS=0x54, R_VEC_YIELD=0x58, R_VEC_FAULT=0x5C,
  R_DISK_LBA=0x60, R_DISK_ADDR=0x64, R_DISK_CMD=0x68,
  R_MODEM_TX=0x70, R_MODEM_RX=0x74, R_EVENT_RX=0x78, R_DATE=0x7C
};
enum { BTN_UP=1, BTN_DOWN=2, BTN_LEFT=4, BTN_RIGHT=8, BTN_A=16, BTN_B=32 };
