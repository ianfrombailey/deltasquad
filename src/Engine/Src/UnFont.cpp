#include "EngineClasses.h"

#include <cstring>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace
{
    // fonts before version 122 keep their characters in pages, one texture each
    struct FFontPageCharacter
    {
        INT StartU;
        INT StartV;
        INT USize;
        INT VSize;

        // 0x000b17ef, the same code as FGuid's
        friend FArchive& operator<<(FArchive& Ar, FFontPageCharacter& Ch)
        {
            return Ar << Ch.StartU << Ch.StartV << Ch.USize << Ch.VSize;
        }
    };

    struct FFontPage
    {
        UTexture*                  Texture;
        TArray<FFontPageCharacter> Characters;

        // 0x000b2d88
        friend FArchive& operator<<(FArchive& Ar, FFontPage& Page)
        {
            return Ar << Page.Texture << Page.Characters;
        }
    };
}

// 0x000b2ea7
void UFont::Serialize(FArchive& Ar)
{
    Super::Serialize(Ar);

    // font textures are read right away
    const UBOOL SavedLazyLoad = GLazyLoad;
    GLazyLoad = 0;
    if (Ar.Ver() < 122)
    {
        TArray<FFontPage> Pages;
        INT CharactersPerPage;
        Ar << Pages;
        Ar << CharactersPerPage;
        for (INT i = 0; i < Pages.Num(); i++)
        {
            Textures.AddItem(Pages[i].Texture);
            for (INT j = 0; j < Pages[i].Characters.Num(); j++)
            {
                FFontCharacter& Ch = Characters[Characters.AddZeroed()];
                Ch.TextureIndex = static_cast<BYTE>(i);
                Ch.StartU = Pages[i].Characters[j].StartU;
                Ch.StartV = Pages[i].Characters[j].StartV;
                Ch.USize = Pages[i].Characters[j].USize;
                Ch.VSize = Pages[i].Characters[j].VSize;
            }
        }
    }
    else
    {
        Ar << Characters << Textures;
    }
    if (Ar.Ver() >= 119)
        Ar << Kerning;

    if (Ar.IsLoading() && !GLazyLoad)
    {
        for (INT i = 0; i < Textures.Num(); i++)
        {
            if (Textures[i])
            {
                for (INT j = 0; j < Textures[i]->Mips.Num(); j++)
                    Textures[i]->Mips[j].DataArray.Load();
            }
        }
    }
    GLazyLoad = SavedLazyLoad;

    if (Ar.Ver() < 69)
        IsRemapped = 0;
    else
        Ar << CharRemap << IsRemapped;
}

// ---------------------------------------------------------------------------------------------- port: HD font pages
// a mod holds Fonts\<FontName>_<page>.tga or .dds (page 0 may be just <FontName>.tga or .dds): the page drawn at a whole number times the
// size of the game's own, laid out the same way. the first mod in -MODS= to hold a page wins. the page texture is replaced
// by the new image (rgba, with its own mips), and the text draws from it at that many times the glyph rectangle.

namespace
{
    std::unordered_map<const UTexture*, FLOAT> GPageScale;
    std::unordered_set<const UFont*> GFontsChecked;

