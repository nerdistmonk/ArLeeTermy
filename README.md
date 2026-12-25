# ArLeeTermy

A terminal window for 68k Macintosh, based on
[ssheven](https://github.com/cy384/ssheven) by cy384, with SSH removed.

There is no shell yet: what you type is echoed back.

## Building

You need [Retro68](https://github.com/autc04/Retro68) built with Apple's Universal
Interfaces, and CMake.

    cmake -S . -B build -DCMAKE_TOOLCHAIN_FILE=<Retro68 build>/toolchain/m68k-apple-macos/cmake/retro68.toolchain.cmake
    cmake --build build

The application is `build/ArLeeTermy.bin` (MacBinary).

## Sources and licences

| Files | From | Commit | Licence |
|---|---|---|---|
| `main.c`, `console.*`, `termy.h`, `termy.r`, `constants.r`, `icons.r`, `unicode.h` | cy384/ssheven (modified) | `7d599d6` | BSD 2-Clause (`LICENSE`) |
| `libvterm/` | cy384/libvterm | `e3bf622` | MIT (`libvterm/LICENSE`) |
