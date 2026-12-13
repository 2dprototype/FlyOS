# FlyOS 3.0

A small touch OS in freestanding C++ for the FlyBoard 3 virtual machine (4 MB RAM, i386).

    make               # flyos.bin, flyemu-headless, sd.img
    make screenshots   # scripted run of tools/demo.txt
    cmake -S .. -B ../build && cmake --build ../build   # windowed emulator on Linux, needs SDL3 installed

Layout: `os/` kernel, file system, UI toolkit (ui.cpp, icons.cpp), shell (home.cpp) and apps.
`../src/` is the virtual hardware: CPU, GPU (gpu.h), devices (board.h) and both front ends.
See ../README.md for controls and limits.
