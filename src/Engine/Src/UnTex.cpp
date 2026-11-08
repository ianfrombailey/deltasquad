#include "EngineClasses.h"
#include "UnProfile.h"
#include "UnEngineGlobals.h"
#include "UnMovie.h"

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
        if (FBaseTexture* Resource = GetRenderInterface())
            Resource->FRenderResource::Serialize(Ar);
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

// 0x0007c0ca. each viewport's renderer lets go of what it cached. AllowPrecache is not used.
void UClient::Flush(UBOOL AllowPrecache)
{
    for (INT i = 0; i < Viewports.Num(); i++)
    {
        if (Viewports[i]->RenDev)
            Viewports[i]->RenDev->Flush(Viewports[i]);
    }
}

// 0x0007c10b
void UClient::UpdateGamma()
{
    for (INT i = 0; i < Viewports.Num(); i++)
    {
        if (Viewports[i]->RenDev)
            Viewports[i]->RenDev->UpdateGamma(Viewports[i]);
    }
}

// 0x0007c14a
void UClient::RestoreGamma()
{
    for (INT i = 0; i < Viewports.Num(); i++)
    {
        if (Viewports[i]->RenDev)
            Viewports[i]->RenDev->RestoreGamma();
    }
}

UBOOL UClient::Exec(const TCHAR* Cmd, FOutputDevice& Ar)
{
    if (ParseCommand(&Cmd, TEXT("GAMMA")))
    {
        // + steps up and wraps, a number is clamped, nothing resets
        if (*Cmd == '+')
            Gamma = Gamma < 2.4f ? Gamma + 0.1f : 0.5f;
        else if (*Cmd)
            Gamma = Clamp(appAtof(Cmd), 0.5f, 2.5f);
        else
            Gamma = 1.f;
        Engine->UpdateGamma();
        SaveConfig();
        if (Viewports.Num() && Viewports[0]->Actor)
            Viewports[0]->Actor->eventClientMessage(FString(*FString::Printf(TEXT("Gamma %1.1f"), Gamma)), NAME_None);
        return 1;
    }
    if (ParseCommand(&Cmd, TEXT("PROFILE")) && GProfileManager)
        return GProfileManager->Exec(Cmd, Ar);
    return 0;
}

void UClient::ReleaseAllPadButtons()
{
    if (!Engine)
        return;
    for (INT v = 0; v < Viewports.Num(); v++)
    {
        UViewport* Viewport = Viewports[v];
        for (INT i = 0; i < 255; i++)
        {
            if (Viewport->Input->KeyDown(i))
                Engine->InputEvent(Viewport, i, 5, 0.f);
            // the pad and mouse axes, cleared once per key on the xbox
            Viewport->Input->DirectAxis(0xf0, 0.f, 0.f);
            Viewport->Input->DirectAxis(0xf1, 0.f, 0.f);
            Viewport->Input->DirectAxis(0xf2, 0.f, 0.f);
            Viewport->Input->DirectAxis(0xf3, 0.f, 0.f);
            Viewport->Input->DirectAxis(0xe8, 0.f, 0.f);
            Viewport->Input->DirectAxis(0xe9, 0.f, 0.f);
        }
    }
}

// ---------------------------------------------------------------------------------------------- movies

// 0x000c81f4
void UMovie::execPause(FFrame& Stack, RESULT_DECL)
{
    P_GET_UBOOL(bPause);
    P_FINISH;
    if (FMovie)
        FMovie->Pause(bPause);
}

// 0x000c824e
void UMovie::execIsPaused(FFrame& Stack, RESULT_DECL)
{
    P_FINISH;
    if (FMovie)
        *(DWORD*)Result = FMovie->IsPaused();
}

// 0x000c8288
void UMovie::execStopNow(FFrame& Stack, RESULT_DECL)
{
    P_FINISH;
    if (FMovie)
        FMovie->StopNow();
}

// 0x000c82bc
void UMovie::execStopAtEnd(FFrame& Stack, RESULT_DECL)
{
    P_FINISH;
    if (FMovie)
        FMovie->StopAtEnd();
}

// 0x000c82f0
void UMovie::execIsPlaying(FFrame& Stack, RESULT_DECL)
{
    P_FINISH;
    if (FMovie)
        *(DWORD*)Result = FMovie->IsPlaying();
}

// 0x000c832a
void UMovie::execGetWidth(FFrame& Stack, RESULT_DECL)
{
    P_FINISH;
    if (FMovie)
        *(INT*)Result = FMovie->GetWidth();
}

