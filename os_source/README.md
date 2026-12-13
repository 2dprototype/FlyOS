# FlyOS 3.0

A small touch OS in freestanding C++ for the FlyBoard 3 virtual machine (4 MB RAM, i386).

    make               # flyos.bin, flyemu-headless, sd.img
    make screenshots   # scripted run of tools/demo.txt
    cmake -S .. -B ../build && cmake --build ../build   # windowed emulator on Linux, needs SDL3 installed

Layout: `os/` kernel, file system, UI toolkit (ui.cpp, icons.cpp), shell (home.cpp) and apps.
`../src/` is the virtual hardware: CPU, GPU (gpu.h), devices (board.h) and both front ends.
See ../README.md for controls and limits.

## FlyOS 3.1 additions
* **Icon engine** – `tools/mkicons.py` compiles all 2078 icons from `iconsrc/` (icons-main) into `os/icons.fic`, embedded in the OS.
  `icon_n("wifi",cx,cy,size,color)` draws any icon by name; `icon()/iconf()` keep the old enum API. The emulator GPU rasterises each
  icon once per size (new `GC_PATH` command) and caches the mask. To use a different icon set, replace the SVGs in `iconsrc/` and run `make`.
* **Smart status bar** – measures every item and drops the least important ones until the row fits (network name, battery %, Bluetooth, alarm, quiet, airplane, notifications). Clock, network and battery icons are never dropped.
* **Network drivers** – Wi-Fi scan/connect/disconnect/forget (Settings > Wi-Fi and network, or the Wi-Fi tile), airplane mode, Bluetooth status,
  DNS, TCP ping with timing. Host side lives in `src/hostnet.h`, modem commands `AT+WIFI*`, `AT+FETCH`, `AT+IMG`, `AT+DNS`, `AT+BT`, `AT+AIRPLANE`.
* **Fly Browser** (`os/browser.cpp`) – HTTPS (host WinHTTP), HTML5 parser, CSS cascade (selectors, media queries, variables), block/inline/flex/grid-lite/table layout,
  images, forms, tabs, bookmarks, zoom. No JavaScript. VM RAM is now 32 MB (apps load at 0x1F00000).
* Test without Windows: `FLYOS_FAKE_WIFI=1 FLYOS_FORCE_NET=1 FLYOS_TESTROOT=<dir>` and `http://fly.test/<file>` in the browser.
