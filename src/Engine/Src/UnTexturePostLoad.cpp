#include "EngineClasses.h"

#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

// 0x0005ec4f. paletted textures with no palette get a grey ramp; other formats drop theirs.
void UTexture::PostLoad()
{
    UObject::PostLoad();

    if (Format == 0)
    {
        if (!Palette)
        {
            Palette = new(GetOuter(), NAME_None, 0) UPalette;
            for (INT i = 0; i < 0x100; i++)
                Palette->Colors.AddItem(FColor(i, i, i, 0));
        }
    }
    else if (Palette)
    {
        Palette = nullptr;
    }

    UClamp = UClamp < 0 ? 0 : (UClamp < USize ? UClamp : USize);
    VClamp = VClamp < 0 ? 0 : (VClamp < VSize ? VClamp : VSize);
    __LastUpdateTime[0] = 0;
    __LastUpdateTime[1] = 0;
    Accumulator = 0.f;
    if (AnimNext)
        DontCache = 1;

    // port: a mod's loose file for this texture, if it has one
    if (GActiveMods[0])
        PortApplyLooseTexture(this);
}

// ---------------------------------------------------------------------------------------------- port: loose textures of mods
// a mod holds Textures\<Package>\<Group>\<Name>.tga (or .dds), one folder per group. when a texture of that name loads, its pixels
// are replaced by the file's, with a mip chain made from it. everything else about the texture stays as the package has it
// (flags, filtering, and the size USize and VSize, which is what the texture's mapping and the mesh coordinates go by), so a
// package holding a small stand-in can be made in the editor and the big image put next to it.
// which mod's file is used: a mod's loose file only applies if the mod is at or above (earlier in -MODS= than) the mod the
// texture's package came from, so a loose file never beats a package of a mod that has priority over its own. a package of the
// game's own is below every mod.

INT GPortLooseTextureCount = 0;

namespace
{
    struct FLooseEntry
    {
        INT Mod;
        std::string Path;
    };

    std::vector<std::string> GModNames;                                      // -MODS= in order, the first has priority
    std::unordered_map<std::string, std::vector<FLooseEntry>> GLooseFiles;   // lower case "package\group\name", by mod
    bool GLooseScanned = false;
    std::unordered_map<const UTexture*, std::pair<INT, INT>> GLooseSizes;
    std::unordered_set<const UTexture*> GLooseDone;

    std::string LowerText(std::string Text)
    {
        for (char& C : Text)
            C = static_cast<char>(tolower(static_cast<unsigned char>(C)));
        return Text;
    }

    bool EndsWith(const std::string& Text, const char* Ending)
    {
        const size_t Length = strlen(Ending);
        return Text.size() >= Length && Text.compare(Text.size() - Length, Length, Ending) == 0;
    }

    // the index in Mods of the mod a package file came from, or Mods.size() for a file that is not in a mod (the game's own)
    INT PackageModIndex(const std::string& Filename, const std::vector<std::string>& Mods)
    {
        std::string Path = "\\" + LowerText(Filename);
        for (char& C : Path)
        {
            if (C == '/')
                C = '\\';
        }
        const size_t At = Path.rfind("\\mods\\");
        if (At != std::string::npos)
        {
            const size_t Start = At + 6;
            const size_t End = Path.find('\\', Start);
            const std::string Name = Path.substr(Start, End == std::string::npos ? std::string::npos : End - Start);
            for (size_t i = 0; i < Mods.size(); i++)
            {
                if (LowerText(Mods[i]) == Name)
                    return static_cast<INT>(i);
            }
        }
        return static_cast<INT>(Mods.size());
    }

    // the loose file of the first mod that has one; null if none, or when the first is below the package's mod (Skipped says so)
    const FLooseEntry* FindLoose(const std::unordered_map<std::string, std::vector<FLooseEntry>>& Files, const std::string& Key, INT PackageMod,
        const FLooseEntry** Skipped)
    {
        *Skipped = nullptr;
        const auto Found = Files.find(Key);
        if (Found == Files.end() || Found->second.empty())
            return nullptr;
        const FLooseEntry& First = Found->second[0];
        if (First.Mod > PackageMod)
        {
            *Skipped = &First;
            return nullptr;
        }
        return &First;
    }

