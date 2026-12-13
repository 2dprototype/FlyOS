# FlyOS 3 emulator for Windows (SDL3, MinGW, CMake)

1. Install MinGW-w64 (g++ and mingw32-make) and CMake, both on PATH.
2. Unzip, then double-click build.bat. It builds build\flyemu.exe and starts it.

`build.bat clean` removes the build and resets the SD card. Run it once when upgrading from FlyOS 2.

## Controls
Click or tap with the mouse, drag or use the wheel to scroll, and type on your keyboard.

| Key | Action | Key | Action |
|---|---|---|---|
| Esc or right click | Back | F1 / F2 | (removed: calls and SMS are real now) |
| Home or F4 | Home | F5 | Reboot |
| F3 | Open apps | F6 | Next device (phone, small, landscape, tablet, desktop) |
| Ctrl+V | Paste | F7 | Density: auto, 1x, 1.5x, 2x, 3x |
| Enter, arrows | Select, move | F12 | Screenshot |

Tap the top bar for quick settings and notifications. On the home screen, start typing to search apps.

## Displays and fonts
The OS lays out in dp. "Auto" density renders at the window's real pixels, so it stays sharp when you
resize it or move it to a monitor with a different scale.
Drop a `Name-Regular.ttf` (optionally with `-SemiBold` and `-Light`) into `fonts\`, rebuild,
and pick it in Settings > Font. Inter and JetBrains Mono are included under the SIL Open Font License.

## Rebuilding the OS
image\ holds the prebuilt OS. To rebuild it, use Linux or WSL: `cd os_source && make`
(g++ with -m32, binutils, python3), then copy flyos.bin into image\. `make screenshots` runs a scripted tour.

## Real devices (v3.1 "rice")
The emulator bridges the virtual modem to your PC. If your PC lacks the hardware, that feature simply does not work.

| Feature | Backed by | If missing |
|---|---|---|
| Wi-Fi / LAN, signal bars, SSID, IP | Windows adapters + `netsh wlan` | status bar shows "no net"; Web, calls, SMS fail |
| Battery and charging | `GetSystemPowerStatus` | desktop PC shows "AC" |
| Web, ping, wget | your PC's TCP stack (HTTP only) | fail offline |
| Calls | real UDP signalling between FlyOS instances (same PC or same LAN) | "NUMBER NOT REACHABLE" / "NO SERVICE" |
| Voice | your microphone and speakers (8 kHz, over UDP) | no mic = you are silent; no speaker = you hear nothing |
| SMS | real UDP delivery to the other instance | "Message not sent" |
| Bluetooth, SIM/USSD | not emulated | shown as unsupported |

Each instance gets a phone number (see Settings > Network and phone, or set env `FLYOS_NUMBER`). Start two copies of flyemu.exe
(or run it on two PCs on one LAN), and dial the other one's number. Number **600** is a built-in echo test line
(your voice comes back after about half a second, SMS gets echoed). Peers are found by UDP broadcast on ports 47200-47209,
so allow flyemu.exe through Windows Firewall on private networks.

## Look (minimal, Android-style)
Six rice themes (Mocha, Tokyo Night, Gruvbox, Nord, Rose Pine, Dracula, each with a light variant) and four wallpapers
(Settings > Theme / Wallpaper, or the Theme tile in the control center). Flat Material-style surfaces, plain status bar, back-arrow headers, rounded app icons, a simple dock and a tile-based control center.

## Limits
- Calls and SMS need another FlyOS instance (or number 600). There is no SIM or cellular modem, and no PSTN access.
  Web, ping and wget use the computer's network over plain HTTP, and a page is cut off at about 2.8 KB.
- Text entry and on-screen text are aimed at English. Bangla and other complex scripts are not supported.
- Not implemented: HTTPS, Wi-Fi control (status only), Bluetooth, USB, camera, media playback, FAT32 and long card file names,
  user accounts, file permissions, per-process memory protection, updates, disk encryption.
- The PIN is stored as a hash, but a short PIN is still easy to brute-force from the card.
- The text editor adds and deletes at the end of the file only, up to 2,000 characters.
- Drawing and fonts are done by the emulator's virtual GPU. Real hardware would need an equivalent.