    // a truecolor tga, 24 or 32 bits, plain or run length coded, into BGRA rows from the top
    bool DecodeTga(const TArray<BYTE>& File, std::vector<BYTE>& Bgra, INT& Width, INT& Height, bool& bAlpha)
    {
        if (File.Num() < 18)
            return false;
        const BYTE* P = File.GetData();
        const INT IdLength = P[0], MapType = P[1], Type = P[2], Bits = P[16];
        Width = P[12] | (P[13] << 8);
        Height = P[14] | (P[15] << 8);
        const BYTE Descriptor = P[17];
        if (MapType != 0 || (Type != 2 && Type != 10) || (Bits != 24 && Bits != 32) || Width <= 0 || Height <= 0)
            return false;
        bAlpha = Bits == 32;
        const INT Bytes = Bits / 8;
        const BYTE* Src = P + 18 + IdLength;
        const BYTE* End = P + File.Num();
        const size_t Total = static_cast<size_t>(Width) * Height;
        std::vector<BYTE> Raw(Total * 4);
        size_t Out = 0;
        const auto Put = [&](const BYTE* Pixel) {
            Raw[Out * 4 + 0] = Pixel[0];
            Raw[Out * 4 + 1] = Pixel[1];
            Raw[Out * 4 + 2] = Pixel[2];
            Raw[Out * 4 + 3] = Bytes == 4 ? Pixel[3] : 255;
            Out++;
        };
        if (Type == 2)
        {
            if (static_cast<size_t>(End - Src) < Total * Bytes)
                return false;
            for (; Out < Total; Src += Bytes)
                Put(Src);
        }
        else
        {
            while (Out < Total)
            {
                if (Src >= End)
                    return false;
                const BYTE Head = *Src++;
                size_t Count = (Head & 0x7f) + 1;
                if (Count > Total - Out)
                    Count = Total - Out;
                if (Head & 0x80)
                {
                    if (End - Src < Bytes)
                        return false;
                    for (size_t i = 0; i < Count; i++)
                        Put(Src);
                    Src += Bytes;
                }
                else
                {
                    if (static_cast<size_t>(End - Src) < Count * Bytes)
                        return false;
                    for (size_t i = 0; i < Count; i++, Src += Bytes)
                        Put(Src);
                }
            }
        }
        // the first row in the file is the bottom one unless the descriptor's top-left bit is set
        Bgra.resize(Raw.size());
        const size_t Row = static_cast<size_t>(Width) * 4;
        for (INT y = 0; y < Height; y++)
        {
            const INT From = (Descriptor & 0x20) ? y : Height - 1 - y;
            memcpy(&Bgra[static_cast<size_t>(y) * Row], &Raw[static_cast<size_t>(From) * Row], Row);
        }
        return true;
    }