    void AddLoose(const std::string& Key, INT Mod, const std::string& Path)
    {
        std::vector<FLooseEntry>& Entries = GLooseFiles[Key];
        for (FLooseEntry& Entry : Entries)
        {
            if (Entry.Mod == Mod)
            {
                // a .tga is used before a .dds of the same name
                if (EndsWith(Entry.Path, ".dds") && EndsWith(Path, ".tga"))
                    Entry.Path = Path;
                return;
            }
        }
        // kept by mod, the first one first (mods are scanned in order)
        Entries.push_back({Mod, Path});
    }

    void ScanFolder(INT Mod, const std::string& Folder, const std::string& Relative)
    {
        const TArray<FString> Files = GFileManager->FindFiles(*FString::Printf(TEXT("%s*"), Folder.c_str()), 1, 0);
        for (INT i = 0; i < Files.Num(); i++)
        {
            const std::string Name = *Files[i];
            if (!EndsWith(LowerText(Name), ".tga") && !EndsWith(LowerText(Name), ".dds"))
                continue;
            AddLoose(LowerText(Relative + Name.substr(0, Name.rfind('.'))), Mod, Folder + Name);
        }
        const TArray<FString> Folders = GFileManager->FindFiles(*FString::Printf(TEXT("%s*"), Folder.c_str()), 0, 1);
        for (INT i = 0; i < Folders.Num(); i++)
        {
            const std::string Name = *Folders[i];
            ScanFolder(Mod, Folder + Name + "\\", Relative + Name + "\\");
        }
    }

    // once: which loose textures each mod holds
    void ScanLooseTextures()
    {
        GLooseScanned = true;
        std::string Rest = GActiveMods;
        while (!Rest.empty())
        {
            const size_t Cut = Rest.find(';');
            const std::string Name = Cut == std::string::npos ? Rest : Rest.substr(0, Cut);
            Rest = Cut == std::string::npos ? std::string() : Rest.substr(Cut + 1);
            if (!Name.empty())
                GModNames.push_back(Name);
        }
        for (size_t m = 0; m < GModNames.size(); m++)
            ScanFolder(static_cast<INT>(m), std::string(appBaseDir()) + "..\\Mods\\" + GModNames[m] + "\\Textures\\", "");
        INT Count = 0;
        for (const auto& Entry : GLooseFiles)
            Count += static_cast<INT>(Entry.second.size());
        GLog->Logf(TEXT("TexMod: %d loose textures in %d mods"), Count, static_cast<INT>(GModNames.size()));
    }
}

bool PortLooseTextureSize(const UTexture* Tex, INT& Width, INT& Height)
{
    const auto Found = GLooseSizes.find(Tex);
    if (Found == GLooseSizes.end())
        return false;
    Width = Found->second.first;
    Height = Found->second.second;
    return true;
}

void PortLooseTextureForget(const UTexture* Tex)
{
    GLooseSizes.erase(Tex);
    GLooseDone.erase(Tex);
    GPortLooseTextureCount = static_cast<INT>(GLooseSizes.size());
}

