# Thinkin' Science — Universal 2

Runs Software MacKiev's 2008 Mac OS X release of Edmark's *Thinkin' Science*
(a 32-bit Intel Carbon app) on current macOS, on both Apple silicon and Intel.

The original `i386` executable is not modified. `tsrun` loads it into an
embedded x86 CPU emulator ([Unicorn](https://www.unicorn-engine.org/)) and
supplies its own versions of the system calls it imports: Carbon events and
windows, QuickDraw, the Sound Manager, the bits of QuickTime used for the
publisher intro, the Resource and File Managers, CoreFoundation and so on.
Graphics, input and audio go through SDL2.

## Building

Needs the Xcode command line tools and CMake. Everything else is in this
folder:

| Folder | Contents |
| --- | --- |
| `src/` | `tsrun`, the compatibility layer |
| `scripts/` | build scripts and the installer unpacker |
| `deps/prefix/` | universal static `libSDL2.a` and `libunicorn.a` with their headers |
| `deps/unicorn/` | Unicorn source, for rebuilding `libunicorn.a` |
| `game/` | the original game as extracted from the MacKiev disk image (not for redistribution; ignored by git) |
| `test/` | headless play-testing scripts (see below) |
| `analysis/` | the game's i386 executable and its disassembly, for looking up call sites |

Build the app:

```bash
scripts/build_app.sh deps/prefix "game/Thinkin' Science/Thinkin' Science.app" dist
```

This builds `tsrun` for both architectures, joins them with `lipo` and copies
the original game, unchanged, into `Contents/Resources/Game/Thinkin' Science`.
It then writes an `Info.plist` and signs the bundle ad hoc. The result is
`dist/Thinkin' Science.app`.

To rebuild Unicorn:

```bash
scripts/build_unicorn.sh deps/unicorn deps/prefix
```

Unicorn has to be built once per architecture and then combined with `lipo`.
A single CMake build for `arm64;x86_64` picks one host code generator for
both slices, and the `x86_64` slice then crashes running the ARM code its JIT
emits. The script handles that.

`deps/unicorn` carries one fix, in `qemu/include/tcg/tcg-apple-jit.h`.
`JIT_CALLBACK_GUARD` restored the thread's JIT write protection after a hook
but not `uc->current_executable`. When a hook ran guest code itself (a nested
`uc_emu_start`, which `tsrun` does for event handlers and timers), the two
could disagree afterwards. The next translated block then ran from a page
that was still writable, which crashes with SIGBUS on Apple silicon.
Thinkin' Science happened not to hit this, but ClueFinders did. The guard now
updates both.

The game comes from the MacKiev disk image (`Thinkin_Science.dmg`); its
installer archive can be unpacked with `scripts/unpack_zp.py` (see the script
for the manifest step).

## Running

Open the built app. Started without arguments, `tsrun` runs the copy of the
game inside its own bundle. You can also give it the path to an original
`Thinkin' Science.app`.

The game runs full screen; **Cmd-F** switches between full screen and a
window.

Environment variables used for testing:

| Variable | Effect |
| --- | --- |
| `TS_WINDOWED=1` | start in a window |
| `TS_SCREEN=WxH` | size of the virtual screen (default: display aspect at 800 high) |
| `TS_SUPPORT=<dir>` | where preferences and player files go (default `~/Library/Application Support/Thinkin' Science`) |
| `TS_HEADLESS=1` | no window; frames are only kept for screenshots |
| `TS_SCRIPT=<file>` / `TS_CONTROL=<fifo>` | scripted input: `wait`, `click`, `down`, `up`, `move`, `key`, `shot`, `clickcolor`, `trace on/off`, `quit` (see `src/host.cpp`) |
| `TS_LOG=1` | log calls, missing resources and host crashes to stderr |
| `TS_TRACE=1` | log every imported call (very verbose) |

## Testing

`test/run.sh [secs]` builds an arm64 `tsrun` into `build/` and runs the game
headless for a while; `TS_SCRIPT` feeds it input. `test/bg.sh start|cmd|stop`
keeps a headless game running behind a control FIFO, and `test/do.sh`,
`test/visit.sh` and `test/signin.txt` drive it (sign in, enter the activity
under a radar blip, screenshot, return to the hub). Screenshots go to
`test/shots/`, and `test/support/` holds test preferences with the license
already accepted.

## Layout

| File | Role |
| --- | --- |
| `src/emu.*`, `macho.*`, `heap.*` | Mach-O loader, guest memory, import thunks, calls back into guest code |
| `src/window.cpp` | Carbon Event Manager and Window Manager, window compositing |
| `src/qd.cpp`, `pict.cpp`, `text.cpp` | QuickDraw, PICT decoding (incl. QuickTime-compressed PICTs), text via CoreText |
| `src/controls.cpp` | Control Manager, nib loading (`TSDialogs.nib`), Data Browser |
| `src/sound.cpp`, `movie.cpp` | Sound Manager channels and the intro movie |
| `src/resources.cpp`, `files.cpp`, `cf.cpp` | Resource Manager, File Manager, CoreFoundation |
| `src/misc.cpp`, `toolbox.cpp`, `libc.cpp` | alerts, cursors, menus, timing, libc |
| `src/host.cpp` | SDL window, input, audio device, screenshots, scripted input |

## Status

Tested from a fresh start: the license screen, the publisher intro, sign-in
(Guest), the Control Room hub with its radar, Animal Tracking, Day and Night,
What Did You See?, Fun Physics (levels and Explore) and the Science Web.
Mystery Cave didn't come up on the radar during testing, so it hasn't been
seen running.

Known gaps:

- The game polls in tight loops. `TickCount` sleeps once the game has asked
  for the time 100 times within one tick, which brings idle CPU use down
  from a full core to roughly a quarter of one.
- Printing reports "cancelled" and the Navigation Services dialogs return
  "cancel".
