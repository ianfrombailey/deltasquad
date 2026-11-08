#include "EngineClasses.h"

#define CPP_PROPERTY(Name) static_cast<INT>(reinterpret_cast<BYTE*>(&this->Name) - reinterpret_cast<BYTE*>(static_cast<UObject*>(this)))

UClient* UTexture::__Client = nullptr;

// ---------------------------------------------------------------------------------------------- materials

void UMaterial::ClearCachedPasses()
{
    for (INT i = 0; i < 8; i++)
    {
        if (CachedMaterialPasses[i])
        {
            appFree(reinterpret_cast<void*>(static_cast<PTRINT>(CachedMaterialPasses[i])));
            CachedMaterialPasses[i] = 0;
        }
    }
    NumPassesCached = 0;
    if (static_cast<DWORD>(MaterialCacheFlags) != 0x80000000)
        MaterialCacheFlags = (MaterialCacheFlags & 0x20000000) + 0x40000000;
    CachedType = 0;
}

// 0x0009dcc0
void UMaterial::Serialize(FArchive& Ar)
{
    if (!(GUglyHackFlags & 8))
        Super::Serialize(Ar);
    // the cached passes are pointers kept in script ints
    if (Ar.IsCountingMem())
    {
        for (INT i = 0; i < static_cast<INT>(ARRAY_COUNT(CachedMaterialPasses)); i++)
        {
            if (CachedMaterialPasses[i])
                Ar.CountBytes(reinterpret_cast<void*>(static_cast<PTRINT>(CachedMaterialPasses[i])), 0);
        }
    }
}

UBOOL UMaterial::CheckCircularReferences(TArray<UMaterial*>& History)
{
    INT Index;
    if (History.FindItem(this, Index))
        return 0;
    if (FallbackMaterial)
    {
        Index = History.AddItem(this);
        if (!FallbackMaterial->CheckCircularReferences(History))
            return 0;
        History.Remove(Index);
    }
    return 1;
}

INT UCombiner::MaterialUSize()
{
    const INT Size2 = Material2 ? Material2->MaterialUSize() : 0;
    const INT Size1 = Material1 ? Material1->MaterialUSize() : 0;
    return Max(Size1, Size2);
}

INT UCombiner::MaterialVSize()
{
    const INT Size2 = Material2 ? Material2->MaterialVSize() : 0;
    const INT Size1 = Material1 ? Material1->MaterialVSize() : 0;
    return Max(Size1, Size2);
}

INT UShader::MaterialUSize()
{
    if (Diffuse)
        return Diffuse->MaterialUSize();
    if (SelfIllumination)
        return SelfIllumination->MaterialUSize();
    return 0;
}

INT UShader::MaterialVSize()
{
    if (Diffuse)
        return Diffuse->MaterialVSize();
    if (SelfIllumination)
        return SelfIllumination->MaterialVSize();
    return 0;
}

INT UHardwareShaderWrapper::MaterialUSize()
{
    if (ShaderImplementation && ShaderImplementation->Textures[0])
        return ShaderImplementation->Textures[0]->MaterialUSize();
    return 0;
}

INT UHardwareShaderWrapper::MaterialVSize()
{
    if (ShaderImplementation && ShaderImplementation->Textures[0])
        return ShaderImplementation->Textures[0]->MaterialVSize();
    return 0;
}

INT UVisionMode::MaterialUSize()
{
    if (VisionShader && VisionShader->Textures[0])
        return VisionShader->Textures[0]->MaterialUSize();
    return 0;
}

INT UVisionMode::MaterialVSize()
{
    return MaterialUSize();
}

// 0x0005c8ad
void UBitmapMaterial::Serialize(FArchive& Ar)
{
    Super::Serialize(Ar);
    // counts the render resource's memory, which only some archives ask for
    if (Ar.GetResourceObject())
        NOT_DECOMPILED(0x0005c8ad);
}

// ---------------------------------------------------------------------------------------------- palettes

// 0x0005f317
void UPalette::Serialize(FArchive& Ar)
{
    Super::Serialize(Ar);
    Ar << Colors;
    // palettes before version 66 have no alpha
    if (Ar.Ver() < 66)
    {
        for (INT i = 0; i < Colors.Num(); i++)
            Colors[i].A = 255;
    }
}

// ---------------------------------------------------------------------------------------------- textures

// 0x0005f439
FArchive& operator<<(FArchive& Ar, FMipmap& M)
{
    M.DataArray.Serialize(Ar);
    Ar << M.USize << M.VSize << M.UBits << M.VBits;
    return Ar;
}

