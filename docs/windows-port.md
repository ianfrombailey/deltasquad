# Windows port: where it stands

## 32-bit or 64-bit?

- The original Xbox game is 32-bit.
- The Vita port is 32-bit (ARM).
- The Mac port is 64-bit (Apple Silicon).
- A Windows build of this repository should be **64-bit (x64)**. The code is written not to depend on pointer size
  (see "Code requirements" in the README), and 171 of the 173 shared source files compile cleanly with a normal 64-bit
  x86 compiler (GCC on Linux). The 2 that did not were a missing `#include <climits>` and a build setting the tests get
  from CMake; the first is fixed.

## What is done

Small changes that only affect Windows (the Mac and Vita code paths are untouched):

- `src/Core/Inc/PortCompat.h` (new): Windows replacements for `mkdir` and `O_BINARY`.
- `src/Core/Src/FileManagerPosix.cpp`: free disk space and `mkdir` on Windows.
- `src/Core/Src/Core.cpp`: allocation size on Windows.
- `src/Port/Movie/XmvMovie.cpp`: movies are read whole on Windows (no `mmap`), as on the Vita.
- `src/Port/Common/UnPortAudio.cpp`: sound banks are read with seek + read on Windows (no `pread`).
- `src/Port/Common/UnPortRenderDevice.cpp`: added the missing `#include <climits>` (a real bug on any non-Apple compiler).
- `CMakeLists.txt`: a Windows branch. By default it builds only the engine libraries.

None of the Windows branches have been compiled yet: they were written without a Windows compiler. Expect a few small
errors on the first build.

## Window, input and sound (SDL2): written, not tested

`src/Port/Win` holds the Windows versions of the Mac host files:

- `WinApp.cpp`: event loop, keyboard, mouse and controllers (SDL2). Keys are the same as on the Mac: WASD moves, arrow keys
  look, Space is A, Q is B, E is X, R is Y, F and G are the triggers, Tab and T are black and white, Return is Start,
  Esc is Back, IJKL is the D-pad. Controllers work through SDL's game controller support.
- `WinAudio.cpp`: sound output.
- `D3D11Gfx.cpp` and `D3D11Shaders.h`: the graphics, in Direct3D 11. The shaders are a copy of the Mac's Metal shaders in
  HLSL. The game draws into an image of its own size and the image is scaled into the window with black bars. Errors go
  to the console and to `d3d11.log`. Setting `DELTASQUAD_D3D_DEBUG=1` turns on Direct3D's own checking.
  Materials that use hardware shader programs are not translated yet: the engine draws them with its stand-ins.
- `VulkanGfx.cpp` and `VulkanShaders.h`: the same graphics in Vulkan, which is what the Windows build uses by default (see
  "Vulkan graphics" below). `D3D11Gfx.cpp` stays as the fallback: configure with `-DDELTASQUAD_WIN_GFX=D3D11`.
- `WinHost.h`: how the graphics code hands the window to the app.
- `WinPort.ini`: build `game/System/WinPort.ini` with `python3 tools/make_port_ini.py --port Win`.

It needs SDL2: `pacman -S mingw-w64-ucrt-x86_64-SDL2` in MSYS2 UCRT64.

## Network code (Winsock): written, not tested

`src/IpDrv` now builds on Windows. The net code keeps making the same posix-style calls (`socket`, `bind`, `sendto`,
`recvfrom`, `select`, ...) and they are answered by winsock:

- `Inc/UnSocketWin.h`: the posix-shaped declarations (`sockaddr_in`, `fd_set`, the constants, inline `socket`/`bind`/...).
  It does not include `windows.h` or `winsock2.h`, because those define `BYTE`, `INT`, `DWORD` and more that the engine
  uses for other things. Values are winsock's: `GetLastError()` in script returns the WSAE number, as on the Xbox.
- `Inc/PortSock.h`: the plain-C line between the engine side and `Src/WinSock.cpp`.
- `Src/WinSock.cpp`: the only file that includes `winsock2.h`. It calls the real winsock functions and starts winsock
  (`WSAStartup`). It also finds the machine's own IPv4 address (`GetAdaptersAddresses`), which `GetTitleAddr` needs.
  It has `static_assert`s that the engine's socket structs are byte for byte winsock's.
