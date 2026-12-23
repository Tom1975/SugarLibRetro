# SugarLibRetro

Libretro core of [Sugarbox](https://github.com/Tom1975/SugarboxV2): the [CPCCore](https://github.com/Tom1975/CPCCore)
emulator of the Amstrad CPC 464, 664, 6128 and 6128 Plus, for RetroArch and the other libretro frontends.

## What works

- Machines (core option `Machine`): CPC 6128 (UK, FR, SP), CPC 464 (UK, FR), CPC 664 (UK), CPC 6128 Plus (EN, FR).
  A cartridge (`.cpr`) starts a 6128 Plus. Core option `CRTC type`: the CRTC of the machine, or type 0 to 4.
- Content: disks (`dsk`, `edsk`, `hfe`, `ipf`, `scp`, `raw`), tapes (`cdt`, `tzx`, `wav`, `voc`, `csw`), snapshots
  (`sna`), cartridges (`cpr`), lists of disks (`m3u`, one path a line). A disk or a tape is run at start (core option
  `Run the disk or tape at start`).
- Disk control: the frontend ejects the disk of drive A and inserts another one of the list (or adds one).
- Picture: 768 x 272, the visible part of the PAL frame, 50.08 frames a second.
- Sound: 44100 Hz stereo.
- Keyboard: the keys of the host on the CPC matrix, by position (UK layout).
- Joysticks: two joypads, Fire 1 = B, Fire 2 = A. Joypad 1 also types RETURN (Start), SPACE (Select), 1 (X), 2 (L),
  3 (R), for the menus of the games.
- Save states.

The ROMs, machine files and Plus system cartridges are built into the core: they are written in
`<RetroArch system directory>/Sugarbox` when missing or different (a new core brings its own files).

`resources/CONF/KeyboardMaps.ini` differs from the one of SugarboxV2: the ENGLISH map has the key `@` / `|` (line 3,
bit 2), without which `|TAPE` and `|CPM` cannot be typed on a UK machine.

## Build

```
git submodule update --init --recursive
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
```

The core is `build/SugarLibRetro/sugarbox_libretro.so` (`.dll`, `.dylib`), with `SugarLibRetro/sugarbox_libretro.info`.

`tools/retro_probe.cpp` is a minimal frontend to check the core without RetroArch (Linux):

```
g++ -std=c++17 -o retro_probe tools/retro_probe.cpp -ldl
./retro_probe build/SugarLibRetro/sugarbox_libretro.so /tmp/system 300 out.ppm game.dsk
```
