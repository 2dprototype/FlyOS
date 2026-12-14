# FlyOS 3.0

A small touch OS in freestanding C++ for the FlyBoard 3 virtual machine (4 MB RAM, i386).

    make               # flyos.bin, flyemu-headless, sd.img
    make screenshots   # scripted run of tools/demo.txt
    cmake -S .. -B ../build && cmake --build ../build   # windowed emulator on Linux, needs SDL3 installed

Layout: `os/` kernel, file system, UI toolkit (ui.cpp, icons.cpp), shell (home.cpp) and apps.
`../src/` is the virtual hardware: CPU, GPU (gpu.h), devices (board.h) and both front ends.
See ../README.md for controls and limits.

## FlyOS 3.2 additions
* **Wi-Fi now uses the Windows WLAN API** (no `netsh`, works on any Windows language, any SSID or password, no admin rights). If Windows blocks the scan, the Wi-Fi screen says so: turn on Settings > Privacy > Location.
* **Audio device + Music app** – the emulator decodes MP3, FLAC, OGG Vorbis and WAV and plays 44.1 kHz stereo. Library from the SD card and the PC folder, background playback, queue, shuffle, repeat, playlists, favourites, ID3/FLAC/Vorbis tags, cover art, spectrum visualiser, media card in the control center.
* **PC shared folder** – the emulator creates `FlyOS-Share\` (with `Music\`) next to the exe. It appears as `/host` in the OS (Files, Music, Terminal). Copy files in both directions with Files. Override with `FLYOS_SHARE=<folder>` in the headless runner.
* **File system** – long file names (VFAT), timestamps, rename/move, much faster large files, 64 MB SD image. `fstest` in the terminal self-checks it.
* **Files app** – list/grid, sort, search, multi-select, copy/cut/paste, rename, delete to a recycle bin, properties, places, image viewer, text viewer, open with Music.