    // a DDS into BGRA rows from the top: DXT1, DXT3 and DXT5 (also as DX10 BC1, BC2 and BC3), or uncompressed with any
    // channel masks up to 32 bits. only the biggest image is read; the mips are made again.
    bool DecodeDds(const TArray<BYTE>& File, std::vector<BYTE>& Bgra, INT& Width, INT& Height, bool& bAlpha)
    {
        if (File.Num() < 128)
            return false;
        const BYTE* P = File.GetData();
        const auto Dword = [&](size_t O) {
            return static_cast<DWORD>(P[O]) | (static_cast<DWORD>(P[O + 1]) << 8) | (static_cast<DWORD>(P[O + 2]) << 16) |
                (static_cast<DWORD>(P[O + 3]) << 24);
        };
        if (Dword(0) != 0x20534444 || Dword(4) != 124 || Dword(76) != 32)
            return false;
        Height = static_cast<INT>(Dword(12));
        Width = static_cast<INT>(Dword(16));
        if (Width <= 0 || Height <= 0 || Width > 16384 || Height > 16384)
            return false;
        const DWORD Flags = Dword(80), FourCC = Dword(84);
        DWORD Bits = Dword(88), RMask = Dword(92), GMask = Dword(96), BMask = Dword(100), AMask = Dword(104);
        bool bHasAlphaMask = (Flags & 1) != 0;
        size_t Offset = 128;
        INT Block = 0;   // 1 BC1, 2 BC2, 3 BC3, 0 uncompressed
        if (Flags & 4)
        {
            if (FourCC == 0x31545844)
                Block = 1;
            else if (FourCC == 0x33545844)
                Block = 2;
            else if (FourCC == 0x35545844)
                Block = 3;
            else if (FourCC == 0x30315844)
            {
                // the DX10 header: formats 71 72 BC1, 74 75 BC2, 77 78 BC3, 28 29 rgba, 87 91 bgra
                if (File.Num() < 148)
                    return false;
                const DWORD Format = Dword(128);
                Offset = 148;
                if (Format == 71 || Format == 72)
                    Block = 1;
                else if (Format == 74 || Format == 75)
                    Block = 2;
                else if (Format == 77 || Format == 78)
                    Block = 3;
                else if (Format == 28 || Format == 29)
                {
                    Bits = 32; RMask = 0xff; GMask = 0xff00; BMask = 0xff0000; AMask = 0xff000000; bHasAlphaMask = true;
                }
                else if (Format == 87 || Format == 91)
                {
                    Bits = 32; RMask = 0xff0000; GMask = 0xff00; BMask = 0xff; AMask = 0xff000000; bHasAlphaMask = true;
                }
                else
                    return false;
            }
            else
                return false;
        }
        else if (!(Flags & 0x40))
            return false;

        const size_t Total = static_cast<size_t>(Width) * Height;
        Bgra.assign(Total * 4, 0);
        if (Block)
        {
            const size_t BlocksX = (Width + 3) / 4, BlocksY = (Height + 3) / 4, BlockBytes = Block == 1 ? 8 : 16;
            if (static_cast<size_t>(File.Num()) < Offset + BlocksX * BlocksY * BlockBytes)
                return false;
            bool bClear = Block != 1;
            for (size_t by = 0; by < BlocksY; by++)
            {
                for (size_t bx = 0; bx < BlocksX; bx++)
                {
                    const BYTE* B = P + Offset + (by * BlocksX + bx) * BlockBytes;
                    const BYTE* C = Block == 1 ? B : B + 8;
                    const unsigned C0 = C[0] | (C[1] << 8), C1 = C[2] | (C[3] << 8);
                    BYTE Color[4][4];   // b g r a
                    const auto Expand = [](unsigned Packed, BYTE* Out) {
                        const unsigned R = (Packed >> 11) & 31, G = (Packed >> 5) & 63, Bl = Packed & 31;
                        Out[0] = static_cast<BYTE>((Bl << 3) | (Bl >> 2));
                        Out[1] = static_cast<BYTE>((G << 2) | (G >> 4));
                        Out[2] = static_cast<BYTE>((R << 3) | (R >> 2));
                        Out[3] = 255;
                    };
                    Expand(C0, Color[0]);
                    Expand(C1, Color[1]);
                    for (INT k = 0; k < 3; k++)
                    {
                        if (C0 > C1 || Block != 1)
                        {
                            Color[2][k] = static_cast<BYTE>((2 * Color[0][k] + Color[1][k]) / 3);
                            Color[3][k] = static_cast<BYTE>((Color[0][k] + 2 * Color[1][k]) / 3);
                        }
                        else
                        {
                            Color[2][k] = static_cast<BYTE>((Color[0][k] + Color[1][k]) / 2);
                            Color[3][k] = 0;
                        }
                    }
                    Color[2][3] = 255;
                    Color[3][3] = (C0 > C1 || Block != 1) ? 255 : 0;
                    const DWORD Indices = static_cast<DWORD>(C[4]) | (static_cast<DWORD>(C[5]) << 8) | (static_cast<DWORD>(C[6]) << 16) |
                        (static_cast<DWORD>(C[7]) << 24);
                    BYTE Alpha[16];
                    for (INT i = 0; i < 16; i++)
                    {
                        if (Block == 2)
                            Alpha[i] = static_cast<BYTE>(((B[i / 2] >> ((i & 1) * 4)) & 15) * 17);
                        else
                            Alpha[i] = 255;
                    }
                    if (Block == 3)
                    {
                        BYTE Table[8];
                        Table[0] = B[0];
                        Table[1] = B[1];
                        if (B[0] > B[1])
                            for (INT k = 2; k < 8; k++)
                                Table[k] = static_cast<BYTE>(((8 - k) * B[0] + (k - 1) * B[1]) / 7);
                        else
                        {
                            for (INT k = 2; k < 6; k++)
                                Table[k] = static_cast<BYTE>(((6 - k) * B[0] + (k - 1) * B[1]) / 5);
                            Table[6] = 0;
                            Table[7] = 255;
                        }
                        unsigned long long Bitsa = 0;
                        for (INT k = 0; k < 6; k++)
                            Bitsa |= static_cast<unsigned long long>(B[2 + k]) << (8 * k);
                        for (INT i = 0; i < 16; i++)
                            Alpha[i] = Table[(Bitsa >> (3 * i)) & 7];
                    }
                    for (INT i = 0; i < 16; i++)
                    {
                        const size_t x = bx * 4 + (i & 3), y = by * 4 + (i >> 2);
                        if (x >= static_cast<size_t>(Width) || y >= static_cast<size_t>(Height))
                            continue;
                        const BYTE* Src = Color[(Indices >> (2 * i)) & 3];
                        BYTE* Out = &Bgra[(y * Width + x) * 4];
                        Out[0] = Src[0];
                        Out[1] = Src[1];
                        Out[2] = Src[2];
                        Out[3] = Block == 1 ? Src[3] : Alpha[i];
                        if (Block == 1 && Src[3] != 255)
                            bClear = true;
                    }
                }
            }
            bAlpha = bClear;
            return true;
        }

        const INT Bytes = static_cast<INT>(Bits / 8);
        if ((Bits % 8) || Bytes < 1 || Bytes > 4 || !(RMask | GMask | BMask) || static_cast<size_t>(File.Num()) < Offset + Total * Bytes)
            return false;
        struct Channel
        {
            DWORD Mask;
            INT Shift;
            DWORD Max;
            Channel(DWORD InMask) : Mask(InMask), Shift(0), Max(0)
            {
                if (Mask)
                {
                    while (!((Mask >> Shift) & 1))
                        Shift++;
                    Max = Mask >> Shift;
                }
            }
            BYTE Get(DWORD Pixel) const { return Mask ? static_cast<BYTE>(((Pixel & Mask) >> Shift) * 255ull / Max) : 0; }
        };
        const Channel R(RMask), G(GMask), Bl(BMask), A(bHasAlphaMask ? AMask : 0);
        const BYTE* Src = P + Offset;
        for (size_t i = 0; i < Total; i++, Src += Bytes)
        {
            DWORD Pixel = 0;
            for (INT k = 0; k < Bytes; k++)
                Pixel |= static_cast<DWORD>(Src[k]) << (8 * k);
            BYTE* Out = &Bgra[i * 4];
            Out[0] = Bl.Get(Pixel);
            Out[1] = G.Get(Pixel);
            Out[2] = R.Get(Pixel);
            Out[3] = A.Mask ? A.Get(Pixel) : 255;
        }
        bAlpha = A.Mask != 0;
        return true;
    }