// 0x000c8364
void UMovie::execGetHeight(FFrame& Stack, RESULT_DECL)
{
    P_FINISH;
    if (FMovie)
        *(INT*)Result = FMovie->GetHeight();
}

void UTexture::Clear(DWORD Color)
{
    if (Format != 5)
        return;
    DWORD* Data = reinterpret_cast<DWORD*>(Mips[0].DataArray.GetData());
    for (INT i = 0; i < USize * VSize; i++)
        Data[i] = Color;
}

void UTexture::Init(INT InUSize, INT InVSize)
{
    USize = UClamp = InUSize;
    VSize = VClamp = InVSize;
    UBits = appCeilLogTwo(USize);
    VBits = appCeilLogTwo(VSize);
    Mips.Empty();
    const INT Texels = USize * VSize;
    INT Bytes = 0;
    switch (Format)
    {
    case 0: case 7: case 8: case 9: Bytes = Texels; break;
    case 1: case 5: case 13: case 15: Bytes = Texels * 4; break;
    case 2: case 10: case 12: case 14: Bytes = Texels * 2; break;
    case 3: Bytes = Texels / 2; break;
    case 4: Bytes = Texels * 3; break;
    }
    const INT Index = Mips.Add();
    FMipmap* Mip = new (&Mips[Index]) FMipmap();
    Mip->DataPtr = nullptr;
    Mip->UBits = UBits;
    Mip->VBits = VBits;
    Mip->USize = 1 << UBits;
    Mip->VSize = 1 << VBits;
    Mip->DataArray.Add(Bytes);
    memset(Mip->DataArray.GetData(), 0, Bytes);
}

void UTexture::ArithOp(UTexture* Source, INT Op)
{
    Source->Mips[0].DataArray.Load();
    if (Format != 5)
        return;
    DWORD* Dest = reinterpret_cast<DWORD*>(Mips[0].DataArray.GetData());
    const DWORD* Src = reinterpret_cast<const DWORD*>(Source->Mips[0].DataArray.GetData());
    const FLOAT StepU = static_cast<FLOAT>(Source->USize) / static_cast<FLOAT>(USize);
    const FLOAT StepV = static_cast<FLOAT>(Source->VSize) / static_cast<FLOAT>(VSize);
    for (INT y = 0; y < VSize; y++)
    {
        for (INT x = 0; x < USize; x++)
        {
            DWORD& Pixel = Dest[y * USize + x];
            const DWORD D = Pixel;
            DWORD S = 0;
            if (Source->Format == 5)
                S = Src[static_cast<INT>(y * StepV) * Source->USize + static_cast<INT>(x * StepU)];
            const DWORD Red = (S >> 16) & 0xff;
            const DWORD Alpha = S >> 24;
            switch (Op)
            {
            case 0: Pixel = S; break;
            case 1:
            {
                const DWORD Sum = D + S;
                Pixel = static_cast<INT>(Sum) > 0xff ? 0xff : Sum;
                break;
            }
            case 2:
            {
                const DWORD Difference = D - S;
                Pixel = static_cast<INT>(Difference) < 0 ? 0 : Difference;
                break;
            }
            case 3: Pixel = (S * D) / 0xff; break;
            case 4: Pixel = 0xff000000 | (Alpha << 16) | (Alpha << 8) | Alpha; break;
            case 5:
            {
                const INT Inverse = 0xff - static_cast<INT>(Alpha);
                const DWORD R = ((D >> 16) & 0xff) * Inverse / 0xff;
                const DWORD G = ((D >> 8) & 0xff) * Inverse / 0xff;
                const DWORD B = (D & 0xff) * Inverse / 0xff;
                Pixel = 0xff000000 | (R << 16) | (G << 8) | B;
                break;
            }
            case 6: Pixel = (D & 0xff00ffff) | (Red << 16); break;
            case 7: Pixel = (D & 0xffff00ff) | (Red << 8); break;
            case 8: Pixel = (D & 0xffffff00) | Red; break;
            case 9: Pixel = (D & 0x00ffffff) | (Red << 24); break;
            }
        }
    }
}

void UTexture::ConstantTimeTick()
{
    if (!AnimCurrent)
        AnimCurrent = this;
    AnimCurrent = AnimCurrent->AnimNext;
    if (!AnimCurrent)
        AnimCurrent = this;
}

void UTexture::Prime()
{
    while (PrimeCurrent < PrimeCount)
    {
        PrimeCurrent++;
        ConstantTimeTick();
    }
}