- `WinCompat/`: one-line headers named like the posix ones (`sys/socket.h`, `arpa/inet.h`, `netinet/in.h`,
  `sys/select.h`, `sys/ioctl.h`) that forward to `UnSocketWin.h`, so the `#include` lines in the net code work unchanged.
  Only IpDrv sees this folder.
- `IpDrv/CMakeLists.txt`: on Windows, `WinSock.cpp` is its own small library (`IpDrvWinSock`, links `ws2_32` and `iphlpapi`).

Small changes in the shared net code (the same behaviour on Mac and Vita):

- `errno` became `SocketErrno()`, `close` became `closesocket` and `ioctl` became `ioctlsocket` in the four net files,
  because on Windows those names mean the C library's file calls or something else. `UnSocket.h` defines all three for
  the posix hosts, so Mac and Vita compile the same calls as before.

Two things differ from the posix hosts, and both match what the game did on the Xbox: a refused UDP send shows up as
`WSAECONNRESET` (the net driver already handles it), and a connect that fails shows up in the "except" set of `select`.

## Game program and ucc: wired up, not tested

`CMakeLists.txt` now builds `src/Launch` (the game, `deltasquad.exe`) and `src/Ucc` (`ucc.exe`) on Windows as well as the
libraries. Nothing new was written for them: the Windows host already supplies `port::RunApp`, and `Launch.cpp` and
`Ucc.cpp` are the same files the Mac uses. `-DDELTASQUAD_WIN_LIBS_ONLY=ON` goes back to building only the libraries.
The unit tests (`src/Tests`) are not built on Windows yet.

## File paths on Windows

The engine's file code (`Core/Src/FileManagerPosix.cpp`) keeps the Xbox's drive letters: `D:` is the game folder, `T:`, `U:`
and `Z:` hold saves and output. Windows has drive letters of its own, so on Windows:

- A path like `E:/games/...` (forward slash after the colon) is a path on your PC. The Xbox's drives are always written
  `D:\...` (backslash), so they cannot be mistaken for it. `deltasquad.exe` also turns the backslashes in `BASEDIR=` into
  forward slashes and adds the trailing one, so `BASEDIR=E:\game\System` works too.