    // a TGA or a DDS, told apart by the file's first bytes
    bool DecodeImage(const TArray<BYTE>& File, std::vector<BYTE>& Bgra, INT& Width, INT& Height, bool& bAlpha)
    {
        if (File.Num() >= 4 && !memcmp(File.GetData(), "DDS ", 4))
            return DecodeDds(File, Bgra, Width, Height, bAlpha);
        return DecodeTga(File, Bgra, Width, Height, bAlpha);
    }

    // the texture's mips from one rgba image, down to 1x1. the colour is weighted by alpha, so the clear texels around a glyph
    // do not darken its edge as the image shrinks.
    void BuildMips(UTexture* Tex, const std::vector<BYTE>& Base, INT Width, INT Height)
    {
        Tex->Mips.Empty();
        std::vector<BYTE> Current = Base;
        INT W = Width, H = Height;
        for (;;)
        {
            const INT Index = Tex->Mips.Add();
            FMipmap* Mip = new (&Tex->Mips[Index]) FMipmap();
            Mip->DataPtr = nullptr;
            Mip->UBits = static_cast<BYTE>(appCeilLogTwo(W));
            Mip->VBits = static_cast<BYTE>(appCeilLogTwo(H));
            Mip->USize = W;
            Mip->VSize = H;
            Mip->DataArray.Add(static_cast<INT>(Current.size()));
            memcpy(Mip->DataArray.GetData(), Current.data(), Current.size());
            if (W == 1 && H == 1)
                break;
            const INT NW = W > 1 ? W / 2 : 1, NH = H > 1 ? H / 2 : 1;
            std::vector<BYTE> Next(static_cast<size_t>(NW) * NH * 4);
            for (INT y = 0; y < NH; y++)
            {
                for (INT x = 0; x < NW; x++)
                {
                    unsigned Sum[4] = {0, 0, 0, 0}, Plain[3] = {0, 0, 0}, Count = 0;
                    for (INT dy = 0; dy < (H > 1 ? 2 : 1); dy++)
                    {
                        for (INT dx = 0; dx < (W > 1 ? 2 : 1); dx++)
                        {
                            const BYTE* Px = &Current[(static_cast<size_t>(y * (H > 1 ? 2 : 1) + dy) * W + (x * (W > 1 ? 2 : 1) + dx)) * 4];
                            for (INT k = 0; k < 3; k++)
                            {
                                Sum[k] += Px[k] * Px[3];
                                Plain[k] += Px[k];
                            }
                            Sum[3] += Px[3];
                            Count++;
                        }
                    }
                    BYTE* Out = &Next[(static_cast<size_t>(y) * NW + x) * 4];
                    for (INT k = 0; k < 3; k++)
                        Out[k] = static_cast<BYTE>(Sum[3] ? Sum[k] / Sum[3] : Plain[k] / Count);
                    Out[3] = static_cast<BYTE>((Sum[3] + Count / 2) / Count);
                }
            }
            Current.swap(Next);
            W = NW;
            H = NH;
        }
    }

