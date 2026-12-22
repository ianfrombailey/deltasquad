#pragma once

#include "Core.h"

#include <vector>

// where one character sits on a font texture
struct FFontCharacter
{
    INT  StartU;
    INT  StartV;
    INT  USize;
    INT  VSize;
    BYTE TextureIndex;

    // 0x000b28b1
    friend FArchive& operator<<(FArchive& Ar, FFontCharacter& Ch)
    {
        return Ar << Ch.StartU << Ch.StartV << Ch.USize << Ch.VSize << Ch.TextureIndex;
    }
};

class UFont;
class UTexture;

// port: how many times bigger than the game's own page a mod's HD page for this font texture is, 1 for every other texture.
// a font character's rectangle stays in the game's own texels (it is also the character's size on screen), so the texels the
// glyph is drawn from are the rectangle times this. see UnFont.cpp.
FLOAT PortFontTextureScale(UFont* Font, UTexture* Tex);

// port: texture format ids of the engine's own numbering for the block formats DXT1 (3), DXT3 (7) and DXT5 (8) lack
enum { PORT_TEXF_BC7 = 0x20, PORT_TEXF_BC6H = 0x21 };

// port: a block compressed DDS read without decoding: each mip's blocks as they sit in the file (rows of 4x4 blocks, no padding)
struct FPortDdsBlocks
{
    INT Width = 0;
    INT Height = 0;
    BYTE Format = 0;                      // the engine's texture format id: 3, 7, 8, PORT_TEXF_BC7 or PORT_TEXF_BC6H
    std::vector<std::vector<BYTE>> Mips;  // the mips in the file, the biggest first
    bool bFullChain = false;              // down to 1x1
};
// 1: read. 0: not a block compressed DDS (a TGA, or an uncompressed DDS: use PortDecodeImageFile). -1: a DDS that cannot be used; Why says why.
// reads DXT1, DXT3, DXT5 (also as DX10 BC1, BC2, BC3), BC7 and unsigned BC6H. BC6H and BC7 cannot be remade from pixels without an encoder,
// so their mips must be in the file.
INT PortReadDdsBlocks(const TCHAR* Path, FPortDdsBlocks& Out, FString& Why);
// replaces the texture's mips with these blocks and sets its format
void PortSetTextureBlockMips(UTexture* Tex, const FPortDdsBlocks& Blocks);

// port: the image decoder and mip builder the HD fonts use (UnFont.cpp), shared with the loose textures of mods (UnTexturePostLoad.cpp).
// the file is a TGA or a DDS; Bgra comes out as rows from the top.
bool PortDecodeImageFile(const TCHAR* Path, std::vector<BYTE>& Bgra, INT& Width, INT& Height, bool& bAlpha);
// replaces the texture's mips with a full chain made from this image (format 5, rgba)
void PortBuildTextureMips(UTexture* Tex, const std::vector<BYTE>& Bgra, INT Width, INT Height);

// port: loose texture files of mods (UnTexturePostLoad.cpp). a texture whose pixels came from a loose file is drawn from them at their
// own size while USize and VSize stay the game's, because everything that lays the texture out goes by those.
extern INT GPortLooseTextureCount;
bool PortLooseTextureSize(const UTexture* Tex, INT& Width, INT& Height);
void PortLooseTextureForget(const UTexture* Tex);
void PortApplyLooseTexture(UTexture* Tex);
class UStaticMesh;
void PortApplyLooseStaticMesh(UStaticMesh* Mesh);
class USkeletalMesh;
void PortApplyLooseSkeletalMesh(USkeletalMesh* Mesh);