- `T:`, `U:` and `Z:` are in `%APPDATA%\deltasquad\` (your saves are in `%APPDATA%\deltasquad\U`).
- Moving a file over an existing one deletes the old one first, because Windows refuses to rename over it.
- `ucc` lists folders without `d_type`, which Windows lacks.

## What is left

1. **Hardware shader programs: written, not tested.** `src/Port/Win/HardwareShaderHlsl.cpp` turns a material's own
   vs.1.x and ps.1.x text into HLSL (adapted from the Mac's `HardwareShaderMsl.cpp`), and `CreateHwProgram` / `DrawHw`
   in `D3D11Gfx.cpp` compile and draw it. A program the translator refuses, or that fails to compile, is written to
   `d3d11.log` (with the translated source for a compile failure) and that material keeps the engine's stand-in.
   `DELTASQUAD_TEX_LOG=1` prints one line per shader saying whether it was translated.
2. **First run.** Nothing has been run yet on Windows; expect graphics bugs in the first rounds. The file-path handling is
   described above.
3. **`src/TextRows`** (Ghidra text compiled as C, never linked) is skipped on Windows.

## Running it on Windows

The game is the original Xbox release. You need your own copy of the disc image.

1. Unpack the image into a folder named `game` in the repository root, with
   [xdvdfs](https://github.com/antangelo/xdvdfs): `xdvdfs unpack "<path to iso>" game`.
2. Install Python in MSYS2 UCRT64: `pacman -S mingw-w64-ucrt-x86_64-python`.
3. Make the port's ini: `python3 tools/make_port_ini.py --port Win`.
4. Build everything (see below).
5. Run it. `BASEDIR` has to be a Windows-style path with forward slashes and a trailing slash, because `deltasquad.exe`
   is a native Windows program and does not understand MSYS2's `/e/...` paths:

   ```
   ./build/src/Launch/deltasquad.exe BASEDIR=$(cygpath -m "$PWD")/game/System/
   ```

Run it from the MSYS2 UCRT64 window so it finds `SDL2.dll`. To start it from Explorer, copy `SDL2.dll` (from
`/ucrt64/bin`) next to `deltasquad.exe`.

Building with the game and ucc (note the option, because the earlier setup remembered "libraries only"):

```
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DDELTASQUAD_WIN_LIBS_ONLY=OFF
cmake --build build -- -k 0 2>&1 | grep -E "error|FAILED|undefined" > errors.log
```

## How to try the library build on your PC

1. Install MSYS2 from https://www.msys2.org and open **"MSYS2 UCRT64"** from the Start menu.
2. Install the tools:

   ```
   pacman -S --needed mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-cmake mingw-w64-ucrt-x86_64-ninja
   ```

3. Go to the repository. If it is in `C:\Games\deltasquad-portmain`:

   ```
   cd /c/Games/deltasquad-portmain
   ```

4. Build:

   ```
   cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
   cmake --build build 2>&1 | tee build.log
   ```

5. Send `build.log` (or paste the errors) to Claude Code or Claude. Fixing the first round of errors takes a few turns.

## Paths on Windows

The engine joins paths with `FString::operator*=`, which turns every `/` into `\`. So `E:/games/x/System/` becomes
`E:\games\x\System\` partway through a lookup. `ToHostPath` in `FileManagerPosix.cpp` therefore treats any drive letter
other than the Xbox's own (D, T, U, Z) as a path on this machine, whichever slash follows it, and treats D:, T:, U: or Z:
as this machine's too when the path is inside the base directory. Other D:\... paths stay the Xbox's drives.

## Anti-aliasing and upscaling

The video options (and the PC options menu's video tab) have two rows, ANTI-ALIASING (OFF, FXAA, SMAA, TAA) and UPSCALING (OFF,
FSR 1.0). They are stored as `AA` and `Upscaler` in the video ini, with `FSRSharpness` (RCAS, in stops: 0 sharpest, 2 softest, 3 or
more none; default 0.2) read from the ini only. The passes are in `src/Port/Win/D3D11PostShaders.h`, driven from `D3D11Gfx.cpp`.

- The anti-aliasing runs on the game's image (the game resolution), not on the window. `GPortSceneDone` (called in
  `FPlayerSceneNode::Render` once the world and frame effects are composited) runs it before the hud, helmet and menus are drawn,
  so their text stays sharp. Without that call (menus, split screen) it runs when the frame is shown.
- **FXAA**: one pass, FXAA 3.11's edge direction and end search.
- **SMAA**: three passes (edges, blend weights, blend), the SMAA 1x design with its own area and search: the lookup textures
  were not available, so the segment area is worked out in the shader and the edge search walks the pixels (up to 32 each way).
  Slanted edges near horizontal and vertical are handled; a 45 degree staircase is not (no diagonal patterns).
- **TAA**: eight Halton jitter positions are added to the clip position of every perspective draw into an image of the game's
  size (`Draw`, and `jitter` in the hardware shader vertex stage). The resolve takes the scene's depth (copied at the first depth
  clear after the world, before the hud's clear) and the two frames' world to clip matrices (`GPortSceneBegin`, from the player's
  scene node), reprojects the history with a Catmull-Rom tap, clips it to the neighbourhood's variance box and blends it with a
  brightness weight. Where a pixel has a motion vector (see below) the history comes from there, so moving actors and
  skinned meshes keep their detail; the depth reprojection is used for the pixels that have none (sky, blended draws). Split
  screen turns TAA off.
- **FSR 1.0** (EASU, then RCAS in the last pass): the resolution setting is the render resolution, so on a 4K window a
  2560 x 1440 or 1920 x 1080 resolution is what FSR's quality and performance modes are. It combines with any of the above.
- Mac and Vita do not have these calls (`SetPostAntiAliasing`, `SetSplitScreen`, `SetSceneCamera`, `SceneDone` in `PortGfx.h`
  are windows only, behind `_WIN32` in the client).
- **Anisotropic filtering** (the ANISOTROPIC FILTERING row; `Anisotropy` in the video ini: OFF, 2X, 4X, 8X or 16X, 16X when the ini has none).
  Keeps textures seen at a slant sharp. It applies at once, on both backends (`SetAnisotropy`).
- **SSAA** (the SUPERSAMPLING row; `SSAA` in the video ini: OFF, 1.5X, 2X, 3X, per direction, so 2X is four times the pixels).
  The game's image, its depth and every target of its size are made that many times larger (`PhysicalSize` in `D3D11Gfx.cpp`);
  viewports, the half pixel shift and the TAA jitter follow in texels, while the engine keeps working in the game's resolution.
  The anti-aliasing above runs on the large picture, and `DownPS` (a tent filter) brings it back to the game's size before FSR or
  the final blit. A change takes effect after the next frame. The factor is cut down when the image would pass 16384 texels, and
  the cost is memory and fill rate with the square of the factor (3X at 1920 x 1080 is a 5760 x 3240 image with its depth).
  Anything that samples a target by texel offsets sees the larger texture, which is not checked for every effect.

## Motion vectors

Both backends can write a velocity buffer (R16G16 float, the game's physical size, so it follows SSAA) beside the world's colour.
Temporal AA turns it on; `SetMotionVectors(true)` (`PortGfx.h`) keeps it on without TAA, for FSR 2 or anything else that reads it.

- Convention: previous position minus current position, in UV units of the image (multiply by the size for pixels), y down,
  taken without the TAA jitter and without the half pixel shift. A pixel that wrote nothing reads zero. The jitter of the frame
  is `GJitterX/Y` (pixels, the shift already added to the clip positions), which an FSR 2 style upscaler wants beside the vectors.
- Only opaque draws that write depth with a perspective projection write vectors (the world, actors, the first person weapon);
  blended draws (particles, glass), the hud and the sky write none. The buffer is cleared with the colour and depth.
- Camera motion: `SetTransform` in `UnPortRenderDevice.cpp` keeps the transforms of the frame before, per matrix type and in the
  order they are set, so the camera's (and the weapon's own projection's) motion comes out of the same matrices the draws use.
- Moving actors: `RenderActorToScene` tells the device which actor it is drawing (`GPortMotionObject`); the device remembers each
  actor's local to world transforms of the last frame, matched by the order of the distinct transforms set while the actor is
  drawn (so rigid bone parts and several sections work). A change of level of detail or of draw order costs one frame of
  wrong vectors for that actor.
- Skinned meshes: the skinned vertex stream is keyed by its instance (`FVertexStream::GetMotionKey`), its positions are kept
  and fed to the shader as `AttribPrevPosition`, so the vertex stage runs once on this frame's and once on last frame's
  positions and transforms. Vertex animation that is not skinning (waving cloth in a vertex program) gets camera and object
  motion only. Hardware shader programs do the same with their constants run twice (`cp`, and `PrevPositions` for skinned input).
- The scene and hardware shaders have a second variant compiled with `VELOCITY` (`HardwareShaderHlsl.cpp` takes the flag). The
  vertex stage hands the pixel stage both clip positions and the pixel stage divides them, which is exact under perspective.
  If a variant does not compile, the game goes on without vectors (the log says so). Vulkan needs `independentBlend` for this
  (the first attachment blends, the second does not), and without it there are no vectors.
- The image is R16G16B16A16 float: rg the vector, b the **reactive mask**, a one where an opaque draw wrote a vector. Blended
  draws (not Invisible) with a perspective write b, the colour's alpha, by a max blend (so the strongest cover on a pixel stays).
  An upscaler's reactive or transparency input comes from it.
- **Finished vectors** (`VelFixPS`, once a frame in `SceneDone`, `FinishVelocity` in the backends): where a is zero (sky, hud,
  behind blended effects) the vector is the camera's own motion, from the depth copy and the two cameras. TAA and the debug view
  read this image (`GVelocityFinal`; `GVelocity` is the raw one). It needs the depth copy, which is now also taken when only
  vectors are on, and the camera (`SetSceneCamera`), which is now kept without TAA too.
- **Debug view**: `DELTASQUAD_VELOCITY_VIEW=1` shows the finished vectors in place of the world (black: no motion; hue: direction;
  brightness: length, 16 pixels or more is full; white mixed in: reactive). Static camera: only actors should light up. Turning:
  everything lights up the same way, except the first person weapon, which should stay dark while you turn.
- **History reset**: `ResetTemporalHistory()` (`PortGfx.h`) drops the anti-aliasing history and the previous camera. The device
  calls it from `Flush` (a new level) and when the camera jumps more than 400 units or turns past a quarter turn between two
  frames (`TrackTransform`); that frame's camera vectors are then zero. `GHistoryReset` is true from then until the frame is
  shown, for an upscaler's reset flag. A matched part that moved more than 2048 units in a frame is treated as having no history.
- Not covered: split screen (off) and render targets other than the game's image. Particles get the reactive mask but no vectors
  of their own.

## Vulkan graphics

`DELTASQUAD_WIN_GFX` (a CMake cache option) picks the Windows graphics backend: `VULKAN` (default) or `D3D11`. Both implement
`port::gfx` in `PortGfx.h` and nothing else in the port knows which is built. **The Vulkan backend has not been compiled or run on
Windows yet**: it was written without a Windows compiler, a Vulkan driver or the shader compiler, and only its syntax was checked
against the Vulkan, SDL and shaderc headers. Expect a first round of fixes, most likely in the shaders (below).

Packages (MSYS2 UCRT64): `pacman -S mingw-w64-ucrt-x86_64-vulkan-headers mingw-w64-ucrt-x86_64-vulkan-loader mingw-w64-ucrt-x86_64-shaderc`.
`vulkan-1.dll` comes with the graphics driver and is not packaged; `tools/package_windows.sh` does copy shaderc's DLL, which the exe links.

What it is:

- Vulkan 1.3 only: dynamic rendering, synchronization2, host query reset and BC texture support are required. A GPU or driver without
  them is skipped, and `vulkan.log` says why (it also lists the GPUs it saw). `DELTASQUAD_VK_DEVICE=n` picks the nth one.
- The structure follows `D3D11Gfx.cpp`: the game draws into an image of its own size (16 bit float with HDR, larger with SSAA), the
  FXAA/SMAA/TAA/FSR passes run on it, and a last pass scales it into the window with black bars, with the same HDR and gamma handling.
  It is the same list of `port::gfx` calls, so SSAA, split screen and the early anti-aliasing resolve (`SceneDone`) work as before.
- Shaders are the same HLSL as the Direct3D backend's, compiled to SPIR-V by shaderc when the game starts: the scene shader is
  `VulkanShaders.h` (generated from the D3D11 scene shader: bindings added and matrices written as rows), the blit and post passes are
  `D3D11Shaders.h` and `D3D11PostShaders.h` patched at run time (`BlitSource`, `PostSource`), and the material programs go through
  `TranslateHardwareShaderHlsl(..., Vulkan = true)`. The vertex stage still fetches its vertices from buffers by vertex number, so there
  is no vertex input state. A shader that does not compile is written to `vulkan.log` with shaderc's message.
- Direct3D's picture is kept with a viewport of negative height: clip y up, window y down, the same winding and the same pixel
  centres, so the matrices and the half pixel shift are unchanged. Compare, stencil and blend numbers (Direct3D's) are mapped in the
  tables at the top of the pipeline code.
- Each frame in flight (two) has a host visible ring for vertices, indices, uniforms and texture uploads; draws take one descriptor
  set each. Memory comes from 64 MB blocks, so the number of allocations stays far under a driver's limit. Pipelines are made on first
  use and kept in `vulkan_pipelines.cache` (written every 30 seconds while new ones appear), so the first run stutters and later ones do less.
- The window is made with `SDL_WINDOW_VULKAN`. The swap chain follows the window, HDR (scRGB, `R16G16B16A16_SFLOAT`) and VSync;
  windows' own HDR state for the display is still read through DXGI.

Switches and logs:

- `vulkan.log` next to the exe, and the console: GPU list, swap chain, shader and pipeline failures, the Vulkan calls that fail.
- `DELTASQUAD_VK_VALIDATION=1` turns on the Khronos validation layer (install the Vulkan SDK) and writes its messages to `vulkan.log`.
  Run the first test with this on: it names the exact call when a layout, a descriptor or a pipeline state is wrong.

Known gaps, and where to look first when something is wrong:

1. **The HLSL to SPIR-V step is the largest risk.** shaderc's HLSL front end handles less of HLSL than Microsoft's compiler.
   `VulkanShaders.h` was written to stay inside what it handles (explicit float4 rows instead of `row_major` matrices, interpolants packed under
   the 16 location limit), but it has not been compiled. If a shader fails, the log has the line; the usual fixes are small.
2. Point lists: the scene shader does not write a point size, so a `Prim::Points` draw has an undefined size (not checked whether the game draws any).
3. An occlusion query that spans two rendering instances (a texture is uploaded between its begin and end) only counts what the
   first instance drew. A query that covers a few draws with no upload in between is exact.
4. `DrawHwStreams` is not supported (`SupportsHwStreams()` is false), as on Direct3D.
5. There is no recovery from a lost device: the failing call is logged and drawing stops working.
6. HDR output and the display-state polling need Windows; they were not exercised.
