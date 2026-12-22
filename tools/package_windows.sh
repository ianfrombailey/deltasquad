#!/usr/bin/env bash
# makes a folder you can zip and send: deltasquad.exe, the DLLs it needs, and the port's own files, so the exe starts from
# Explorer without MSYS2. the game's data is not included: whoever gets the folder puts their own game folder contents
# into dist/deltasquad/game (the PC version's GameData contents).
#
# run it in MSYS2 UCRT64 from the repository root, after building:
#     tools/package_windows.sh [output folder]          (default: dist/deltasquad)
set -eu

OUT="${1:-dist/deltasquad}"
EXE=build/src/Launch/deltasquad.exe

if [ ! -f "$EXE" ]; then
    echo "$EXE not found: build first (cmake --build build)" >&2
    exit 1
fi
if [ ! -f game/System/WinPort.ini ]; then
    echo "game/System/WinPort.ini not found: run python3 tools/make_port_ini.py --port Win" >&2
    exit 1
fi

rm -rf "$OUT"
mkdir -p "$OUT/game/System"
cp "$EXE" "$OUT/"

# a slim ffmpeg (tools/build_slim_ffmpeg.sh) is used when FFMPEG_SLIM names its folder: its five DLLs come first on the path,
# so the exe is matched to them and not to MSYS2's ffmpeg with its eighty-odd dependencies. build with the same folder
# (cmake -DCMAKE_PREFIX_PATH=$FFMPEG_SLIM) so the exe was linked against it.
SLIM_PATTERN=''
if [ -n "${FFMPEG_SLIM:-}" ]; then
    [ -d "$FFMPEG_SLIM/bin" ] || { echo "FFMPEG_SLIM=$FFMPEG_SLIM has no bin folder" >&2; exit 1; }
    SLIM_BIN="$(cd "$FFMPEG_SLIM/bin" && pwd)"
    PATH="$SLIM_BIN:$PATH"
    # ldd prints unix style paths, as pwd does
    SLIM_PATTERN="|$SLIM_BIN/"
fi

# every MSYS2 DLL the exe loads, directly or through another DLL. windows' own DLLs are left out.
copy_deps() {
    ldd "$1" | awk '/=>/ { print $3 }' | grep -i -E "/ucrt64/${SLIM_PATTERN}" | sort -u | while read -r Dll; do
        cp "$Dll" "$OUT/"
    done
}
copy_deps "$EXE"

