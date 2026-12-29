# Delta Squad

![decompiled](https://img.shields.io/badge/decompiled-100.00%25-blue)
![C++17](https://img.shields.io/badge/C%2B%2B-17-00599C?logo=cplusplus)
![CMake](https://img.shields.io/badge/build-CMake-064F8C?logo=cmake)
![Clang](https://img.shields.io/badge/compiler-Clang-262D3A?logo=llvm)
![Target](https://img.shields.io/badge/target-Xbox-107C10)
![Host](https://img.shields.io/badge/builds%20on-macOS-000000?logo=apple)

Delta Squad is a decompilation of *Star Wars: Republic Commando* for the original Xbox (USA release). The project reconstructs the game's C++ source from `Default.xbe`.

This decompilation is non-matching. The code is meant to compile and behave like the original, and the compiled output does not match the original binary.

This is the `portvita` branch, the PlayStation Vita port. The branch is built on `portmain` and also keeps the macOS build. The Vita renderer is a native SceGxm backend (`src/Port/Vita/VitaGxm.cpp`) with Cg shaders compiled by SceShaccCg and compiled ahead of time with Sony's `psp2cgc`; the earlier vitaGL backend (`VitaGfx.cpp`) stays in the tree as a reference only and is not linked. See [PlayStation Vita port](#playstation-vita-port) to install and play it.

> [!IMPORTANT]
> This repository contains no game files. You need your own copy of the game to build and run the project.

## Branches

| Branch | Contents |
|---|---|
| `main` | The decompilation only, with no port work. Builds on macOS but does not run as a client. |
| `portmain` | All code changes made to the game to make it playable, with the macOS backend (Metal renderer). If you want to fork the project, this is most likely the branch to start from. |
| `portvita` | The PlayStation Vita port, built on `portmain`. |
| `portmac` | The original macOS port branch that `portmain` was made from. |
| `portgxm` | The PlayStation Vita port, built on `portvita`. |

The other branches (`actor`, `arrays`, `dk`, `karma`, `loadmap`, `meshanim`, `qhull`) are earlier decompilation work and are already merged into `main`.

## PlayStation Vita port

### Requirements

- A Vita running HENkaku or Ensō, with **Enable Unsafe Homebrew** turned on in HENkaku Settings. The app uses the larger memory budget, which needs unsafe homebrew.
- `libshacccg.suprx` in `ur0:data/` (or `ur0:data/external/`). Extract it on the Vita with [ShaRKF00D](https://github.com/Rinnegatamante/ShaRKF00D). It is only needed if a shader is missing from the shipped pack; every shader the game uses is precompiled (see Shaders below), but keep it installed.
- A disc image of the USA Xbox release. A full disc image and an XISO both work.
- About 3.5 GB free on `ux0:` for the image, plus room for the shader cache.

### Install

1. Download `deltasquad.vpk` from the latest release on the Releases page and install it with VitaShell.
2. Copy the game's `.iso` into `ux0:data/deltasquad/`. Create the folder if it does not exist. Only one `.iso` is read, so keep one in the folder.
3. Start Delta Squad from the LiveArea.

The vpk ships a pack of precompiled shaders (`app0:shader_cache/shaders.pak`, about 2,035 programs). The game reads them straight from the vpk, so there is no first-boot shader copy. Any shader not in the pack is compiled once and remembered in `ux0:data/deltasquad/shaders.bin`.

An extracted copy of the game also works in place of the `.iso`: put its folders (`System`, `media`, `Movies` and the rest) directly in `ux0:data/deltasquad/`.

### Controls

| Vita | Xbox |
|---|---|
| Left stick | Left stick |
| Right stick | Right stick |
| Cross | A |
| Circle | B |
| Square | X |
| Triangle | Y |
| L | Left trigger |
| R | Right trigger |
| D-pad | D-pad |
| Start | Start |
| Select | Back |
| Rear touch, top left | White |
| Rear touch, top right | Black |
| Rear touch, bottom left | Left stick click |
| Rear touch, bottom right | Right stick click |

The rear touch buttons are the four quarters of the middle of the rear pad. The outer edges, where hands hold the Vita, are ignored. In-game actions follow the Xbox defaults for each button.

### Settings

The Vita has no video options menu. The port adds one setting to the game's own options menu:

| Setting | Values | Default |
|---|---|---|
| Frames ahead | `1 (LOW LAG)`, `2 (FASTER)` | 1 |

`2` lets the game run one more frame ahead of the screen, which gives a higher frame rate with more input lag. The change applies at once and is saved.

Fixed behavior:

- Frame rate is capped at 30 FPS and VSync is off.
- Gameplay runs at 333 MHz CPU, 166 MHz bus and 166 MHz GPU for battery life. The clocks are raised to 444/222 MHz only while a level loads.
- The render resolution follows the GPU load, up to the native 960x544. The `renderscale` file below fixes it at one value.
- If the console has a CapUnlocker-style fourth core, a worker thread runs on it (skeleton posing, skinning, particle vertices, batched index copies). Without it the worker shares cores 0 and 1.
- Bloom, screen fades and the visor effects are left on (`FrameFXDisabled=False`).

### Files in `ux0:data/deltasquad`

| File | Contents |
|---|---|
| `*.iso` | The game image |
| `System/` | Settings the game writes (`User.ini` and the port's video settings) |
| `U/` | Save games, under `U/UDATA` |
| `T/`, `Z/` | The Xbox's `T:` and `Z:` drives (title data and cache) |
| `log.txt` | Log of the current run. `log_prev.txt` is the run before it. Include both when reporting a bug. |
| `shaders.bin` | Shaders compiled on the console that are not in the shipped pack. Safe to delete. |
| `cmdline.txt` | Optional. Extra command line arguments, one per word. A map name first starts in that map, for example `GEO_01A.ctm`. |
| `renderscale` | Optional. One number from `0.5` to `1.0` that fixes the render scale. |

Other files the port checks for are development switches: `padseq.txt`, `fixedstep`, `tracedraws`, `depthkeep`, `norenderthread` and `zbias`. Leave them out for normal play.

The port's `VitaPort.ini` is built into the vpk (`app0:System/VitaPort.ini`), not stored in `ux0:data/deltasquad/System/`. The only file you will find there is `VitaSettings.ini`, which holds the port's own video settings and may contain just a `[video]` line.

### Known issues

- The brightness option does nothing.
- Frame rate is below 30 FPS in some places: near explosions and large particle effects, and in wide outdoor areas such as the Geonosis trenches (dips to the low-twenties).
- Lightmap and shadow artifacts remain on some surfaces, mainly in the prologue and on ceilings and crates, and the BSP walls of the first Geonosis tunnel can flicker as if a light is switching.
- The rappelling rope (GEO_01A start and Sun Fac's room) does not draw, and the briefing hologram can be missing at the start of the GEO_01 briefing.
- Autosaves can stall the game for up to about half a second, and level loads are long.
- Kashyyyk canopy and plants may be brighter than on the Xbox.
- Some reflective surfaces (bacta tanks, screens, glass, floors) show colored noise.
- Squad mates sometimes walk into walls, stand idle under fire or return to an old position.

### Credits

- Rinnegatamante for vitaShaRK (the runtime Cg compiler used for any shader outside the pack), ShaRKF00D, vitaGL (the earlier renderer) and the Vita build of math-neon (by Lachlan Tychsen-Smith).
- The VitaSDK team for the toolchain.
- The Vita3K team, whose emulator was used to test renders.
- TheFloW and the HENkaku and Ensō teams, and VitaShell.
- antangelo for xdvdfs.
- Jean-loup Gailly and Mark Adler for zlib.
- The NSA's Ghidra team. The decompilation was done in Ghidra.

*Star Wars: Republic Commando* was developed and published by LucasArts. This project is not affiliated with or endorsed by Lucasfilm, LucasArts or Disney.

## Status

<!-- progress -->
**100.00%** decompiled (2,694,583 / 2,694,583 bytes, 12,356 / 12,356 functions)
<!-- /progress -->

The figure is weighted by function size. It leaves out the C runtime ranges and the 299 Xbox platform functions in `progress/platform.csv` (Direct3D renderer, Xbox audio, Xbox client and viewport, and parts of Xbox Live). The roots of that list are in `progress/platform-roots.txt`, and `tools/platform.sh` expands them.

The 100% does not mean all of the code is hand-written. Each row in `progress/done.txt` is one of these:

| Kind | Bytes | Share | Label in `done.txt` |
|---|---|---|---|
| C++ in `src/` | 2,144,213 | 79.6% | none |
| Ghidra's decompiler output, compiled as C | 513,283 | 19.0% | `(ghidra text)` |
| Compiler-generated code with no source to write | 37,087 | 1.4% | `(compiler generated)` |

- The Ghidra text is in `src/TextRows`. It covers Xbox libraries above address `0x240000` (Direct3D, Xbox Live, C and C++ runtime, a voice library, static initializers) and small functions of 400 bytes or less below it. It builds, nothing links it, and it has not been read. Functions the game really needs from it still have to be written as C++.
- The C++ total includes 55 zlib functions written from the public zlib 1.1.3 source.
- Some Xbox-only code is written but is not called by the ports: `src/XboxDrv`, `src/Launch/Src/XboxMain.cpp` and the Xbox allocators in `src/Core`. The ports replace the Xbox client, renderer, audio and movie player with their own in `src/Port`.

What has been tested:

- The unit tests in `src/Tests` pass.
- The game runs as a macOS client with a Metal renderer, with audio and movies.
- The Vita port runs the campaign on hardware. The open problems are listed under [Known issues](#known-issues).

To update the progress figure above, run:

```
python3 tools/progress.py --readme
```

## Target

| | |
|---|---|
| Game | Star Wars: Republic Commando (USA), original Xbox |
| Executable | `Default.xbe` (built 2005-01-26, original name `XBoxLaunch.exe`) |
| Title ID | `0x4C410013` |
| SDK | XDK 5849 (Visual C++ 7.1) |
| Engine | Unreal Engine 2 (modified), package version 159 |

## Building

The Vita build needs the macOS build first, since the macOS build's script compiler makes the port's script package (`game/PortSystem/XInterfaceCTMenus.u`).

### Requirements

- macOS with the Xcode Command Line Tools
- CMake and Ninja:

  ```
  brew install cmake ninja
  ```

- An extracted copy of the game

### 1. Extract the game

Unpack your disc image with [xdvdfs](https://github.com/antangelo/xdvdfs):

```
xdvdfs unpack "<path to iso>" <extract dir>
```

### 2. Link the game files

Create a link named `game` in the repository root that points to the extracted directory:

```
ln -s <extract dir> game
```

`game/` is ignored by git. Game files must never be committed.

### 3. Build for macOS

```
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build
```

### 4. Run on macOS

```
./build/src/Launch/deltasquad BASEDIR=$PWD/game/System/
```

`BASEDIR` must point to the game's `System` directory. The engine reads `User.ini` from there, and `MacPort.ini` in place of `System.ini`.

Before the first run, build `MacPort.ini` from your copy of the game. It is `System.ini` with the values in `src/Port/Mac/MacPort.ini` replaced:

```
python3 tools/make_port_ini.py
```

Add `-SERVER` to the command line to run without a client. Put a map first to start in it, for example `GEO_01A.ctm`.

Keyboard: WASD moves, arrow keys look, Space is A, Q is B, E is X, R is Y, F and G are the right and left triggers, Tab and T are black and white, Return is Start, Esc is Back, and IJKL is the D-pad. A connected game controller also works.

Environment variables for development: `DELTASQUAD_NOPRESENT` draws to an offscreen target instead of the window, `DELTASQUAD_DUMP_DIR` writes every 30th frame there as a PPM, `DELTASQUAD_TEX_LOG` logs each texture upload, `DELTASQUAD_GPU_LOG=n` logs the draw calls of the first frame after frame `n` that draws anything, and `DELTASQUAD_PAD_SEQ="a@5-5.2,ly+@10-14"` holds pad controls between two times in seconds.

### 5. Build for the Vita

Requirements:

- [VitaSDK](https://vitasdk.org), with `VITASDK` set, including `vitashark` and the `SceShaccCg` stubs. vitaGL is no longer needed.
- Python 3 (the build packs the shaders with it).
- To regenerate the shader pack: Sony's `psp2cgc` on the `PATH` or at its SDK location, plus the game's `.iso`.

Build:

```
cmake -S . -B build-vita -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo \
  -DCMAKE_TOOLCHAIN_FILE=$VITASDK/share/vita.toolchain.cmake
cmake --build build-vita
```

The output is `build-vita/src/Launch/deltasquad.vpk`. The build writes `VitaPort.ini` from your game's `System.ini` with `tools/make_port_ini.py --port Vita` and puts it in the vpk with the port's script package, button pictures and LiveArea images.

The vpk also ships `shaders.pak`, which the build makes from the compiled shaders in `game/PortSystem/ShaderCache` with `tools/shader_pack.py`. The compiled shaders are not in the repository. Without them the Vita compiles each shader the first time it is drawn, which stutters.

#### Shaders

All shaders are compiled ahead of time with `psp2cgc` and packed into the vpk. Rerun these whenever `GVertexCg` or `GFragmentCg` in `VitaGxm.cpp`, or `HardwareShaderCg.cpp`, change:

```
python3 tools/offline_compile_shaders.py            # the fixed function shaders
python3 tools/offline_compile_hw_shaders.py         # the game's hardware shaders
```

`offline_compile_hw_shaders.py` reads the `UHardwareShader` objects (about 100, in 17 packages) out of your `.iso`, translates them with `tools/hw_translate` (built from `src/Port/Vita/HardwareShaderCg.cpp`, so hashes match the console exactly) and compiles them with `psp2cgc`. The result is about 2,035 shaders in total. A boot log line `shader pack: 2035 shaders shipped` and `0 shaders built` during play confirm the pack is in use.

### Tests

```
./build/src/Tests/coretests
```

### Troubleshooting

If linking fails with `unknown architecture arm64e.x1`, the installed macOS SDK is newer than the linker. Pass a matching SDK to CMake, for example:

```
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug \
  -DCMAKE_OSX_SYSROOT=/Library/Developer/CommandLineTools/SDKs/MacOSX26.5.sdk
```

## Code requirements

The code must not depend on pointer size. Script bytecode stores object and name references as 4-byte indices. The Xbox allocators in `src/Core/Src/FMallocXbox.cpp` are an exception: they compile on 64-bit but only work with 32-bit addresses, and the ports do not use them.

## Repository layout

| Path | Contents |
|---|---|
| `src/` | Decompiled C++, one directory per Unreal module |
| `src/Port` | The ports: shared client, render device, audio and movie code in `Common`, `Audio` and `Movie`, and one folder per host (`Mac`, `Vita`) |
| `src/Port/Script` | UnrealScript the ports add (video options and frames ahead menus) |
| `src/Ucc` | Script compiler used to build the port's script package |
| `src/XboxDrv` | Xbox client, viewport and movie player, not linked into the ports |
| `src/TextRows` | Ghidra decompiler output compiled as C, not linked |
| `docs/` | Findings on the engine, classes and file formats |
| `tools/` | Extraction, analysis and code generation scripts |
| `symbols/` | Function, class and native names recovered from the executable |
| `progress/` | Function list exported from Ghidra and the list of finished functions |
| `scripts/` | Decompiled UnrealScript, generated locally and ignored by git |
| `game/` | Link to your extracted game files, ignored by git |

Analysis is done in Ghidra. The Ghidra project is kept outside the repository.