// 0x0005f7d1. mips below the texture's first used mip stay in the file. with no client, none load yet.
static void SerializeMips(UTexture* Texture, FArchive& Ar, TArray<FMipmap>& Mips)
{
    Mips.CountBytes(Ar);
    if (!Ar.IsLoading())
    {
        INT Num = Mips.Num();
        Ar << AR_INDEX(Num);
        for (INT i = 0; i < Mips.Num(); i++)
            Ar << Mips[i];
        return;
    }

    INT NewNum;
    Ar << AR_INDEX(NewNum);
    // entries already there are constructed over without being destroyed, as on the xbox
    if (NewNum < Mips.Num())
        Mips.Remove(NewNum, Mips.Num() - NewNum);
    else
        Mips.AddZeroed(NewNum - Mips.Num());

    const INT FirstMip = Texture->DefaultLOD();
    for (INT i = 0; i < NewNum; i++)
    {
        const UBOOL SavedLazyLoad = GLazyLoad;
        if (GUglyHackFlags & 8)
            GLazyLoad = 0;
        else
            GLazyLoad = !UTexture::__Client || i < FirstMip;
        new (&Mips[i]) FMipmap;
        Ar << Mips[i];
        GLazyLoad = SavedLazyLoad;
    }
}

// 0x0005f8d1
void UTexture::Serialize(FArchive& Ar)
{
    Super::Serialize(Ar);

    // parametric textures are generated, so their pixels are never saved or loaded
    if ((Ar.IsSaving() || Ar.IsLoading()) && bParametric)
    {
        for (INT i = 0; i < Mips.Num(); i++)
            Mips[i].DataArray.Empty();
    }

    // the xbox reads and drops a second mip array first in packages before version 84 when bit 10 of the bool
    // word is set. no script bool is bit 10 and nothing else sets it, so that never happens.
    SerializeMips(this, Ar, Mips);

    if ((Ar.IsSaving() || Ar.IsLoading()) && bParametric)
    {
        for (INT i = 0; i < Mips.Num(); i++)
        {
            const INT Size = Mips[i].USize * Mips[i].VSize;
            Mips[i].DataArray.Empty(Size);
            Mips[i].DataArray.AddZeroed(Size);
        }
    }
}

// 0x0005c92b. the client's detail setting raises the first mip, but never below 64 texels on the longer side.
INT UTexture::DefaultLOD()
{
    INT LOD = NormalLOD;
    if (__Client)
        LOD += __Client->GetTextureLODBias(LODSet);
    if (LOD > Mips.Num() - 1)
        LOD = Mips.Num() - 1;
    const INT LongSide = USize > VSize ? USize : VSize;
    while (LOD > 0 && (LongSide >> LOD) < 64)
        LOD--;
    if (LOD < MinLOD)
        LOD = MinLOD;
    return LOD;
}

// ---------------------------------------------------------------------------------------------- client

// 0x0007c29b
INT UClient::GetTextureLODBias(BYTE LODSet)
{
    return TextureLODSet[LODSet] - TextureDetailEnum->Names.Num() / 2;
}