void UTexture::Tick(FLOAT DeltaSeconds)
{
    Prime();
    if (MaxFrameRate == 0.f)
    {
        ConstantTimeTick();
        return;
    }
    const auto FrameTime = [](FLOAT Rate)
    {
        FLOAT Clamped = 0.1f;
        if (Rate >= 0.1f)
            Clamped = Rate >= 100.f ? 100.f : Rate;
        return 1.f / Clamped;
    };
    const FLOAT MinTime = FrameTime(MaxFrameRate);
    const FLOAT MaxTime = FrameTime(MinFrameRate);
    Accumulator += DeltaSeconds;
    if (Accumulator < MinTime)
        return;
    if (Accumulator < MaxTime)
    {
        ConstantTimeTick();
        Accumulator = 0.f;
        return;
    }
    ConstantTimeTick();
    Accumulator -= MaxTime;
    if (Accumulator > MaxTime)
        Accumulator = MaxTime;
}

void UTexture::Update(DOUBLE Time)
{
    DOUBLE& LastTime = *reinterpret_cast<DOUBLE*>(__LastUpdateTime);
    if (LastTime < Time)
    {
        if (bRealtime)
            bRealtimeChanged = 1;
        Tick(static_cast<FLOAT>(Time - LastTime));
    }
    LastTime = Time;
}

UTexture* UTexture::Get(DOUBLE Time, UViewport* Viewport)
{
    Update(Time);
    return AnimCurrent ? AnimCurrent : this;
}

// ---------------------------------------------------------------------------------------------- movie textures

// 0x000c81b9
void FMovie::RenderToTexture(UTexture* Texture)
{
    RenderToRGBAArray(&Texture->Mips[0].DataArray[0]);
}

// 0x000c8161
void UMovieTexture::Destroy()
{
    delete Movie;
    Movie = nullptr;
    Super::Destroy();
}

// 0x000c8183
void UMovieTexture::PostEditChange()
{
    InitializeMovie();
}

// 0x000c83e1
void UMovieTexture::ConstantTimeTick()
{
    if (Movie && Movie->FMovie && Mips.Num())
    {
        bRealtimeChanged = 1;
        Movie->FMovie->RenderToTexture(this);
    }
    else
    {
        InitializeMovie();
    }
}

// 0x000c88e2
void UMovieTexture::InitializeMovie()
{
    if (!Movie)
    {
        Movie = static_cast<UMovie*>(StaticConstructObject(UMovie::StaticClass()));
        Movie->FMovie = nullptr;
    }
    if (Movie)
    {
        delete Movie->FMovie;
        Movie->FMovie = nullptr;

        const FString Extension = MovieFilename.Right(4).Caps();
        INT Codec = 4;
        if (Extension == TEXT(".BIK"))
        {
            Codec = 0;
        }
        else if (Extension == TEXT(".ROQ"))
        {
            Codec = 1;
        }
        else if (Extension == TEXT(".XMV"))
        {
            Codec = 2;
        }
        else if (Extension == TEXT(".AVI"))
        {
            // avi files shipped as xmv
            MovieFilename = MovieFilename.Left(MovieFilename.Len() - 4) + TEXT(".xmv");
            Codec = 2;
        }

        // the xbox keeps the first root in a global, 0x0045a7f0, set when the engine starts
        FString Path = FString(appBaseDir()) * TEXT("..\\") * TEXT("Movies") * *MovieFilename;
        if (GFileManager->FileSize(*Path) < 1)
            Path = FString(appBaseDir()) * TEXT("../Movies") * *MovieFilename;
        Movie->FMovie = GEngine->Client->Viewports[0]->RenDev->GetNewMovie(Codec, Path, 0, FrameRate, 1);
    }

    if (Movie && Movie->FMovie)
    {
        const INT Width = Movie->FMovie->GetWidth();
        const INT Height = Movie->FMovie->GetHeight();
        if ((Width & (Width - 1)) == 0 && (Height & (Height - 1)) == 0)
        {
            Init(Width, Height);
            Movie->FMovie->Play(1);
            ConstantTimeTick();
        }
        else
        {
            GLog->Logf(TEXT("Movie dimensions are not powers of two."));
            Init(0, 0);
        }
    }
}

// 0x000c8419
void UMovieTexture::execInitializeMovie(FFrame& Stack, RESULT_DECL)
{
    P_FINISH;
    InitializeMovie();
}