    // the HD page for a font page from the first mod that has one. true when the texture was replaced.
    bool ApplyHdPage(UFont* Font, INT Page, UTexture* Tex)
    {
        TCHAR List[2048];
        appStrcpy(List, GActiveMods);
        FString Rest = List;
        while (Rest.Len())
        {
            const INT Cut = Rest.InStr(TEXT(";"));
            const FString Mod = Cut >= 0 ? Rest.Left(Cut) : Rest;
            Rest = Cut >= 0 ? Rest.Mid(Cut + 1) : FString();
            // Name_<page>.tga or .dds, and for page 0 also Name.tga or .dds; a .tga is looked for first
            FString Path;
            for (INT Try = 0; Try < 4 && !Path.Len(); Try++)
            {
                if (Try >= 2 && Page != 0)
                    break;
                const TCHAR* Extension = (Try & 1) ? TEXT("dds") : TEXT("tga");
                const FString Candidate = Try < 2
                    ? FString::Printf(TEXT("%s..\\Mods\\%s\\Fonts\\%s_%d.%s"), appBaseDir(), *Mod, Font->GetName(), Page, Extension)
                    : FString::Printf(TEXT("%s..\\Mods\\%s\\Fonts\\%s.%s"), appBaseDir(), *Mod, Font->GetName(), Extension);
                if (GFileManager->FileSize(*Candidate) >= 0)
                    Path = Candidate;
            }
            if (!Path.Len())
                continue;

            // a block compressed DDS (BC1 to BC3, BC6H, BC7) goes to the card as it is, with the mips it holds
            const INT PathLen = Path.Len();
            if (PathLen > 4 && !appStricmp(*Path + PathLen - 4, TEXT(".dds")))
            {
                FPortDdsBlocks Blocks;
                FString Why;
                const INT Kind = PortReadDdsBlocks(*Path, Blocks, Why);
                if (Kind < 0)
                {
                    GLog->Logf(TEXT("FontMod: %s is left out: %s"), *Path, *Why);
                    return false;
                }
                if (Kind > 0)
                {
                    const INT BU = Tex->USize, BV = Tex->VSize;
                    if (BU <= 0 || BV <= 0 || Blocks.Width % BU || Blocks.Height % BV || Blocks.Width / BU != Blocks.Height / BV || (Blocks.Width & (Blocks.Width - 1)) ||
                        (Blocks.Height & (Blocks.Height - 1)) || Blocks.Width > 16384 || Blocks.Height > 16384)
                    {
                        GLog->Logf(TEXT("FontMod: %s is %dx%d, which is not a whole number times the game's %dx%d page (and a power of two), so it is left out"),
                            *Path, Blocks.Width, Blocks.Height, BU, BV);
                        return false;
                    }
                    if (Blocks.bFullChain)
                    {
                        PortSetTextureBlockMips(Tex, Blocks);
                        Tex->USize = Tex->UClamp = Blocks.Width;
                        Tex->VSize = Tex->VClamp = Blocks.Height;
                        Tex->UBits = static_cast<BYTE>(appCeilLogTwo(Blocks.Width));
                        Tex->VBits = static_cast<BYTE>(appCeilLogTwo(Blocks.Height));
                        // soft edges, drawn from the top mip, as below
                        Tex->bMasked = 0;
                        Tex->bAlphaTexture = 1;
                        Tex->LODSet = 5;
                        Tex->NormalLOD = 0;
                        Tex->MinLOD = 0;
                        Tex->bRealtimeChanged = 1;
                        GPageScale[Tex] = static_cast<FLOAT>(Blocks.Width / BU);
                        GLog->Logf(TEXT("FontMod: %s page %d from %s (%dx the game's %dx%d, compressed)"), Font->GetName(), Page, *Path, Blocks.Width / BU, BU, BV);
                        return true;
                    }
                    if (Blocks.Format == PORT_TEXF_BC7 || Blocks.Format == PORT_TEXF_BC6H)
                    {
                        GLog->Logf(TEXT("FontMod: %s is left out: BC6H and BC7 cannot be remade from pixels, so the file needs all its mips (export with mipmaps)"), *Path);
                        return false;
                    }
                    // DXT1, DXT3 or DXT5 without all its mips: decoded below, and the mips made
                }
            }

            TArray<BYTE> File;
            std::vector<BYTE> Bgra;
            INT W = 0, H = 0;
            bool bAlpha = false;
            if (!appLoadFileToArray(File, *Path) || !DecodeImage(File, Bgra, W, H, bAlpha))
            {
                GLog->Logf(TEXT("FontMod: %s is not a 24 or 32 bit TGA, or a DDS in DXT1, DXT3, DXT5 or plain 8 bits a channel, so it is left out"), *Path);
                return false;
            }
            const INT OrigU = Tex->USize, OrigV = Tex->VSize;
            if (OrigU <= 0 || OrigV <= 0 || W % OrigU || H % OrigV || W / OrigU != H / OrigV || (W & (W - 1)) || (H & (H - 1)) || W > 16384 || H > 16384)
            {
                GLog->Logf(TEXT("FontMod: %s is %dx%d, which is not a whole number times the game's %dx%d page (and a power of two), so it is left out"),
                    *Path, W, H, OrigU, OrigV);
                return false;
            }
            if (!bAlpha)
                GLog->Logf(TEXT("FontMod: %s has no alpha channel, so the page is drawn opaque"), *Path);
            Tex->Format = 5;
            Tex->USize = Tex->UClamp = W;
            Tex->VSize = Tex->VClamp = H;
            Tex->UBits = static_cast<BYTE>(appCeilLogTwo(W));
            Tex->VBits = static_cast<BYTE>(appCeilLogTwo(H));
            BuildMips(Tex, Bgra, W, H);
            Tex->bHasComp = 0;
            // soft edges: blended by alpha instead of cut at one level
            Tex->bMasked = 0;
            Tex->bAlphaTexture = 1;
            // drawn from the top mip as the interface art is, whatever the texture detail setting
            Tex->LODSet = 5;
            Tex->NormalLOD = 0;
            Tex->MinLOD = 0;
            // a new revision, so a copy the renderer already holds is replaced
            Tex->bRealtimeChanged = 1;
            GPageScale[Tex] = static_cast<FLOAT>(W / OrigU);
            GLog->Logf(TEXT("FontMod: %s page %d from %s (%dx the game's %dx%d)"), Font->GetName(), Page, *Path, W / OrigU, OrigU, OrigV);
            return true;
        }
        return false;
    }
}

