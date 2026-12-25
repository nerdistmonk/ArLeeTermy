# Credits

ArLeeTermy is designed by [nerdistmonk](https://github.com/nerdistmonk)
(R.Shaklfrd), and programmed by Claude.

## Code and artwork in ArLeeTermy

| Who | What | Licence |
|---|---|---|
| [cy384](https://github.com/cy384) | [ssheven](https://github.com/cy384/ssheven), which ArLeeTermy started from: the window, terminal drawing, preferences and icons. Also the [libvterm fork](https://github.com/cy384/libvterm) used here | BSD 2-Clause (`LICENSE`) |
| Paul Evans | [libvterm](https://www.leonerd.org.uk/code/libvterm/), the terminal emulation engine | MIT (`libvterm/LICENSE`) |
| Markus Kuhn | Character width code inside libvterm (`libvterm/src/unicode.c`) | Permissive, notice in the file |
| [NCBI C++ Toolkit](https://github.com/ncbi/ncbi-cxx-toolkit-public) | The tables in `unicode.h` that show look-alikes for characters the Mac lacks | See the project |
| [Retro68](https://github.com/autc04/Retro68) | Sample code for the outline around a dialog's default button | See the project |

## Tools used to build and test it

| Who | What |
|---|---|
| Wolfgang Thaller ([autc04](https://github.com/autc04)) and contributors | [Retro68](https://github.com/autc04/Retro68), the compiler |
| Apple | Universal Interfaces, and the *Inside Macintosh* books |
| [nerdistmonk](https://github.com/nerdistmonk) | [Basilisk68k](https://github.com/nerdistmonk/basilisk68k), our own Mac emulator. It is a modernized fork of Basilisk II (GPL), by Christian Bauer and contributors |
| Loet Luemmel/knuddlmac | AppleBridge (MIT), used to control the emulated Mac during testing |