void PortApplyLooseTexture(UTexture* Tex)
{
    // plain textures only: generated and scripted ones have no pixels of their own to replace
    if (Tex->GetClass() != UTexture::StaticClass() || Tex->bParametric)
        return;
    if (!GLooseScanned)
        ScanLooseTextures();
    if (GLooseFiles.empty() || !GLooseDone.insert(Tex).second)
        return;

    // Package.Group.Name is Package\Group\Name in a mod
    std::string Key = Tex->GetPathName();
    for (char& C : Key)
    {
        if (C == '.')
            C = '\\';
    }
    Key = LowerText(Key);
    if (GLooseFiles.find(Key) == GLooseFiles.end())
        return;

    const ULinkerLoad* Linker = Tex->GetLinker();
    const INT PackageMod = Linker ? PackageModIndex(*Linker->Filename, GModNames) : static_cast<INT>(GModNames.size());
    const FLooseEntry* Skipped = nullptr;
    const FLooseEntry* Entry = FindLoose(GLooseFiles, Key, PackageMod, &Skipped);
    if (!Entry)
    {
        if (Skipped)
            GLog->Logf(TEXT("TexMod: %s from mod %s is not used: the texture's package comes from mod %s, which has priority"), Tex->GetPathName(),
                GModNames[Skipped->Mod].c_str(), GModNames[PackageMod].c_str());
        return;
    }

    const INT OrigU = Tex->USize, OrigV = Tex->VSize;
    const auto ShapeOk = [&](INT Width, INT Height) {
        return OrigU > 0 && OrigV > 0 && static_cast<long long>(Width) * OrigV == static_cast<long long>(Height) * OrigU && !(Width & (Width - 1)) &&
            !(Height & (Height - 1)) && Width <= 16384 && Height <= 16384;
    };
    const auto Finish = [&](INT Width, INT Height) {
        // a new revision, so a copy the renderer already holds is replaced
        Tex->bRealtimeChanged = 1;
        if (Width != OrigU || Height != OrigV)
        {
            GLooseSizes[Tex] = std::make_pair(Width, Height);
            GPortLooseTextureCount = static_cast<INT>(GLooseSizes.size());
        }
        GLog->Logf(TEXT("TexMod: %s from %s (%dx%d, the texture is %dx%d)"), Tex->GetPathName(), Entry->Path.c_str(), Width, Height, OrigU, OrigV);
    };

    // a block compressed DDS goes to the GPU as it is, with the mips it holds
    if (EndsWith(LowerText(Entry->Path), ".dds"))
    {
        FPortDdsBlocks Blocks;
        FString Why;
        const INT Kind = PortReadDdsBlocks(Entry->Path.c_str(), Blocks, Why);
        if (Kind < 0)
        {
            GLog->Logf(TEXT("TexMod: %s is left out: %s"), Entry->Path.c_str(), *Why);
            return;
        }
        if (Kind > 0)
        {
            if (!ShapeOk(Blocks.Width, Blocks.Height))
            {
                GLog->Logf(TEXT("TexMod: %s is %dx%d, which does not have the aspect of the texture's %dx%d (and a power of two), so it is left out"),
                    Entry->Path.c_str(), Blocks.Width, Blocks.Height, OrigU, OrigV);
                return;
            }
            const bool bNeedsMips = Blocks.Format == PORT_TEXF_BC7 || Blocks.Format == PORT_TEXF_BC6H;
            if (Blocks.bFullChain || bNeedsMips)
            {
                if (!Blocks.bFullChain)
                {
                    GLog->Logf(TEXT("TexMod: %s is left out: BC6H and BC7 cannot be remade from pixels, so the file needs all its mips (export with mipmaps)"),
                        Entry->Path.c_str());
                    return;
                }
                PortSetTextureBlockMips(Tex, Blocks);
                Finish(Blocks.Width, Blocks.Height);
                return;
            }
            // DXT1, DXT3 or DXT5 without all its mips: decoded below, and the mips made
        }
    }

    std::vector<BYTE> Bgra;
    INT W = 0, H = 0;
    bool bAlpha = false;
    if (!PortDecodeImageFile(Entry->Path.c_str(), Bgra, W, H, bAlpha))
    {
        GLog->Logf(TEXT("TexMod: %s is not a 24 or 32 bit TGA, or a DDS in DXT1, DXT3, DXT5 or plain 8 bits a channel, so it is left out"),
            Entry->Path.c_str());
        return;
    }
    if (!ShapeOk(W, H))
    {
        GLog->Logf(TEXT("TexMod: %s is %dx%d, which does not have the aspect of the texture's %dx%d (and a power of two), so it is left out"), Entry->Path.c_str(),
            W, H, OrigU, OrigV);
        return;
    }

    const bool bTransparent = Tex->bMasked || Tex->bAlphaTexture;
    if (bTransparent && !bAlpha)
        GLog->Logf(TEXT("TexMod: %s has no alpha channel, but the texture is masked or blended, so it is drawn opaque"), Entry->Path.c_str());
    else if (!bTransparent && bAlpha)
    {
        // the texture is opaque in the package, so its alpha is not used, and must not leak into the mips or the lighting
        for (size_t i = 3; i < Bgra.size(); i += 4)
            Bgra[i] = 255;
    }

    PortBuildTextureMips(Tex, Bgra, W, H);
    Tex->Format = 5;
    Tex->Palette = nullptr;
    Tex->bHasComp = 0;
    Finish(W, H);
}
