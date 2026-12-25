# Work and test setup

For Ubuntu 24.04 x86_64. These are notes for the assistant; the public build
instructions are in `README.md`. No Docker.

## Files to ask the user for

Upload these each new session. They are Apple's or private: never commit them.

| Upload | What it is |
|---|---|
| `devkit.bz2` | Raw HFS disk with MPW (holds the Universal Interfaces) |
| `SYSTEM7.bz2` | Raw System 7.6.1 boot disk (volume name `untitled`) |
| `Q650.rom`, `IICI.rom` | Mac ROMs |
| `inside-macintosh-1992-1994.tar.bz2` | Inside Macintosh, as text |

The disks unpack to about 2 GB in total. Watch free space (`df -h /root`).

## Packages

    apt-get update
    apt-get install -y --no-install-recommends cmake ninja-build pkg-config g++ gdb \
      p7zip-full hfsutils unar libboost-filesystem1.83.0 libboost-program-options1.83.0 \
      libboost-wave1.83.0 libboost-thread1.83.0 libmpfr6 libmpc3 libgmp10 zlib1g zlib1g-dev \
      xorg xserver-xorg-video-dummy xwayland sway grim pipewire pipewire-pulse wireplumber \
      x11-utils wmctrl xdotool xvfb libx11-dev libxext-dev libxrandr-dev libxcursor-dev \
      libxi-dev libxfixes-dev libxss-dev libxtst-dev libwayland-dev wayland-protocols \
      libxkbcommon-dev libegl-dev libgl-dev libgles-dev libdrm-dev libgbm-dev \
      libpipewire-0.3-dev libpulse-dev libasound2-dev libdbus-1-dev libudev-dev
    apt-get clean

## SDL3 and the emulator

Ubuntu 24.04 has no SDL3, and the basilisk68k release download is for Arch, so
build both (SDL 3.4.22 used).

    cd /root
    git clone --depth 1 -b release-3.4.22 https://github.com/libsdl-org/SDL.git sdlsrc
    cmake -S sdlsrc -B sdlsrc/build -G Ninja -DCMAKE_BUILD_TYPE=Release -DSDL_TESTS=OFF
    ninja -C sdlsrc/build && ninja -C sdlsrc/build install && ldconfig && rm -rf sdlsrc
    gh repo clone nerdistmonk/basilisk68k -- --depth 1
    cd basilisk68k && ./build_release    # build/release/basilisk68k

## Compiler (Retro68)

    cd /root
    gh repo clone nerdistmonk/MonkDevKit -- --depth 1
    mkdir -p retro68 work/vm work/shared work/docs
    7z x MonkDevKit/retro68-m68k-64893d42a-linux-x86_64.tar.7z -so | tar -x -C retro68

`U` below is the upload folder.

    cd /root/work/vm
    bzcat $U/SYSTEM7.bz2 | cp --sparse=always /dev/stdin SYSTEM7.dsk
    bzcat $U/devkit.bz2 | cp --sparse=always /dev/stdin devkit.dsk
    cp $U/*.rom .
    cp --sparse=always SYSTEM7.dsk SYSTEM7.pristine.dsk
    tar -xjf $U/inside-macintosh-1992-1994.tar.bz2 -C ../docs
    /root/retro68/toolchain/universal-setup/install-universal.sh devkit.dsk

"Cannot convert this file" and the `fenv.h` link message are expected.

## Build

From the repository root:

    cmake -S . -B /root/work/build -G Ninja \
      -DCMAKE_TOOLCHAIN_FILE=/root/retro68/toolchain/m68k-apple-macos/cmake/retro68.toolchain.cmake
    cmake --build /root/work/build

## AppleBridge (controls the Mac by text)

Install it on the working disk, with the emulator off:

    export PATH=/root/retro68/toolchain/bin:$PATH
    cd /root/work && unzip -q -o /root/MonkDevKit/AppleBridge-main.zip
    hmount /root/MonkDevKit/AppleBridgeKit.dmg
    hcopy -m ':AppleBridge' /tmp/ab.bin && hcopy -t ':AppleBridge Prefs' /tmp/abprefs
    humount
    hmount vm/SYSTEM7.dsk
    hcopy -m /tmp/ab.bin ':System Folder:Startup Items:AppleBridge'
    hcopy -t /tmp/abprefs ':System Folder:Preferences:AppleBridge Prefs'
    hcopy -m build/ArLeeTermy.bin ':ArLeeTermy'
    humount

The same last `hcopy -m` line puts a new build on the disk (emulator off).
One such copy came out 512 bytes short (the app failed to launch, error -39), so
if that happens, copy the file back off the disk and compare sizes.

## Emulator config: `/root/work/vm/prefs`

    rom /root/work/vm/Q650.rom
    disk /root/work/vm/SYSTEM7.dsk
    extfs /root/work/shared
    modelid 30
    ramsize 67108864
    screen win/800/600
    ether slirp
    nosound true
    nocdrom true
    nogui true

## Run

Never kill the emulator: it corrupts the disk. Start these three as separate
background tasks, in order. Check the display number is unused first (`:99` was
already taken by the sandbox).

    Xvfb :98 -screen 0 1024x768x24 -nolisten tcp

    cd /root/work/AppleBridge-main/host
    APPLEBRIDGE_HOST_IP=127.0.0.1 APPLEBRIDGE_UPDATE_CHECK=0 python3 -u host_server.py

    DISPLAY=:98 /root/basilisk68k/build/release/basilisk68k --config /root/work/vm/prefs

The server log says `Mac connected` when the Mac is ready (under a minute). Then,
from the same `host` folder:

    python3 send_command.py 'LAUNCH:untitled:ArLeeTermy'
    python3 send_command.py 'TYPE:hello'
    python3 send_command.py 'KEY:13'       # Return
    python3 send_command.py PROCLIST       # what is running
    python3 send_command.py SHUTDOWN       # then wait for the emulator to exit

Stop the server and Xvfb only after the emulator has exited.

`SCREENSHOT` returns a base64 PNG after `STDOUT:<length>`. Use it sparingly: many
screenshots have crashed the sandbox before.

## Testing quirks

- **The user's System 7 focuses whatever the pointer is over.** Hovering, with no
  click, brings that window to the front and gives it the keyboard. Keep the
  pointer over ArLeeTermy while sending keys; resting it on the desktop switches
  to the Finder.
- Hide AppleBridge's log window first (`send_command.py MONITOR:0`), or it can
  take focus.
- Add `hardcursor true` to the emulator prefs, so `xdotool` mouse positions land
  exactly. Use `xdotool` for real typing and dragging on `DISPLAY=:98`.
- In the emulator, host Alt is Command and host Super is Option.
- AppleBridge's `TYPE:` loses characters on long strings. Paste instead:
  `CLIPSET:<base64 of Mac Roman text>`, then Alt+V. `\x1bc` at the start clears
  the terminal.
- To read what ArLeeTermy copied: Alt+C, switch to the Finder, then `CLIPGET`.
  The result can lag one copy behind, so do it twice.
- `PROCLIST` shows what is running; a last column of 1 marks the front program.

## Not yet tried

Running under sway with PipeWire sound, and booting as a IIci (`IICI.rom`).