INT PortReadDdsBlocks(const TCHAR* Path, FPortDdsBlocks& Out, FString& Why)
{
    TArray<BYTE> File;
    if (!appLoadFileToArray(File, Path) || File.Num() < 128 || memcmp(File.GetData(), "DDS ", 4))
        return 0;
    const BYTE* P = File.GetData();
    const auto Dword = [&](size_t O) {
        return static_cast<DWORD>(P[O]) | (static_cast<DWORD>(P[O + 1]) << 8) | (static_cast<DWORD>(P[O + 2]) << 16) |
            (static_cast<DWORD>(P[O + 3]) << 24);
    };
    if (Dword(4) != 124 || Dword(76) != 32)
        return 0;
    const DWORD Flags = Dword(80), FourCC = Dword(84);
    if (!(Flags & 4))
        return 0;   // uncompressed

    size_t Offset = 128;
    INT Format = 0;
    size_t BlockBytes = 16;
    if (FourCC == 0x31545844) { Format = 3; BlockBytes = 8; }
    else if (FourCC == 0x33545844) Format = 7;
    else if (FourCC == 0x35545844) Format = 8;
    else if (FourCC == 0x30315844)
    {
        if (File.Num() < 148)
        {
            Why = TEXT("the DX10 header is cut short");
            return -1;
        }
        const DWORD Dxgi = Dword(128);
        Offset = 148;
        if (Dword(136) & 4 || Dword(140) > 1)
        {
            Why = TEXT("it is a cube map or a texture array");
            return -1;
        }
        if (Dxgi == 71 || Dxgi == 72) { Format = 3; BlockBytes = 8; }
        else if (Dxgi == 74 || Dxgi == 75) Format = 7;
        else if (Dxgi == 77 || Dxgi == 78) Format = 8;
        else if (Dxgi == 95) Format = PORT_TEXF_BC6H;
        else if (Dxgi == 98 || Dxgi == 99) Format = PORT_TEXF_BC7;
        else if (Dxgi == 28 || Dxgi == 29 || Dxgi == 87 || Dxgi == 91)
            return 0;   // plain 8 bit channels
        else
        {
            Why = Dxgi == 96 ? FString(TEXT("signed BC6H is not supported (export unsigned, BC6H_UF16)"))
                             : FString::Printf(TEXT("DXGI format %u is not supported (BC1, BC2, BC3, unsigned BC6H and BC7 are)"), static_cast<unsigned>(Dxgi));
            return -1;
        }
    }
    else
    {
        Why = TEXT("it is a compressed format that is not supported (DXT1, DXT3, DXT5, BC6H and BC7 are)");
        return -1;
    }
    if (Dword(108) & 0x200)
    {
        Why = TEXT("it is a cube map");
        return -1;
    }
    const INT Height = static_cast<INT>(Dword(12)), Width = static_cast<INT>(Dword(16));
    if (Width <= 0 || Height <= 0 || Width > 16384 || Height > 16384)
    {
        Why = TEXT("its size is not usable");
        return -1;
    }
    INT Levels = 1;
    while ((Width >> (Levels - 1)) > 1 || (Height >> (Levels - 1)) > 1)
        Levels++;
    const INT MipCount = (Dword(8) & 0x20000) && Dword(28) > 0 ? static_cast<INT>(Min<DWORD>(Dword(28), static_cast<DWORD>(Levels))) : 1;

    Out.Width = Width;
    Out.Height = Height;
    Out.Format = static_cast<BYTE>(Format);
    Out.Mips.clear();
    for (INT i = 0; i < MipCount; i++)
    {
        const size_t W = static_cast<size_t>(Max(Width >> i, 1)), H = static_cast<size_t>(Max(Height >> i, 1));
        const size_t Bytes = ((W + 3) / 4) * ((H + 3) / 4) * BlockBytes;
        if (static_cast<size_t>(File.Num()) < Offset + Bytes)
        {
            Why = TEXT("the file is cut short");
            return -1;
        }
        Out.Mips.emplace_back(P + Offset, P + Offset + Bytes);
        Offset += Bytes;
    }
    Out.bFullChain = MipCount == Levels;
    return 1;
}

