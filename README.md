# ArLeeTermy

A terminal window for 68k Macintosh.

There is no shell yet: what you type is echoed back.

## Building

You need [Retro68](https://github.com/autc04/Retro68) built with Apple's Universal
Interfaces, and CMake.

    cmake -S . -B build -DCMAKE_TOOLCHAIN_FILE=<Retro68 build>/toolchain/m68k-apple-macos/cmake/retro68.toolchain.cmake
    cmake --build build

The application is `build/ArLeeTermy.bin` (MacBinary).

## Portions of code are based on 
- SSHeven by cy384, BSD 2-Clause (`LICENSE`), [ssheven](https://github.com/cy384/ssheven)
- AppleBridge by Loet Luemmel/knuddlmac, MIT (`libvterm/LICENSE`), [AppleBridge]([https://github.com/cy384/ssheven](https://github.com/LoetLuemmel/AppleBridge))
- libvterm by cy384, BSD 2-Clause (`LICENSE`)