# the launcher window. it is static apart from Windows' own GDI+, so it has no MSYS2 DLLs to carry.
LAUNCHER=build/src/Launcher/deltasquad_launcher.exe
if [ -f "$LAUNCHER" ]; then
    cp "$LAUNCHER" "$OUT/"
    # your own artwork: src/Launcher/art/background.png and logo.png
    if [ -d src/Launcher/art ]; then
        mkdir -p "$OUT/launcher"
        cp src/Launcher/art/* "$OUT/launcher/"
    fi
else
    echo "no launcher built ($LAUNCHER): the package starts with deltasquad.exe only" >&2
fi

# the graphics: the build links both Direct3D 11 and Vulkan (the video options pick one), so it links shaderc and MSYS2's Vulkan loader, and copy_deps above picks both up from /ucrt64. the loader
# there is a copy of the Khronos loader that finds the graphics driver the same way the system's does, so it has to go with the exe.
if true; then
    ls "$OUT"/*vulkan*.dll >/dev/null 2>&1 || echo "the Vulkan loader DLL is not in the package: the game will not start on a PC without the Vulkan SDK" >&2
    ls "$OUT"/*shaderc*.dll >/dev/null 2>&1 || echo "the shaderc DLL is not in the package: the game will not start" >&2
fi

# DLLs the exe loads by name at run time, which ldd cannot see. SDL2 on MSYS2 is sdl2-compat, which loads SDL3.dll.
for Name in SDL3.dll; do
    Found="$(dirname "$(command -v gcc)")/$Name"
    if [ -f "$Found" ]; then
        cp "$Found" "$OUT/"
        copy_deps "$Found"
    fi
done

# FSR 3.1 and FSR 4: AMD's signed DLLs, loaded by name at run time by the Vulkan backend, so they have to sit next to the exe.
# they live in the source tree beside AMD's headers; without them the game runs and just does not offer FSR.
FFX_BIN=src/Port/Win/ffx/api/include/bin
FFX_FOUND=0
for Name in amd_fidelityfx_loader_vk.dll amd_fidelityfx_upscaler_vk.dll; do
    if [ -f "$FFX_BIN/$Name" ]; then
        cp "$FFX_BIN/$Name" "$OUT/"
        FFX_FOUND=$((FFX_FOUND + 1))
    else
        echo "$FFX_BIN/$Name not found: the package will not offer FSR 3.1 or FSR 4" >&2
    fi
done
# AMD's licence asks for its notice to travel with the DLLs
if [ "$FFX_FOUND" -gt 0 ]; then
    mkdir -p "$OUT/licenses"
    if ls "$FFX_BIN"/LICENSE* >/dev/null 2>&1; then
        cp "$FFX_BIN"/LICENSE* "$OUT/licenses/"
    else
        echo "no LICENSE file in $FFX_BIN: add AMD's licence text there, it has to be shipped with the DLLs" >&2
    fi
fi

# the port's own files: its ini, and the scripts the port compiles itself
cp game/System/WinPort.ini "$OUT/game/System/"
if [ -d game/PortSystem ]; then
    cp -r game/PortSystem "$OUT/game/"
fi

# the headphones option's head related transfer functions: OpenAL Soft's default set (MinPHR03), found next to the
# compiler's own files when MSYS2's openal package is installed (pacman -S mingw-w64-ucrt-x86_64-openal). without it the
# option is left out of the sound menu. check the set's licence before you hand the package out.
HRTF_DIR="$(dirname "$(command -v gcc)")/../share/openal/hrtf"
HRTF_FILE=""
for Candidate in "$HRTF_DIR"/*[Dd]efault*.mhr "$HRTF_DIR"/*.mhr; do
    if [ -f "$Candidate" ]; then
        HRTF_FILE="$Candidate"
        break
    fi
done
mkdir -p "$OUT/game/PortSystem"
if [ -n "$HRTF_FILE" ]; then
    cp "$HRTF_FILE" "$OUT/game/PortSystem/HRTF.mhr"
    echo "headphones: using $HRTF_FILE"
else
    echo "headphones: no .mhr found in $HRTF_DIR, so the package has no headphones option (pacman -S mingw-w64-ucrt-x86_64-openal)" >&2
fi

# the wide helmet meshes (Helmet16by9 and Helmet21by9) are in their own package, HudMeshesFix, which the port picks before the
# game's HUDMeshes. the file is taken from wherever it sits under game/ (StaticMeshes\\HudMeshesFix.usx; a .utx spelling is found too)
# and goes into the same folder in the package. the game's own HUDMeshes.usx is not packaged.
HUD_MESHES="$(find game -type f \( -iname 'HudMeshesFix.usx' -o -iname 'HudMeshesFix.utx' \) 2>/dev/null | head -1)"
if [ -n "$HUD_MESHES" ]; then
    mkdir -p "$OUT/$(dirname "$HUD_MESHES")"
    cp "$HUD_MESHES" "$OUT/$HUD_MESHES"
    echo "wide helmets: packaged $HUD_MESHES"
else
    echo "wide helmets: no HudMeshesFix.usx under game/, so the package has no 16:9 or 21:9 helmet (the stock helmet is used)" >&2
fi

cat > "$OUT/README.txt" <<'TXT'
Republic Commando port for Windows
==================================

This is the game's engine only. You need your own copy of the PC version of Star Wars Republic Commando.

1. Open your installed game folder (the one that holds System, Maps, Sounds, Music, Movies, Textures and so on).
2. Copy ALL of its contents into the "game" folder next to deltasquad.exe. Say yes if Windows asks to merge the
   System folder. The port's own files (System\WinPort.ini and PortSystem) are not in the PC game, so nothing of
   yours gets overwritten.
3. Double-click deltasquad_launcher.exe and press Play (or double-click deltasquad.exe to start the game directly).
   A console window opens beside the game; it shows the log.

If it closes right away, run it from a command prompt (cmd) in this folder and read the last lines it prints.
Needs Windows 10 or later and a graphics card whose driver supports Vulkan 1.3 or Direct3D 11 (Video options, render device; Vulkan is the default) (any AMD, NVIDIA or Intel card of the last
several years with an up to date driver). Vulkan error messages and the GPU list are written to vulkan.log next to the exe.

Wide helmets: game\StaticMeshes\HudMeshesFix.usx in this folder holds the 16:9 and 21:9 helmet meshes the port picks by screen
shape. It is a separate file, so copying your game folder in (step 2) does not touch it. Without it the stock helmet is used on
every screen.

Headphones: with game\PortSystem\HRTF.mhr present, the sound options have a HEADPHONES speaker mode that places sounds with
head related transfer functions (the OpenAL Soft HRTF data set). Without the file the option is not shown.
TXT

echo "packaged in $OUT:"
ls "$OUT" | head -60
echo
echo "DLLs still missing (should print nothing):"
ldd "$OUT/deltasquad.exe" | grep -i "not found" || true
[ -f "$OUT/SDL3.dll" ] || echo "SDL3.dll is not in the package: the game will not start"
echo
if command -v zip >/dev/null 2>&1; then
    (cd "$(dirname "$OUT")" && zip -qr "$(basename "$OUT").zip" "$(basename "$OUT")")
    echo "zipped: $(dirname "$OUT")/$(basename "$OUT").zip"
else
    echo "no zip command: right-click the folder in Explorer, Send to, Compressed (zipped) folder"
fi
