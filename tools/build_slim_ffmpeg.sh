#!/usr/bin/env bash
# builds a small ffmpeg for the port's movies, so the package carries 5 DLLs instead of MSYS2's ffmpeg and its eighty-odd
# dependencies. the port only decodes the PC game's movies: MPEG-1 video with MP2 audio in .mpg files, and MS-MPEG4 video in
# .avi files (a few close relatives are included in case another movie uses one). nothing else is built: no encoders, no
# network, no outside libraries.
#
# run it in MSYS2 UCRT64 (pacman -S make nasm diffutils tar xz curl or git if missing):
#     tools/build_slim_ffmpeg.sh [version or source folder] [install folder]
# the version defaults to the one MSYS2's ffmpeg has (9.1 when this was written); give a folder that already holds the ffmpeg
# source to skip the download. the install folder defaults to ~/ffmpeg-slim.
#
# then build the port against it, and package with it:
#     cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH=$HOME/ffmpeg-slim
#     FFMPEG_SLIM=$HOME/ffmpeg-slim tools/package_windows.sh
set -eu

SRC="${1:-9.1}"
PREFIX="${2:-$HOME/ffmpeg-slim}"
WORK="${TMPDIR:-/tmp}/ffmpeg-slim-build"

if [ -d "$SRC" ] && [ -f "$SRC/configure" ]; then
    SRCDIR="$(cd "$SRC" && pwd)"
else
    mkdir -p "$WORK"
    SRCDIR="$WORK/ffmpeg-$SRC"
    if [ ! -f "$SRCDIR/configure" ]; then
        # the release tarball first, then the git tag
        if curl -fL -o "$WORK/ffmpeg-$SRC.tar.xz" "https://ffmpeg.org/releases/ffmpeg-$SRC.tar.xz"; then
            tar -xf "$WORK/ffmpeg-$SRC.tar.xz" -C "$WORK"
        else
            echo "no release tarball for $SRC, trying the git tag n$SRC" >&2
            rm -rf "$SRCDIR"
            git clone --depth 1 --branch "n$SRC" https://git.ffmpeg.org/ffmpeg.git "$SRCDIR"
        fi
    fi
fi

ASM=""
if ! command -v nasm >/dev/null 2>&1; then
    echo "nasm not found (pacman -S mingw-w64-ucrt-x86_64-nasm): building without the assembly, which decodes more slowly" >&2
    ASM="--disable-x86asm"
fi

BUILD="$WORK/build"
rm -rf "$BUILD"
mkdir -p "$BUILD"
cd "$BUILD"
"$SRCDIR/configure" \
    --prefix="$PREFIX" \
    --target-os=mingw32 --arch=x86_64 --enable-pic $ASM \
    --enable-shared --disable-static \
    --disable-everything --disable-autodetect \
    --disable-programs --disable-doc --disable-debug --disable-stripping \
    --disable-avdevice --disable-avfilter --disable-network \
    --enable-avcodec --enable-avformat --enable-avutil --enable-swscale --enable-swresample \
    --enable-protocol=file \
    --enable-demuxer=mpegps,mpegts,avi \
    --enable-parser=mpegvideo,mpegaudio,mpeg4video,ac3 \
    --enable-decoder=mpeg1video,mpeg2video,mp1,mp1float,mp2,mp2float,mp3,mp3float,msmpeg4v1,msmpeg4v2,msmpeg4v3,pcm_s16le,pcm_u8,adpcm_ms,ac3

make -j"$(nproc)"
make install

echo
echo "installed in $PREFIX; the DLLs are in $PREFIX/bin:"
ls "$PREFIX/bin"/*.dll
echo "now build the port with -DCMAKE_PREFIX_PATH=$PREFIX (delete build/CMakeCache.txt first so it finds these libraries)"
