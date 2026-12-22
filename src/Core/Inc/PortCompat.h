// port: the few places where Windows (MinGW-w64) differs from the POSIX hosts. Plain C headers only: windows.h must not
// be included anywhere that includes Core.h, because it defines BYTE, INT, DWORD and others that the engine defines itself.
#pragma once

#include <fcntl.h>
#ifdef _WIN32
#include <direct.h>
#include <io.h>
#include <sys/types.h>
// windows mkdir takes no mode
#define mkdir(Path, Mode) _mkdir(Path)
#endif
// files are opened as bytes, not text, on windows
#ifndef O_BINARY
#define O_BINARY 0
#endif
