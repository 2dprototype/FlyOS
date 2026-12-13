// A program loaded from the SD card at run time; talks to the kernel through int 0x80.
static int sys(int n,int arg){ int r; asm volatile("int $0x80":"=a"(r):"a"(n),"b"(arg):"memory"); return r; }
extern "C" __attribute__((section(".entry"))) void _start(){
  sys(1,(int)"hello from a program loaded off the SD card");
}
