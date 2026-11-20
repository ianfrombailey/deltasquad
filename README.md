# Delta Squad

![decompiled](https://img.shields.io/badge/decompiled-100.00%25-blue)
![C++17](https://img.shields.io/badge/C%2B%2B-17-00599C?logo=cplusplus)
![CMake](https://img.shields.io/badge/build-CMake-064F8C?logo=cmake)
![Clang](https://img.shields.io/badge/compiler-Clang-262D3A?logo=llvm)
![Target](https://img.shields.io/badge/target-Xbox-107C10)
![Host](https://img.shields.io/badge/builds%20on-macOS-000000?logo=apple)

Delta Squad is a decompilation of *Star Wars: Republic Commando* for the original Xbox (USA release). The project reconstructs the game's C++ source from `Default.xbe`.

This decompilation is non-matching. The code is meant to compile and behave like the original, and the compiled output does not match the original binary.

Every counted function is now accounted for. This branch holds the decompilation only. The ports that make the game playable are on other branches, listed in [Branches](#branches).

> [!IMPORTANT]
> This repository contains no game files. You need your own copy of the game to build and run the project.

## Branches

| Branch | Contents |
|---|---|
| `main` | The decompilation only, with no port work. Builds on macOS but does not run as a client. |
| `portmain` | All code changes made to the game to make it playable, with the macOS backend (Metal renderer). If you want to fork the project, this is most likely the branch to start from. |
| `portvita` | The PlayStation Vita port, built on `portmain`. |
| `portmac` | The original macOS port branch that `portmain` was made from. |

The other branches (`actor`, `arrays`, `dk`, `karma`, `loadmap`, `meshanim`, `qhull`) are earlier decompilation work and are already merged into `main`.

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
- Some Xbox-only code is written but is not called by the macOS build: `src/XboxDrv`, `src/Launch/Src/XboxMain.cpp` and the Xbox allocators in `src/Core`. Calls into XAPI, Direct3D and the XMV decoder stop the program with a fatal error.

What has been tested:

- The unit tests in `src/Tests` pass.
- Earlier versions ran as a dedicated server: server travel and bot movement worked. The code added since then has not been run in the game.
- This branch has no graphics, audio or window backend, so it does not run as a client. The game runs on the port branches (see [Branches](#branches)).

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

### 3. Build

```
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build
```

### 4. Run

```
./build/src/Launch/deltasquad BASEDIR=$PWD/game/System/
```

`BASEDIR` must point to the game's `System` directory. The engine reads `System.ini` and `User.ini` from there.

Add `SERVER` to the command line to run without a client. Running as a client needs one of the port branches described in [Branches](#branches).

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

The code must not depend on pointer size. Script bytecode stores object and name references as 4-byte indices. The Xbox allocators in `src/Core/Src/FMallocXbox.cpp` are an exception: they compile on 64-bit but only work with 32-bit addresses, and the macOS build does not use them.

## Repository layout

| Path | Contents |
|---|---|
| `src/` | Decompiled C++, one directory per Unreal module |
| `src/XboxDrv` | Xbox client, viewport and movie player, not linked into the macOS build |
| `src/TextRows` | Ghidra decompiler output compiled as C, not linked |
| `docs/` | Findings on the engine, classes and file formats |
| `tools/` | Extraction, analysis and code generation scripts |
| `symbols/` | Function, class and native names recovered from the executable |
| `progress/` | Function list exported from Ghidra and the list of finished functions |
| `scripts/` | Decompiled UnrealScript, generated locally and ignored by git |
| `game/` | Link to your extracted game files, ignored by git |

Analysis is done in Ghidra. The Ghidra project is kept outside the repository.