// 0x0007c3c1
void UClient::StaticConstructor()
{
    UClass* Class = GetClass();
    TextureDetailEnum = new(Class, TEXT("ETextureDetail")) UEnum;
    static const TCHAR* const DetailNames[] = {
        TEXT("UltraHigh"), TEXT("VeryHigh"), TEXT("High"), TEXT("Higher"), TEXT("Normal"), TEXT("Lower"), TEXT("Low"),
        TEXT("VeryLow"), TEXT("UltraLow"),
    };
    for (const TCHAR* Name : DetailNames)
        TextureDetailEnum->Names.AddItem(FName(Name));

    new(Class, TEXT("WindowedViewportX"), RF_Public) UIntProperty(CPP_PROPERTY(WindowedViewportX), TEXT("Client"), CPF_Config);
    new(Class, TEXT("WindowedViewportY"), RF_Public) UIntProperty(CPP_PROPERTY(WindowedViewportY), TEXT("Client"), CPF_Config);
    new(Class, TEXT("FullscreenViewportX"), RF_Public) UIntProperty(CPP_PROPERTY(FullscreenViewportX), TEXT("Client"), CPF_Config);
    new(Class, TEXT("FullscreenViewportY"), RF_Public) UIntProperty(CPP_PROPERTY(FullscreenViewportY), TEXT("Client"), CPF_Config);
    new(Class, TEXT("Gamma"), RF_Public) UFloatProperty(CPP_PROPERTY(Gamma), TEXT("Display"), CPF_Config);
    new(Class, TEXT("CaptureMouse"), RF_Public) UBoolProperty(CPP_PROPERTY(CaptureMouse), TEXT("Display"), CPF_Config);
    new(Class, TEXT("DropLODBy"), RF_Public) UIntProperty(CPP_PROPERTY(DropLODBy), TEXT("Display"), CPF_Config);
    new(Class, TEXT("BlurEnabled"), RF_Public) UBoolProperty(CPP_PROPERTY(BlurEnabled), TEXT("Display"), CPF_Config);
    new(Class, TEXT("BloomQuality"), RF_Public) UByteProperty(CPP_PROPERTY(BloomQuality), TEXT("Display"), CPF_Config);
    new(Class, TEXT("Bloom"), RF_Public) UIntProperty(CPP_PROPERTY(Bloom), TEXT("Display"), CPF_Config);
    new(Class, TEXT("BloomFilter"), RF_Public) UIntProperty(CPP_PROPERTY(BloomFilter), TEXT("Display"), CPF_Config);
    new(Class, TEXT("FilmGrain"), RF_Public) UIntProperty(CPP_PROPERTY(FilmGrain), TEXT("Display"), CPF_Config);
    new(Class, TEXT("LightOpt"), RF_Public) UIntProperty(CPP_PROPERTY(LightOpt), TEXT("Display"), CPF_Config);
    new(Class, TEXT("HWCull"), RF_Public) UIntProperty(CPP_PROPERTY(HWCull), TEXT("Display"), CPF_Config);
    new(Class, TEXT("LightEnvFlag"), RF_Public) UIntProperty(CPP_PROPERTY(LightEnvFlag), TEXT("Display"), CPF_Config);
    new(Class, TEXT("X"), RF_Public) UIntProperty(CPP_PROPERTY(X), TEXT("Display"), CPF_Config);
    new(Class, TEXT("Y"), RF_Public) UIntProperty(CPP_PROPERTY(Y), TEXT("Display"), CPF_Config);
    new(Class, TEXT("Z"), RF_Public) UIntProperty(CPP_PROPERTY(Z), TEXT("Display"), CPF_Config);
    new(Class, TEXT("FSAA"), RF_Public) UIntProperty(CPP_PROPERTY(FSAA), TEXT("Display"), CPF_Config);
    new(Class, TEXT("ShadowsPerFrame"), RF_Public) UIntProperty(CPP_PROPERTY(ShadowsPerFrame), TEXT("Display"), CPF_Config);
    new(Class, TEXT("ShadowLength"), RF_Public) UIntProperty(CPP_PROPERTY(ShadowLength), TEXT("Display"), CPF_Config);
    static const TCHAR* const LODSetNames[] = {
        TEXT("TextureDetailWorld"), TEXT("TextureDetailPlayerSkin"), TEXT("TextureDetailWeaponSkin"), TEXT("TextureDetailTerrain"),
        TEXT("TextureDetailInterface"), TEXT("TextureDetailRenderMap"), TEXT("TextureDetailLightmap"),
    };
    for (INT i = 0; i < 7; i++)
        new(Class, LODSetNames[i], RF_Public) UByteProperty(CPP_PROPERTY(TextureLODSet[i + 1]), TEXT("Display"), CPF_Config, TextureDetailEnum);
    new(Class, TEXT("ScreenFlashes"), RF_Public) UBoolProperty(CPP_PROPERTY(ScreenFlashes), TEXT("Display"), CPF_Config);
    new(Class, TEXT("NoLighting"), RF_Public) UBoolProperty(CPP_PROPERTY(NoLighting), TEXT("Display"), CPF_Config);
    new(Class, TEXT("MinDesiredFrameRate"), RF_Public) UFloatProperty(CPP_PROPERTY(MinDesiredFrameRate), TEXT("Display"), CPF_Config);
    new(Class, TEXT("Decals"), RF_Public) UBoolProperty(CPP_PROPERTY(Decals), TEXT("Display"), CPF_Config);
    new(Class, TEXT("NoDynamicLights"), RF_Public) UBoolProperty(CPP_PROPERTY(NoDynamicLights), TEXT("Display"), CPF_Config);
    new(Class, TEXT("NoFractalAnim"), RF_Public) UBoolProperty(CPP_PROPERTY(NoFractalAnim), TEXT("Display"), CPF_Config);
    new(Class, TEXT("Coronas"), RF_Public) UBoolProperty(CPP_PROPERTY(Coronas), TEXT("Display"), CPF_Config);
    new(Class, TEXT("DecoLayers"), RF_Public) UBoolProperty(CPP_PROPERTY(DecoLayers), TEXT("Display"), CPF_Config);
    new(Class, TEXT("Projectors"), RF_Public) UBoolProperty(CPP_PROPERTY(Projectors), TEXT("Display"), CPF_Config);
    new(Class, TEXT("ReportDynamicUploads"), RF_Public) UBoolProperty(CPP_PROPERTY(ReportDynamicUploads), TEXT("Display"), CPF_Config);
    new(Class, TEXT("BumpmappingQuality"), RF_Public) UByteProperty(CPP_PROPERTY(BumpmappingQuality), TEXT("Display"), CPF_Config);
    new(Class, TEXT("Shadows"), RF_Public) UBoolProperty(CPP_PROPERTY(Shadows), TEXT("Display"), CPF_Config);
    new(Class, TEXT("FrameFXDisabled"), RF_Public) UBoolProperty(CPP_PROPERTY(FrameFXDisabled), TEXT("Display"), CPF_Config);
    new(Class, TEXT("NoHUD"), RF_Public) UBoolProperty(CPP_PROPERTY(NoHUD), TEXT("Display"), CPF_Config);
    new(Class, TEXT("NoDistort"), RF_Public) UBoolProperty(CPP_PROPERTY(NoDistort), TEXT("Display"), CPF_Config);
}
