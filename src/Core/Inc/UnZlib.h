#pragma once

#include "CoreTypes.h"

// zlib 1.1.3 entry points the game uses. all return zlib status codes (0 ok).
INT ZlibCompress2(BYTE* Dest, DWORD* DestLen, const BYTE* Source, DWORD SourceLen, INT Level);
INT ZlibCompress(BYTE* Dest, DWORD* DestLen, const BYTE* Source, DWORD SourceLen);
INT ZlibUncompress(BYTE* Dest, DWORD* DestLen, const BYTE* Source, DWORD SourceLen);