void PortSetTextureBlockMips(UTexture* Tex, const FPortDdsBlocks& Blocks)
{
    Tex->Mips.Empty();
    for (size_t i = 0; i < Blocks.Mips.size(); i++)
    {
        const INT W = Max(Blocks.Width >> i, 1), H = Max(Blocks.Height >> i, 1);
        const INT Index = Tex->Mips.Add();
        FMipmap* Mip = new (&Tex->Mips[Index]) FMipmap();
        Mip->DataPtr = nullptr;
        Mip->UBits = static_cast<BYTE>(appCeilLogTwo(W));
        Mip->VBits = static_cast<BYTE>(appCeilLogTwo(H));
        Mip->USize = W;
        Mip->VSize = H;
        Mip->DataArray.Add(static_cast<INT>(Blocks.Mips[i].size()));
        memcpy(Mip->DataArray.GetData(), Blocks.Mips[i].data(), Blocks.Mips[i].size());
    }
    Tex->Format = Blocks.Format;
    Tex->Palette = nullptr;
    Tex->bHasComp = 0;
}

bool PortDecodeImageFile(const TCHAR* Path, std::vector<BYTE>& Bgra, INT& Width, INT& Height, bool& bAlpha)
{
    TArray<BYTE> File;
    return appLoadFileToArray(File, Path) && DecodeImage(File, Bgra, Width, Height, bAlpha);
}

void PortBuildTextureMips(UTexture* Tex, const std::vector<BYTE>& Bgra, INT Width, INT Height)
{
    BuildMips(Tex, Bgra, Width, Height);
}

FLOAT PortFontTextureScale(UFont* Font, UTexture* Tex)
{
    // no mods: nothing here changes, and drawing is as it always was
    if (!GActiveMods[0] || !Font || !Tex)
        return 1.f;
    if (GFontsChecked.insert(Font).second)
    {
        for (INT i = 0; i < Font->Textures.Num(); i++)
        {
            UTexture* Page = Font->Textures[i];
            if (Page && GPageScale.find(Page) == GPageScale.end())
                ApplyHdPage(Font, i, Page);
        }
    }
    const auto Found = GPageScale.find(Tex);
    return Found == GPageScale.end() ? 1.f : Found->second;
}
