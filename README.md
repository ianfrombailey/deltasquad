# Delta Squad: Windows port

![Target](https://img.shields.io/badge/platform-Windows%2010%2B-0078D6)
![Renderer](https://img.shields.io/badge/renderer-Vulkan%201.3%20%7C%20DirectX%2011-AC162C)
![C++17](https://img.shields.io/badge/C%2B%2B-17-00599C?logo=cplusplus)
![CMake](https://img.shields.io/badge/build-CMake-064F8C?logo=cmake)
![decompiled](https://img.shields.io/badge/decompiled-100.00%25-blue)

This fork is based off of ianfrombailey's deltasquad repository, which can be found [here](https://github.com/ianfrombailey/deltasquad)

This is the Windows port (`portwin`) of Delta Squad, a decompilation of *Star Wars: Republic Commando* for the original Xbox. It runs the game natively on Windows, with a Vulkan or DirectX 11 renderer, a launcher and mod support.

The port is built on `portmain`. For the decompilation itself and how it was made, see the README of the `main` branch.

> [!IMPORTANT]
> This repository contains no game data. You need your own copy of *Star Wars: Republic Commando* to build and run the port.

## Contents

- [Features](#features)
- [Requirements](#requirements)
- [Building](#building)
- [Running](#running)
- [Settings](#settings)
- [Mods](#mods)
- [Making a package to share](#making-a-package-to-share)
- [Troubleshooting](#troubleshooting)
- [Repository layout](#repository-layout)
- [Branches](#branches)
- [Decompilation status](#decompilation-status)
- [Legal](#legal)

## Features

**Graphics**

- Vulkan 1.3 (default) and DirectX 11, chosen in the video options
- 4:3, 16:10, 16:9, 21:9 and 32:9 aspect ratios
- FXAA, SMAA and TAA anti-aliasing
- Supersampling up to 3x and anisotropic filtering up to 16x
- FSR 1.0 upscaling, plus FSR 3.1 and FSR 4 with Vulkan on graphics cards that support them
- HDR output
- Frame rate limits of 30-300, or unlimited, and VSync

**Game**

- Keyboard and mouse, and controllers with adjustable rumble
- Field of view from 70 to 120
- Adjustable crosshair size
- Optional headphone mode with 3D sound (HRTF)

**Modding**

- A launcher that installs mods, turns them on and off, and sets their order

## Requirements

**To play**

- Windows 10 or later
- A graphics card with a driver that supports Vulkan 1.3 or DirectX 11
- Your own copy of the game: the PC version, or an extracted Xbox disc image

**To build**

- [MSYS2](https://www.msys2.org), using its **UCRT64** terminal

## Building

Run every command below in the **MSYS2 UCRT64** terminal, in the root of the repository.

### 1. Install the tools and libraries

```bash
pacman -S --needed \
  mingw-w64-ucrt-x86_64-gcc \
  mingw-w64-ucrt-x86_64-cmake \
  mingw-w64-ucrt-x86_64-ninja \
  mingw-w64-ucrt-x86_64-python \
  mingw-w64-ucrt-x86_64-SDL2 \
  mingw-w64-ucrt-x86_64-vulkan-headers \
  mingw-w64-ucrt-x86_64-vulkan-loader \
  mingw-w64-ucrt-x86_64-shaderc \
  mingw-w64-ucrt-x86_64-libvorbis \
  mingw-w64-ucrt-x86_64-ffmpeg
```

`libvorbis` plays the PC version's music and `ffmpeg` plays its movies. The port also builds without them, but then without that music or those movies.

### 2. Add your game files

Make a folder named `game` in the root of the repository.

- **PC version:** copy everything inside `Star Wars Republic Commando\GameData` into `game`.
- **Xbox version:** unpack your disc image with [xdvdfs](https://github.com/antangelo/xdvdfs):

  ```bash
  xdvdfs unpack "<path to iso>" game
  ```

When it's right, the file `game\System\Core.u` exists. Do this before building: without the game files, the port's own menus are not compiled.

Never commit game files.

### 3. Build

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

This makes:

| File | What it is |
|---|---|
| `build/src/Launch/deltasquad.exe` | The game |
| `build/src/Launcher/deltasquad_launcher.exe` | The launcher |
| `build/src/Ucc/ucc.exe` | The script compiler, which the build uses for the port's menus |

The build also writes `game/System/WinPort.ini` and the compiled menus in `game/PortSystem`.

After changing code, only the second command is needed. To build just the launcher:

```bash
cmake --build build --target deltasquad_launcher
```

## Running

From the MSYS2 UCRT64 terminal:

```bash
./build/src/Launch/deltasquad.exe BASEDIR="$(cygpath -m "$PWD")/game/System/"
```

To use the launcher, or to start the game from Explorer, [make a package](#making-a-package-to-share) first. The launcher expects `deltasquad.exe` and the `game` folder next to it.

Saves are kept in `%APPDATA%\deltasquad\U`.

## Settings

Most settings are in the game's options menus. The video settings are stored in the `[Video]` section of `game\System\PortSettings.ini`:

| Key | Values |
|---|---|
| `RenderDevice` | `VULKAN`, `DIRECTX 11` (used from the next start) |
| `DisplayMode` | `WINDOWED`, `FULLSCREEN` |
| `AA` | `OFF`, `FXAA`, `SMAA`, `TAA` |
| `SSAA` | `OFF`, `1.5X`, `2X`, `3X` |
| `Anisotropy` | `OFF`, `2X`, `4X`, `8X`, `16X` (default) |
| `FSRSharpness` | `0` (sharpest) to `2` (softest), `3` for none. FSR 1.0 only, not in the menus |

## Mods

Drop a mod folder or `.zip` on the launcher window, or put the folder in `game\Mods`, then tick it in the launcher's Mods screen. Mods never change the original game files, so turning one off restores the game.

A mod is laid out like the game's own folders and only holds the files it adds or replaces:

```
game\Mods\MyMod\
    mod.ini              (optional: the name and description)
    Textures\
    StaticMeshes\
    Maps\
    System\
```

To start the game with mods without the launcher, add `-MODS=ModA;ModB` (in quotes in a terminal). The first mod in the list wins.

See [docs/mods.md](docs/mods.md) for how to make mods, including loose textures and HD fonts.

## Making a package to share

After building:

```bash
tools/package_windows.sh
```

This makes `dist/deltasquad`, with the game program, the launcher, the DLLs they need and the port's own files. It runs without MSYS2. Whoever uses it copies the contents of their own `GameData` folder into its `game` folder and starts `deltasquad_launcher.exe`.

- **Headphone mode:** install `mingw-w64-ucrt-x86_64-openal` first, so the script can include the HRTF file. Without it, the option isn't shown.
- **Smaller package:** `tools/build_slim_ffmpeg.sh` builds a small FFmpeg with only what the game's movies need. The script explains how to use it.

## Troubleshooting

| Problem | What to try |
|---|---|
| The game closes right away | Start it from a terminal and read the last lines |
| Graphics errors with Vulkan | Look in `vulkan.log`. It lists the graphics cards found and any errors |
| Graphics errors with DirectX 11 | Look in `d3d11.log` |
| No Vulkan 1.3 support | Update the graphics driver, or set `RenderDevice=DIRECTX 11` |
| Stutter the first time you play | Normal: shaders and pipelines are compiled once and then kept on disk |
| Only libraries are built, no game | Run CMake again with `-DDELTASQUAD_WIN_LIBS_ONLY=OFF` |
| `shaderc not found` | Install the packages from [step 1](#1-install-the-tools-and-libraries), then run CMake again |
| No music or movies | Check the CMake output for the `libvorbis` and `ffmpeg` warnings |

When you report a problem, please add your graphics card, Windows version, the renderer you used and the log file.

## Repository layout

| Path | Contents |
|---|---|
| `src/` | Decompiled C++, one folder per Unreal module |
| `src/Port/Win` | The Windows host: window, input, audio, Vulkan and DirectX 11 |
| `src/Port/Common` | Code shared by the ports |
| `src/Port/Script` | The port's own menus, in UnrealScript |
| `src/Launcher` | The launcher |
| `src/Ucc` | The script compiler |
| `docs/` | Notes on the engine, the port and modding |
| `tools/` | Packaging, extraction and analysis scripts |
| `symbols/`, `progress/` | Recovered names and decompilation progress |
| `game/` | Your own game files, not part of the repository |

## Branches

| Branch | Contents |
|---|---|
| `main` | The decompilation only |
| `portmain` | The shared changes that make the game playable, with the macOS (Metal) backend |
| **`portwin`** | **This Windows port** |
| `portvita` | The PlayStation Vita port |
| `portmac` | The original macOS port that `portmain` was made from |

## Decompilation status

<!-- progress -->
**100.00%** decompiled (2,694,583 / 2,694,583 bytes, 12,356 / 12,356 functions)
<!-- /progress -->

This is a non-matching decompilation: the code is meant to behave like the original, but does not compile to the same binary. The figure includes unedited Ghidra output that the game does not use, and leaves out Xbox platform code. The README of the `main` branch explains how it is counted.

## Legal

This is an unofficial fan project. It is not affiliated with or endorsed by Lucasfilm, Disney, Epic Games, Microsoft or any other rights holder. *Star Wars* and *Republic Commando* are trademarks of their owners.

### Third-party software

| Software | Used for |
|---|---|
| [Qhull](http://www.qhull.org) | Convex hulls in the physics code |
| [zlib](https://zlib.net) 1.1.3 | Compression |
| [AMD FidelityFX](https://gpuopen.com) | FSR upscaling |
| NVIDIA FXAA 3.11 | Basis of the FXAA pass |
| [SDL](https://www.libsdl.org) | Window, input and audio |
| [shaderc](https://github.com/google/shaderc) and the Vulkan loader | Vulkan renderer |
| [libvorbis and libogg](https://xiph.org) | Music |
| [FFmpeg](https://ffmpeg.org) | Movies |
| [OpenAL Soft](https://github.com/kcat/openal-soft) default HRTF, derived from the [SADIE II database](https://www.york.ac.uk/sadie-project/database.html) (University of York) | Headphone mode (optional) |

Each of these is covered by its own licence.
