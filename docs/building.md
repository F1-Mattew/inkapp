# Building

## Desktop (simulator)

You need a C compiler (gcc or clang) and `make`.

```sh
make            # build/host/mathlab, with the headless simulator
make test       # unit tests + content check + simulator tour
make preview    # render every card into build/preview/
```

The simulator runs a script of taps and pen strokes and writes PNG screenshots. Here is the script format, from `core/src/platform/sim/sim.c`:

```
tap X Y
pen X1 Y1 X2 Y2 ...     a stylus stroke
erase X1 Y1 X2 Y2 ...   a stroke with the stylus eraser end
highlight X1 Y1 ...     a stroke with the stylus button held
shape X1 Y1 ...         a pen stroke that rests 0.7 s before lifting
wait MS                 let time pass with no input
next | prev | power     buttons
shot NAME               save build/shots/NAME.png
```

```sh
build/host/mathlab --root build/root --data /tmp/mb --sim my-script.txt --shots /tmp/shots
```

(`make test` creates `build/root`, with links to the fonts and the content.)

## Kobo (cross-compilation)

`make package-apps` also needs [Go](https://go.dev/dl/) 1.26 or newer, for the network helper of [Sync](sync.md).

You need [Zig](https://ziglang.org) 0.17 or newer (CI uses 0.17.1), which brings a cross C compiler and the musl C library. The binary is linked statically, so it does not depend on the Kobo's system libraries.

```sh
git submodule update --init third_party/FBInk
git -C third_party/FBInk submodule update --init stb
make kobo       # build/kobo/mathlab-bin (ARMv7, static)
make package    # build/kobo/mathlab/ = binary + launcher script + fonts + content
```

If Zig is not on your PATH, pass it explicitly: `make kobo ZIG=/path/to/zig`. It is also available on PyPI (`pip install ziglang`, then `ZIG="python -m ziglang"`).

FBInk is compiled straight from its sources, in a MINIMAL configuration with drawing and image support. Its Kobo build includes `<i2c/smbus.h>` for an accelerometer quirk of other models. `third_party/fbink-shim/` provides that one function, so FBInk's i2c-tools submodule is not needed.
