// the port render device. the engine side of the backend, turning the game's draws into port::gfx calls.
#include <typeinfo>
#include "EngineClasses.h"
#include "UnRender.h"
#include "UnRenDev.h"
#include "UnEngineGlobals.h"
#include "UnCamera.h"
#include "UnPushBuffer.h"
#include "PortGfx.h"
#include "PortApp.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <regex>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <cstdarg>
#include "PortParallel.h"
#include <cctype>
#include <climits>
#include <vector>
#include "PortProfile.h"

extern bool GPortDecoColor;

using namespace port::gfx;

class UPortRenderDevice;
UViewport* LockedViewportOf(UPortRenderDevice* Device);
class FMovie;
FMovie* NewPortMovie(const FString& Filename, UBOOL bUseSound);

namespace {

// what a material comes to once it is flattened to one texture and one blend
struct FFlatMaterial
{
    FBaseTexture* Texture = nullptr;
    Blend BlendMode = Blend::Opaque;
    bool DepthWrite = true;
    bool DepthTest = true;
    bool TwoSided = false;
    bool bHasBlend = false;
    bool bIgnoreVertexColor = false;
    float AlphaRef = -1.f;
    INT ProjectorFB = -1;      // -1 when this is not a projector
    INT ProjectorBase = 0;
    FBaseTexture* Gradient = nullptr;
    bool bStaticProjector = false;
    bool bProjected = false;
    bool bBackfaces = false;
    FMatrix ProjectorMatrix;
    FMatrix GradientMatrix;
    float Tint[4] = {1.f, 1.f, 1.f, 1.f};
    float UV[6] = {1.f, 0.f, 0.f, 1.f, 0.f, 0.f};
    // the stream the base coordinates come from: a tex modifier's TexCoordSource below 8 picks it (0x0026d61c)
    BYTE UVSource = 0;
    BYTE UV2Source = 0; // the same for Texture2, which an xbox stage picks on its own
    FBaseTexture* Texture2 = nullptr;
    FBaseTexture* MaskTexture = nullptr;
    float UV2[6] = {1.f, 0.f, 0.f, 1.f, 0.f, 0.f};
    float MaskUV[6] = {1.f, 0.f, 0.f, 1.f, 0.f, 0.f};
    int CombineOp = -1;
    int AlphaOp = 0;
    bool InvertMask = false;
    float CombineScale = 1.f;
    FBaseTexture* Emissive = nullptr;
    FBaseTexture* EmissiveMask = nullptr;
    float EmissiveUV[6] = {1.f, 0.f, 0.f, 1.f, 0.f, 0.f};
    float EmissiveMaskUV[6] = {1.f, 0.f, 0.f, 1.f, 0.f, 0.f};
    FBaseTexture* Cube = nullptr;
    FBaseTexture* CubeMask = nullptr;
    float CubeMaskUV[6] = {1.f, 0.f, 0.f, 1.f, 0.f, 0.f};
    // the innermost env map's coordinate source (0 for none), and a 2d specular texture it maps
    INT EnvSource = 0;
    FBaseTexture* EnvTexture = nullptr;
    float EnvUV[6] = {1.f, 0.f, 0.f, 1.f, 0.f, 0.f};
    INT ParticleMode = 0;
    bool bUseGlobalColor = false;
    INT MaskSource = 0;
    float MaskConstant = 1.f;
    FBaseTexture* Detail = nullptr;
    float DetailUV[6] = {1.f, 0.f, 0.f, 1.f, 0.f, 0.f};
    FBaseTexture* Opacity = nullptr;
    float OpacityUV[6] = {1.f, 0.f, 0.f, 1.f, 0.f, 0.f};
    bool bIgnoreTextureAlpha = false;
    // the shader's opacity is the vertex colour: the alpha comes from the vertices, a static mesh's alpha stream included
    bool bVertexAlpha = false;
    // a terrain layer: coordinates from the world position through TerrainMatrix, its weight map in MaskTexture
    bool bTerrain = false;
    INT TerrainWeight = 0;
    FMatrix TerrainMatrix;
    // 0x002718e2: a shader's diffuse env map, its coordinate source, and the matrix that aims it along the actor's light
    FBaseTexture* DiffuseEnv = nullptr;
    INT DiffuseEnvSource = 0;
    bool bDiffuseEnvMatrix = false;
    FMatrix DiffuseEnvMatrix;
    INT DiffuseEnvOp = 0;
    // the bump stage before it: offsets at BumpUV, the bump matrix diagonal, and the luminance scale and offset
    FBaseTexture* Bump = nullptr;
    float BumpUV[6] = {1.f, 0.f, 0.f, 1.f, 0.f, 0.f};
    float BumpScale = 0.f;
    float LumaScale = 0.f, LumaOffset = 0.f;
    // its specular pass: the env map, how it is added, the luminance from the specular strengths, and the mask
    FBaseTexture* SpecEnv = nullptr;
    INT SpecEnvSource = 0;
    bool bSpecEnvMatrix = false;
    FMatrix SpecEnvMatrix;
    INT SpecOp = 0;
    float SpecBumpScale = 0.f;
    float SpecLumaScale = 0.f, SpecLumaOffset = 0.f;
    FBaseTexture* SpecMask = nullptr;
    float SpecMaskUV[6] = {1.f, 0.f, 0.f, 1.f, 0.f, 0.f};
    bool bSpecMaskFromBase = false;
    // 0x0027622c: a self illumination with no mask is drawn instead of the diffuse, unlit; a constant one is a colour
    bool bEmissiveColor = false;
    // a lit root combiner without LightBothMaterials keeps its mask's share unlit (mask, or Material1 for the mask ops)
    bool bMaskEmission = false;
    float EmissiveColor[3] = {0.f, 0.f, 0.f};
};

// 0x0025f022's d3d light for a slot: 0 none (a shader light), 1 point 1 / (a0 + a1 d + a2 d^2) within range,
// 2 directional scaled by 1.75, 3 the engine's own falloff (spot lights, not written)
// a d3d light: 1 point, 2 directional, 4 spot (cosines of half the inner and outer cone)
struct FLightFit { INT Type = 0; FLOAT A0 = 1.f, A1 = 0.f, A2 = 0.f, Range = 0.f, CosTheta = 1.f, CosPhi = 1.f; };

// level time for the texture modifiers of the material being flattened
FLOAT GFlattenTime = 0.f;
// the render interface's lod fades (xbox 0x9d94 and 0x9d98) for the material being flattened
FLOAT GFlattenDiffuseFade = 1.f;
FLOAT GFlattenSpecularFade = 1.f;

FLOAT CurrentLevelTime()
{
    UClient* Client = UTexture::__Client;
    if (!Client || !Client->Viewports.Num())
        return 0.f;
    UViewport* Viewport = Client->Viewports[0];
    return Viewport && Viewport->Actor && Viewport->Actor->Level ? Viewport->Actor->Level->TimeSeconds : 0.f;
}

// a modifier nearer the texture applies after the ones outside it
void ApplyUVMatrix(FFlatMaterial& Out, const FMatrix& M)
{
    float Result[6];
    for (INT Row = 0; Row < 3; Row++)
    {
        const float U = Out.UV[Row * 2];
        const float V = Out.UV[Row * 2 + 1];
        const float W = Row == 2 ? 1.f : 0.f;
        Result[Row * 2] = U * M.M[0][0] + V * M.M[1][0] + W * M.M[2][0];
        Result[Row * 2 + 1] = U * M.M[0][1] + V * M.M[1][1] + W * M.M[2][1];
    }
    memcpy(Out.UV, Result, sizeof(Out.UV));
}

// as 0x0026d37a
Blend FinalBlendMode(BYTE Mode, bool& DepthWrite)
{
    switch (Mode)
    {
    case 1: DepthWrite = false; return Blend::Modulate2X;
    case 2: DepthWrite = false; return Blend::Alpha;
    case 3: DepthWrite = false; return Blend::Premultiplied;
    case 4: DepthWrite = false; return Blend::Add;
    case 5: DepthWrite = false; return Blend::Darken;
    case 6: DepthWrite = false; return Blend::Screen;
    case 7: DepthWrite = false; return Blend::Invisible;
    case 8: DepthWrite = false; return Blend::AlphaAdd;
    default: return Blend::Opaque;
    }
}

bool FlattenShaderEnv(UShader* Shader, FFlatMaterial& Out, const float OuterUV[6], INT Depth);

// a host's picture in place of an xbox button icon (HUDTextures.Icons), as straight bgra
class FPortIconTexture : public FTexture
{
public:
    INT Width = 0, Height = 0;
    std::vector<BYTE> Pixels;

    FPortIconTexture() { CacheId = MakeCacheId(RRT_Texture); }
    INT GetWidth() override { return Width; }
    INT GetHeight() override { return Height; }
    INT GetFirstMip() override { return 0; }
    INT GetNumMips() override { return 1; }
    // TEXF_RGBA8
    BYTE GetFormat() override { return 5; }
    BYTE GetUClamp() override { return 1; }
    BYTE GetVClamp() override { return 1; }
    void* GetRawTextureData(INT MipIndex) override { return Pixels.data(); }
    UBOOL GetTextureData(INT MipIndex, void* Dest, INT DestStride, BYTE DestFormat, UBOOL ColoredMips, UBOOL UnloadMip) override
    {
        for (INT y = 0; y < Height; y++)
            memcpy(static_cast<BYTE*>(Dest) + y * DestStride, Pixels.data() + y * Width * 4, Width * 4);
        return 1;
    }
    void UnloadRawTextureData(INT MipIndex) override {}
    UTexture* GetUTexture() override { return nullptr; }
};

// the replacement for a material if it is one of the xbox's button icons and the host has a picture for it.
// looked up once per material; the name is kept so a freed material's address cannot hand its icon to another.
FBaseTexture* PortButtonIcon(UBitmapMaterial* Bitmap)
{
    static const char* const Folder = port::ButtonIconFolder();
    if (!Folder)
        return nullptr;
    struct FEntry
    {
        FName Name;
        FPortIconTexture* Icon;
    };
    static std::unordered_map<UBitmapMaterial*, FEntry> Known;
    static std::unordered_map<std::string, FPortIconTexture*> Loaded;
    auto Found = Known.find(Bitmap);
    if (Found != Known.end() && Found->second.Name == Bitmap->GetFName())
        return Found->second.Icon;
    FPortIconTexture* Icon = nullptr;
    UObject* Group = Bitmap->GetOuter();
    if (Group && Group->GetOuter() && !Group->GetOuter()->GetOuter() && !appStricmp(Group->GetName(), TEXT("Icons"))
        && !appStricmp(Group->GetOuter()->GetName(), TEXT("HUDTextures")))
    {
        const std::string Path = std::string(appBaseDir()) + "../PortSystem/Buttons/" + Folder + "/" + Bitmap->GetName() + ".bgra";
        auto Cached = Loaded.find(Path);
        if (Cached != Loaded.end())
            Icon = Cached->second;
        else
        {
            // through the file manager, which finds the vita's pictures in its package
            const INT FileBytes = GFileManager->FileSize(Path.c_str());
            if (FArchive* File = FileBytes >= 8 ? GFileManager->CreateFileReader(Path.c_str(), 0, GWarn) : nullptr)
            {
                uint32_t Size[2] = {};
                File->Serialize(Size, 8);
                if (Size[0] > 0 && Size[1] > 0 && Size[0] <= 1024 && Size[1] <= 1024 && FileBytes >= 8 + static_cast<INT>(Size[0] * Size[1] * 4))
                {
                    Icon = new FPortIconTexture;
                    Icon->Width = static_cast<INT>(Size[0]);
                    Icon->Height = static_cast<INT>(Size[1]);
                    Icon->Pixels.resize(static_cast<size_t>(Size[0]) * Size[1] * 4);
                    File->Serialize(Icon->Pixels.data(), static_cast<INT>(Icon->Pixels.size()));
                }
                delete File;
            }
            Loaded[Path] = Icon;
        }
    }
    Known[Bitmap] = { Bitmap->GetFName(), Icon };
    return Icon;
}

// the helmet texture for a pad key without one on the xbox (206 to 215), when the host has a picture for it. it is a
// blank texture beside the helmet's icons, named after the key, so PortButtonIcon swaps in the picture when drawn.
UTexture* PortKeyIcon(UHelmet* Helmet, INT Key)
{
    static const TCHAR* const Names[] = {TEXT("GameLTrig"), TEXT("GameRTrig"), TEXT("GameDUp"), TEXT("GameDDown"), TEXT("GameDLeft"),
        TEXT("GameDRight"), TEXT("GameStart"), TEXT("GameBack"), TEXT("GameLStick"), TEXT("GameRStick")};
    static const char* const Folder = port::ButtonIconFolder();
    static UTexture* Made[10] = {};
    static bool Tried[10] = {};
    UTexture* Template = Helmet ? Helmet->TexAButton : nullptr;
    if (!Folder || !Template || Key < 206 || Key > 215)
        return nullptr;
    const INT Index = Key - 206;
    if (!Tried[Index])
    {
        Tried[Index] = true;
        const std::string Path = std::string(appBaseDir()) + "../PortSystem/Buttons/" + Folder + "/" + Names[Index] + ".bgra";
        if (GFileManager->FileSize(Path.c_str()) >= 0)
        {
            // sized and blended as the a button, so the prompt lays it out the same
            UTexture* Icon = static_cast<UTexture*>(UObject::StaticConstructObject(UTexture::StaticClass(), Template->GetOuter(), FName(Names[Index]),
                RF_Transient));
            Icon->Format = 5;
            Icon->bMasked = Template->bMasked;
            Icon->bAlphaTexture = Template->bAlphaTexture;
            Icon->Init(Template->USize, Template->VSize);
            Icon->AddToRoot();
            Made[Index] = Icon;
        }
    }
    return Made[Index];
}

const TCHAR* PortKeyName(INT Key)
{
    return port::ButtonKeyName(Key);
}

const TCHAR* PortKeyNote(INT Key)
{
    const char* Note = port::ButtonIconNote(Key);
    if (!Note)
        return nullptr;
    TCHAR* Result = appStaticString1024();
    INT i = 0;
    for (; Note[i] && i < 1023; i++)
        Result[i] = static_cast<TCHAR>(Note[i]);
    Result[i] = 0;
    return Result;
}

struct FInstallPortKeys
{
    FInstallPortKeys()
    {
        GPortKeyIcon = PortKeyIcon;
        GPortKeyName = PortKeyName;
        GPortKeyNote = PortKeyNote;
        static FPortAimAssist Aim;
        if (port::AimAssist(Aim.ConeScale, Aim.Slowdown, Aim.PullRate, Aim.PullDegrees))
            GPortAimAssist = &Aim;
        GPortConsoleName = port::ConsoleName();
    }
} GInstallPortKeys;

// the index of the first class in Flatten's branch order that Class is or derives from, else -1; cached per class
INT FlattenKind(UClass* Class)
{
    static TMap<UClass*, INT> Cache;
    if (const INT* Found = Cache.Find(Class))
        return *Found;
    UClass* const Order[] = {UProjectorMaterial::StaticClass(), UProjectorMultiMaterial::StaticClass(), UTerrainMaterial::StaticClass(),
        UFinalBlend::StaticClass(), UMaterialSwitch::StaticClass(), UModifier::StaticClass(), UShader::StaticClass(), UCombiner::StaticClass(),
        UParticleMaterial::StaticClass(), UConstantColor::StaticClass(), UFadeColor::StaticClass(), UHsHologram::StaticClass(),
        UHardwareShaderWrapper::StaticClass(), UHardwareShader::StaticClass(), UBitmapMaterial::StaticClass()};
    INT Kind = -1;
    for (INT i = 0; i < ARRAY_COUNT(Order) && Kind < 0; i++)
        if (Class->IsChildOf(Order[i]))
            Kind = i;
    Cache.Set(Class, Kind);
    return Kind;
}

void Flatten(UMaterial* Material, FFlatMaterial& Out, INT Depth = 0);

// the diffuse texture and its tiling of the bumped world materials (HsBump*)
struct FHsBumpParts { UTexture* Diffuse = nullptr; FLOAT DiffScale = 1.f; };
static bool HsBumpParts(UMaterial* Material, FHsBumpParts& P)
{
    if (UHsBumpDiffSpec* S = Cast<UHsBumpDiffSpec>(Material))
        P = {S->DiffuseTexture, S->DiffUVScale};
    else if (UHsBumpDiffBlend* B = Cast<UHsBumpDiffBlend>(Material))
        P = {B->DiffuseTexture, B->DiffUVScale};
    else if (UHsBumpDiffBlendMask* M = Cast<UHsBumpDiffBlendMask>(Material))
        P = {M->DiffuseTexture, M->DiffUVScale};
    else if (UHsBumpDiffBlendMaskIllum* I = Cast<UHsBumpDiffBlendMaskIllum>(Material))
        P = {I->DiffuseTexture, I->DiffUVScale};
    else
        return false;
    if (!(P.DiffScale > 0.f))
        P.DiffScale = 1.f;
    return true;
}

// the texture a hardware shader wrapper shows when its program has no translation. the wrappers share one hardware shader, and only put their own
// textures into it for the moment SetupShaderWrapper draws: outside that, the shared shader's first texture is the stand-in its package was saved with
// (a placeholder, the same one on every rock, floor and pillar that uses it). the wrapper's own diffuse texture is what its program would have drawn
static UMaterial* WrapperDiffuse(UHardwareShaderWrapper* Wrapper)
{
    FHsBumpParts Parts;
    if (HsBumpParts(Wrapper, Parts))
        return Parts.Diffuse;
    if (UHsFalloff* Falloff = Cast<UHsFalloff>(Wrapper))
        return Falloff->DiffuseTexture;
    // any other wrapper names what stands in for it as its fallback when SetupShaderWrapper runs
    if (Wrapper->FallbackMaterial && Wrapper->FallbackMaterial != Wrapper && Cast<UBitmapMaterial>(Wrapper->FallbackMaterial))
        return Wrapper->FallbackMaterial;
    return nullptr;
}

void Flatten(UMaterial* Material, FFlatMaterial& Out, INT Depth)
{
    if (!Material || Depth > 16)
        return;
    // port: which branch below the material's class takes, found once per class in the same order as the casts
    const INT Kind = FlattenKind(Material->GetClass());
    // follows 0x00274399. the projected texture goes in Texture, and the base material in Texture2
    if (UProjectorMaterial* Projector = Kind == 0 ? static_cast<UProjectorMaterial*>(Material) : nullptr)
    {
        Flatten(Projector->Projected, Out, Depth + 1);
        Out.Texture2 = nullptr;
        Out.CombineOp = -1;
        Out.ProjectorFB = Projector->FrameBufferBlending;
        Out.ProjectorBase = Projector->BaseMaterialBlending;
        Out.bStaticProjector = Projector->bStaticProjector != 0;
        Out.bProjected = Projector->bProjected != 0;
        Out.bBackfaces = Projector->bProjectOnBackfaces != 0;
        Out.ProjectorMatrix = Projector->Matrix;
        Out.GradientMatrix = Projector->GradientMatrix;
        if (Projector->bGradient && Projector->Gradient)
            Out.Gradient = Projector->Gradient->GetRenderInterface();
        if (Projector->BaseMaterialBlending && Projector->BaseMaterial)
        {
            FFlatMaterial Base;
            Flatten(Projector->BaseMaterial, Base, Depth + 1);
            Out.Texture2 = Base.Texture;
            memcpy(Out.UV2, Base.UV, sizeof(Out.UV2));
        }
        Out.bHasBlend = true;
        Out.DepthWrite = false;
        Out.TwoSided = Projector->bTwoSided != 0;
        Out.AlphaRef = -1.f;
        Out.bIgnoreVertexColor = !Out.bStaticProjector;
        switch (Projector->FrameBufferBlending)
        {
        case 2: Out.BlendMode = Blend::Alpha; break;
        case 3: Out.BlendMode = Blend::Add; break;
        case 4: Out.BlendMode = Blend::Premultiplied; break;
        default: Out.BlendMode = Blend::Modulate2X; break;
        }
        return;
    }
    // the caller draws until the entries run out, so each set material consumes one. the xbox packs several per pass
    if (UProjectorMultiMaterial* Multi = Kind == 1 ? static_cast<UProjectorMultiMaterial*>(Material) : nullptr)
    {
        Out.bHasBlend = true;
        Out.DepthWrite = false;
        Out.AlphaRef = -1.f;
        if (Multi->RemainingEntries <= 0)
        {
            Out.BlendMode = Blend::Invisible;
            return;
        }
        const FProjectorRenderEntry& Entry = Multi->RenderEntries[Multi->RenderEntries.Num() - Multi->RemainingEntries];
        Multi->RemainingEntries--;
        Flatten(Entry.ProjectedTexture, Out, Depth + 1);
        Out.Texture2 = nullptr;
        Out.CombineOp = -1;
        Out.bHasBlend = true;
        Out.DepthWrite = false;
        Out.AlphaRef = -1.f;
        Out.ProjectorFB = Multi->FrameBufferBlending;
        Out.bProjected = Entry.Matrix.M[0][2] != 0.f || Entry.Matrix.M[1][2] != 0.f || Entry.Matrix.M[2][2] != 0.f || Entry.Matrix.M[3][2] != 0.f;
        Out.bBackfaces = Entry.bProjectOnBackfaces != 0;
        Out.ProjectorMatrix = Entry.Matrix;
        Out.bIgnoreVertexColor = true;
        switch (Multi->FrameBufferBlending)
        {
        case 2: Out.BlendMode = Blend::Alpha; break;
        case 3: Out.BlendMode = Blend::Add; break;
        case 4: Out.BlendMode = Blend::Premultiplied; break;
        default: Out.BlendMode = Blend::Modulate2X; break;
        }
        return;
    }
    // follows 0x00277cf1 with one layer a pass. methods 0 and 1 add each layer scaled by its weight over a first pass
    // that replaces; method 2 blends a transparent layer by its alpha map
    if (UTerrainMaterial* Terrain = Kind == 2 ? static_cast<UTerrainMaterial*>(Material) : nullptr)
    {
        if (!Terrain->Layers.Num())
            return;
        const FTerrainMaterialLayer& Layer = Terrain->Layers[0];
        Flatten(Layer.Texture, Out, Depth + 1);
        Out.Texture2 = nullptr;
        Out.CombineOp = -1;
        Out.bTerrain = true;
        Out.TerrainMatrix = Layer.TextureMatrix;
        Out.MaskTexture = Layer.AlphaWeight ? Layer.AlphaWeight->GetRenderInterface() : nullptr;
        Out.TerrainWeight = Terrain->RenderMethod == 2 ? 2 : 1;
        Out.bHasBlend = true;
        Out.AlphaRef = -1.f;
        if (Terrain->FirstPass)
        {
            Out.BlendMode = Blend::Opaque;
            Out.DepthWrite = true;
        }
        else
        {
            Out.BlendMode = Terrain->RenderMethod == 2 ? Blend::Alpha : Blend::Add;
            Out.DepthWrite = false;
        }
        return;
    }
    if (UFinalBlend* Final = Kind == 3 ? static_cast<UFinalBlend*>(Material) : nullptr)
    {
        bool Write = Final->ZWrite != 0;
        const Blend Mode = FinalBlendMode(Final->FrameBufferBlending, Write);
        Out.BlendMode = Mode;
        Out.bHasBlend = true;
        Out.DepthWrite = Final->ZWrite != 0;
        Out.DepthTest = Final->ZTest != 0;
        Out.TwoSided = Final->TwoSided != 0;
        if (Final->AlphaTest)
            Out.AlphaRef = Final->AlphaRef / 255.f;
        Flatten(Final->Material, Out, Depth + 1);
        // an occlusion test draws depth tested with no colour
        if (!Final->ColorWriteEnable)
        {
            Out.BlendMode = Blend::Invisible;
            Out.DepthWrite = false;
            Out.bHasBlend = true;
        }
    }
    else if (UMaterialSwitch* Switch = Kind == 4 ? static_cast<UMaterialSwitch*>(Material) : nullptr)
    {
        if (Switch->Current >= 0 && Switch->Current < Switch->Materials.Num())
            Flatten(Switch->Materials[Switch->Current], Out, Depth + 1);
    }
    else if (UModifier* Modifier = Kind == 5 ? static_cast<UModifier*>(Material) : nullptr)
    {
        // the modifier walk collects the colour as a constant factor, blended by its alpha when asked
        if (UColorModifier* ColorModifier = Cast<UColorModifier>(Modifier))
        {
            // over a combiner (the console screens) the colour is applied as a 2x modulate: a plain multiply left the hacked
            // console's teal screen about half as bright as the editor and the original game show it
            const float Gain = ColorModifier->Material && ColorModifier->Material->IsA(UCombiner::StaticClass()) ? 2.f : 1.f;
            Out.Tint[0] *= Gain * ColorModifier->Color.R / 255.f;
            Out.Tint[1] *= Gain * ColorModifier->Color.G / 255.f;
            Out.Tint[2] *= Gain * ColorModifier->Color.B / 255.f;
            Out.Tint[3] *= ColorModifier->Color.A / 255.f;
            if (ColorModifier->RenderTwoSided)
                Out.TwoSided = true;
            // over a combiner (the console screens) the flag only means the screen's own alpha is read; sorting it as a blend
            // showed the world through the glass wherever the console's own back faces were not behind it, so it stays opaque
            // unless the modifier itself is translucent
            const bool bOverCombiner = ColorModifier->Material && ColorModifier->Material->IsA(UCombiner::StaticClass());
            if (ColorModifier->AlphaBlend && !Out.bHasBlend && (!bOverCombiner || ColorModifier->Color.A < 255))
            {
                Out.BlendMode = Blend::Alpha;
                Out.DepthWrite = false;
                Out.bHasBlend = true;
            }
        }
        UTexModifier* TexModifier = Cast<UTexModifier>(Modifier);
        if (UTexEnvMap* EnvMap = Cast<UTexEnvMap>(TexModifier))
        {
            // GetMatrix sets the coordinate source; walking outside in, the one nearest the texture wins
            EnvMap->GetMatrix(GFlattenTime);
            Out.EnvSource = EnvMap->TexCoordSource;
        }
        else if (TexModifier)
        {
            if (FMatrix* Matrix = TexModifier->GetMatrix(GFlattenTime))
                ApplyUVMatrix(Out, *Matrix);
            // as with env maps, the modifier nearest the texture wins
            if (TexModifier->TexCoordSource < 8)
                Out.UVSource = TexModifier->TexCoordSource;
        }
        // a combiner wrapped only in modifiers (a colour modifier over the console screens) is still the top-level material, so
        // it keeps its emission mask; the child is a combiner so this cannot loop
        Flatten(Modifier->Material, Out, Kind == 5 && Modifier->Material && Modifier->Material->IsA(UCombiner::StaticClass()) ? Depth : Depth + 1);
    }
    else if (UShader* Shader = Kind == 6 ? static_cast<UShader*>(Material) : nullptr)
    {
        if (Shader->TwoSided)
            Out.TwoSided = true;
        if (!Out.bHasBlend)
        {
            switch (Shader->OutputBlending)
            {
            // as the end of 0x0027622c
            case 1: Out.AlphaRef = 127.f / 255.f; break;
            case 2: Out.BlendMode = Blend::Modulate2X; Out.DepthWrite = false; Out.bHasBlend = true; break;
            case 3: Out.BlendMode = Blend::Add; Out.DepthWrite = false; Out.bHasBlend = true; break;
            case 4: Out.BlendMode = Blend::Invisible; Out.DepthWrite = false; Out.bHasBlend = true; break;
            case 5: Out.BlendMode = Blend::Screen; Out.DepthWrite = false; Out.bHasBlend = true; break;
            case 6: Out.BlendMode = Blend::Darken; Out.DepthWrite = false; Out.bHasBlend = true; break;
            default:
                if (Shader->Opacity)
                {
                    Out.BlendMode = Blend::Alpha;
                    Out.DepthWrite = false;
                    Out.bHasBlend = true;
                }
                break;
            }
        }
        FFlatMaterial Emissive, EmissiveMask;
        memcpy(Emissive.UV, Out.UV, sizeof(Out.UV));
        memcpy(EmissiveMask.UV, Out.UV, sizeof(Out.UV));
        FFlatMaterial SpecularMask;
        memcpy(SpecularMask.UV, Out.UV, sizeof(Out.UV));
        FFlatMaterial OpacityFlat;
        memcpy(OpacityFlat.UV, Out.UV, sizeof(Out.UV));
        float OuterUV[6];
        memcpy(OuterUV, Out.UV, sizeof(OuterUV));
        const float OuterAlpha = Out.Tint[3];
        Flatten(Shader->Diffuse, Out, Depth + 1);
        // 0x0027622c: when the bump mapped env path takes the shader, its own specular handling is skipped
        const bool bShaderEnv = FlattenShaderEnv(Shader, Out, OuterUV, Depth);
        // 0x0027622c: an opacity other than the diffuse is a bitmap, a constant or the vertex colour
        if (Shader->Opacity && Shader->Opacity != Shader->Diffuse)
        {
            // the opacity replaces the diffuse's alpha: GEO_01C's sky haze is a constant colour with alpha 0 under vertex
            // alpha, and kept the colour's 0 it drew nothing
            Out.Tint[3] = OuterAlpha;
            if (Cast<UVertexColor>(Shader->Opacity))
            {
                Out.bIgnoreTextureAlpha = true;
                Out.bVertexAlpha = true;
            }
            else if (UConstantMaterial* Constant = Cast<UConstantMaterial>(Shader->Opacity))
            {
                Out.Tint[3] *= Constant->GetColor(GFlattenTime).A / 255.f;
                Out.bIgnoreTextureAlpha = true;
            }
            else
            {
                Flatten(Shader->Opacity, OpacityFlat, Depth + 1);
                if (OpacityFlat.Texture && OpacityFlat.Texture != Out.Texture)
                {
                    Out.Opacity = OpacityFlat.Texture;
                    memcpy(Out.OpacityUV, OpacityFlat.UV, sizeof(Out.OpacityUV));
                }
            }
        }
        if (Shader->Specular && !bShaderEnv)
        {
            FFlatMaterial Specular;
            Flatten(Shader->Specular, Specular, Depth + 1);
            if (Specular.Texture && Specular.Texture->GetCubemapInterface())
            {
                Flatten(Shader->SpecularityMask, SpecularMask, Depth + 1);
                Out.Cube = Specular.Texture;
                Out.CubeMask = SpecularMask.Texture;
                memcpy(Out.CubeMaskUV, SpecularMask.UV, sizeof(Out.CubeMaskUV));
                Out.EnvSource = Specular.EnvSource;
            }
            else if (Specular.Texture && Specular.EnvSource)
            {
                // a 2d texture under an env map: coordinates generated as 0x0026d61c sets them up
                Flatten(Shader->SpecularityMask, SpecularMask, Depth + 1);
                Out.EnvTexture = Specular.Texture;
                Out.EnvSource = Specular.EnvSource;
                memcpy(Out.EnvUV, Specular.UV, sizeof(Out.EnvUV));
                Out.CubeMask = SpecularMask.Texture;
                memcpy(Out.CubeMaskUV, SpecularMask.UV, sizeof(Out.CubeMaskUV));
            }
        }
        if (Shader->SelfIllumination)
        {
            Flatten(Shader->SelfIllumination, Emissive, Depth + 1);
            Flatten(Shader->SelfIlluminationMask, EmissiveMask, Depth + 1);
            Out.Emissive = Emissive.Texture;
            Out.EmissiveMask = EmissiveMask.Texture;
            if (!Emissive.Texture && !Shader->SelfIlluminationMask)
            {
                Out.bEmissiveColor = true;
                memcpy(Out.EmissiveColor, Emissive.Tint, sizeof(Out.EmissiveColor));
            }
            memcpy(Out.EmissiveUV, Emissive.UV, sizeof(Out.EmissiveUV));
            memcpy(Out.EmissiveMaskUV, EmissiveMask.UV, sizeof(Out.EmissiveMaskUV));
        }
    }
    else if (UCombiner* Combiner = Kind == 7 ? static_cast<UCombiner*>(Material) : nullptr)
    {
        // inputs inherit any modifier outside the combiner, so copy it before Material1 adds its own
        FFlatMaterial Second, Mask;
        memcpy(Second.UV, Out.UV, sizeof(Out.UV));
        Second.UVSource = Out.UVSource;
        memcpy(Mask.UV, Out.UV, sizeof(Out.UV));
        Flatten(Combiner->Material1 ? Combiner->Material1 : Combiner->Material2, Out, Depth + 1);
        if (Combiner->Material1 && Combiner->Material2)
        {
            Flatten(Combiner->Material2, Second, Depth + 1);
            // as 0x0027044f: a bitmap, the vertex colour, a constant, or with no mask the first input's alpha
            if (!Combiner->Mask)
                Out.MaskSource = 3;
            else if (Cast<UVertexColor>(Combiner->Mask))
                Out.MaskSource = 1;
            else if (UConstantMaterial* Constant = Cast<UConstantMaterial>(Combiner->Mask))
            {
                Out.MaskSource = 2;
                Out.MaskConstant = Constant->GetColor(GFlattenTime).A / 255.f;
            }
            else
                Flatten(Combiner->Mask, Mask, Depth + 1);
            Out.Texture2 = Second.Texture;
            Out.UV2Source = Second.UVSource;
            Out.MaskTexture = Mask.Texture;
            memcpy(Out.UV2, Second.UV, sizeof(Out.UV2));
            memcpy(Out.MaskUV, Mask.UV, sizeof(Out.MaskUV));
            Out.CombineOp = Combiner->CombineOperation;
            Out.AlphaOp = Combiner->AlphaOperation;
            Out.InvertMask = Combiner->InvertMask != 0;
            // only the multiply stage has the 2x and 4x forms
            Out.CombineScale = Combiner->CombineOperation != 2 ? 1.f : Combiner->Modulate4X ? 4.f : Combiner->Modulate2X ? 2.f : 1.f;
            // the mask's alpha keeps that much of the texture unlit. With no mask of its own it is the first input's alpha, which
            // is the illumination on kamino's panels, but under an alpha test (a leaf plate) it is only coverage, 1 across the
            // leaf, and left foliage fully unlit: so there the unmasked case does not count
            const bool bCoverageAlpha = Out.MaskSource == 3 && Out.AlphaRef >= 0.f;
            Out.bMaskEmission = Depth == 0 && !Combiner->LightBothMaterials && !bCoverageAlpha
                && (Combiner->Mask || Combiner->CombineOperation >= 5 || Combiner->AlphaOperation == 0 || Combiner->AlphaOperation == 5);
        }
    }
    else if (UParticleMaterial* Particle = Kind == 8 ? static_cast<UParticleMaterial*>(Material) : nullptr)
    {
        Out.bHasBlend = true;
        Out.TwoSided = Particle->RenderTwoSided != 0;
        Out.DepthTest = Particle->ZTest != 0;
        Out.DepthWrite = Particle->ZWrite != 0;
        if (Particle->AlphaTest)
            Out.AlphaRef = Particle->AlphaRef / 255.f;
        switch (Particle->ParticleBlending)
        {
        // as 0x0026dec1
        case 1: Out.BlendMode = Blend::Alpha; break;
        case 2: Out.BlendMode = Blend::Modulate2X; Out.ParticleMode = 1; break;
        case 3: Out.BlendMode = Blend::Add; break;
        case 4: Out.BlendMode = Blend::Premultiplied; break;
        case 5: Out.BlendMode = Blend::Darken; break;
        case 6: Out.BlendMode = Blend::Screen; break;
        default: Out.BlendMode = Blend::Opaque; break;
        }
        // blending between frames carries the fraction in the vertex alpha
        if (Particle->BlendBetweenSubdivisions)
            Out.ParticleMode = 2;
        Out.bUseGlobalColor = Particle->UseTFactor != 0;
        Flatten(Particle->BitmapMaterial, Out, Depth + 1);
    }
    else if (UConstantColor* Constant = Kind == 9 ? static_cast<UConstantColor*>(Material) : nullptr)
    {
        Out.Tint[0] = Constant->Color.R / 255.f;
        Out.Tint[1] = Constant->Color.G / 255.f;
        Out.Tint[2] = Constant->Color.B / 255.f;
        Out.Tint[3] = Constant->Color.A / 255.f;
    }
    else if (UFadeColor* Fade = Kind == 10 ? static_cast<UFadeColor*>(Material) : nullptr)
    {
        const FColor Color = Fade->GetColor(GFlattenTime);
        Out.Tint[0] = Color.R / 255.f;
        Out.Tint[1] = Color.G / 255.f;
        Out.Tint[2] = Color.B / 255.f;
        Out.Tint[3] = Color.A / 255.f;
    }
    else if (UHsHologram* Hologram = Kind == 11 ? static_cast<UHsHologram*>(Material) : nullptr)
    {
        // the hologram shader is not run yet: its diffuse texture, added in its colour
        Out.bIgnoreVertexColor = true;
        Out.BlendMode = Blend::Add;
        Out.bHasBlend = true;
        Out.DepthWrite = false;
        Out.TwoSided = true;
        if (!Hologram->UseMarkerColorInstead)
        {
            Out.Tint[0] = Hologram->HologramColor.R / 255.f;
            Out.Tint[1] = Hologram->HologramColor.G / 255.f;
            Out.Tint[2] = Hologram->HologramColor.B / 255.f;
        }
        Flatten(Hologram->DiffuseTexture, Out, Depth + 1);
    }
    else if (UHardwareShaderWrapper* Wrapper = Kind == 12 ? static_cast<UHardwareShaderWrapper*>(Material) : nullptr)
    {
        // the shared shader gives the blending and depth state; the texture is the wrapper's own (WrapperDiffuse), not the shared shader's placeholder.
        // the diffuse texture's tiling (HsBump's DiffUVScale) is put on where the material is set
        Flatten(Wrapper->ShaderImplementation, Out, Depth + 1);
        if (UMaterial* Diffuse = WrapperDiffuse(Wrapper))
        {
            FFlatMaterial Own;
            Flatten(Diffuse, Own, Depth + 1);
            if (Own.Texture)
            {
                Out.Texture = Own.Texture;
                memcpy(Out.UV, Own.UV, sizeof(Out.UV));
                Out.UVSource = Own.UVSource;
            }
        }
    }
    else if (UHardwareShader* Hardware = Kind == 13 ? static_cast<UHardwareShader*>(Material) : nullptr)
    {
        // the pixel shader is not run yet: its first texture stands in, and the vertex colour there is a shader constant
        Out.bIgnoreVertexColor = true;
        Out.DepthWrite = Hardware->ZWrite != 0;
        Out.DepthTest = Hardware->ZTest != 0;
        if (Hardware->AlphaBlending && !Out.bHasBlend)
        {
            Out.BlendMode = Blend::Alpha;
            Out.bHasBlend = true;
        }
        Flatten(Hardware->Textures[0], Out, Depth + 1);
    }
    else if (UBitmapMaterial* Bitmap = Kind == 14 ? static_cast<UBitmapMaterial*>(Material) : nullptr)
    {
        // as the xbox's 0x26ca5f: the material picks the bitmap for this moment, which also ticks movies and queues shadows
        if (UClient* Client = UTexture::__Client)
        {
            if (Client->Viewports.Num())
            {
                UViewport* Viewport = Client->Viewports[0];
                if (UBitmapMaterial* Current = Bitmap->Get(Viewport->LockTime, Viewport))
                    Bitmap = Current;
            }
        }
        Out.Texture = Bitmap->GetRenderInterface();
        if (FBaseTexture* Icon = PortButtonIcon(Bitmap))
            Out.Texture = Icon;
        // movie textures are linear on the xbox, so their coordinates come in texels
        if (Out.Texture && Out.Texture->GetFormat() == 13 && Out.Texture->GetWidth() > 0 && Out.Texture->GetHeight() > 0)
        {
            const float InvW = 1.f / static_cast<float>(Out.Texture->GetWidth());
            const float InvH = 1.f / static_cast<float>(Out.Texture->GetHeight());
            for (INT Row = 0; Row < 3; Row++)
            {
                Out.UV[Row * 2] *= InvW;
                Out.UV[Row * 2 + 1] *= InvH;
            }
        }
    }
}

// one pass of 0x002718e2: the env map for the pass (the shader's own, else the manager's static one, aimed along the
// actor's light), its coordinate source, and the bump stage before it. false when the pass has nothing to draw.
bool FlattenEnvPass(UShader* Shader, INT Pass, const float OuterUV[6], INT Depth, FFlatMaterial& Out)
{
    const bool bDiffusePass = Pass == 0 || Pass == 3;
    UMaterial* Own = bDiffusePass ? Shader->DiffuseEnvMap : Shader->Specular;
    UBitmapMaterial* BumpBitmap = Cast<UBitmapMaterial>(Shader->Bumpmap);
    FFlatMaterial Env;
    if (Own)
        Flatten(Own, Env, Depth + 1);
    if (!Env.Texture && !BumpBitmap)
        return false;

    // a tex env map brings its own coordinate source; anything else asks the manager for the aim and the static map
    const bool bTexEnvMap = Env.EnvSource != 0;
    FMatrix Aim;
    FMatrix* Transform = &Aim;
    BYTE bAim = 0;
    if (!bTexEnvMap)
    {
        UObject* Static = GCubemapManager->GetEnvmap(Pass, Shader, &Transform, &bAim);
        if (!Env.Texture)
        {
            if (UBitmapMaterial* StaticBitmap = Cast<UBitmapMaterial>(Static))
                Env.Texture = StaticBitmap->GetRenderInterface();
        }
    }
    if (!Env.Texture)
        return false;

    INT Source;
    if (bTexEnvMap)
        Source = Env.EnvSource;
    else if (Env.Texture->GetCubemapInterface())
        Source = 10;
    else
        Source = Pass == 0 ? 0x12 : Pass == 1 ? 0xe : Pass == 3 ? 0x14 : 0x15;

    // the bump stage: offsets from the stream's coordinates times BumpUVScale; the luminance from the pass's strengths
    const bool bBump = BumpBitmap && GFlattenDiffuseFade > 0.f;
    if (bBump)
    {
        Out.Bump = BumpBitmap->GetRenderInterface();
        for (INT i = 0; i < 6; i++)
            Out.BumpUV[i] = OuterUV[i] * Shader->BumpUVScale;
    }
    const FLOAT BumpScale = GCubemapManager->Unknown30 * Shader->BumpSize * (Pass == 0 ? GFlattenDiffuseFade : 1.f);
    if (bDiffusePass)
    {
        Out.DiffuseEnv = Env.Texture;
        Out.DiffuseEnvSource = Source;
        Out.bDiffuseEnvMatrix = bAim && Transform;
        Out.DiffuseEnvMatrix = Aim;
        Out.DiffuseEnvOp = 0;
        if (bBump)
        {
            Out.BumpScale = BumpScale;
            Out.LumaOffset = Shader->DiffuseStrength * (1.f / 255.f);
            Out.LumaScale = Shader->DiffuseMaskStrength * (1.f / 255.f);
        }
        return true;
    }

    Out.SpecEnv = Env.Texture;
    Out.SpecEnvSource = Source;
    Out.bSpecEnvMatrix = bAim && Transform;
    Out.SpecEnvMatrix = Aim;
    if (bBump)
    {
        Out.SpecBumpScale = BumpScale;
        Out.SpecLumaOffset = Shader->SpecularStrength * GFlattenSpecularFade * (1.f / 255.f);
        Out.SpecLumaScale = Shader->SpecularMaskStrength * GFlattenSpecularFade * (1.f / 255.f);
    }
    // with no mask it adds times the vertex lighting (multiply add), or plainly in the dark; a mask's alpha scales it
    if (!Shader->SpecularityMask)
        Out.SpecOp = (Pass == 4 || Shader->SpecularInTheDark) ? 1 : 0;
    else
    {
        Out.SpecOp = 2;
        if (Shader->SpecularityMask == Shader->Diffuse)
            Out.bSpecMaskFromBase = true;
        else
        {
            FFlatMaterial Mask;
            memcpy(Mask.UV, OuterUV, sizeof(Mask.UV));
            Flatten(Shader->SpecularityMask, Mask, Depth + 1);
            Out.SpecMask = Mask.Texture;
            memcpy(Out.SpecMaskUV, Mask.UV, sizeof(Out.SpecMaskUV));
        }
    }
    return true;
}

// 0x002718e2: with bump mapping on, a shader's diffuse env map multiplies the lit diffuse 2X and its specular env map
// is added. the combined types do the diffuse pass, then the specular one while the specular fade lasts and the
// bump mapping quality is at least 2. true when the shader was taken this way.
bool FlattenShaderEnv(UShader* Shader, FFlatMaterial& Out, const float OuterUV[6], INT Depth)
{
    if (!GCubemapManager || !(GCubemapManager->Unknown28 & 1))
        return false;
    const INT Type = Shader->BumpMapType;
    if (Type == 2 || Type == 5)
    {
        const INT DiffusePass = Type == 2 ? 0 : 3;
        if (!FlattenEnvPass(Shader, DiffusePass, OuterUV, Depth, Out))
            return false;
        const BYTE Quality = GEngine && GEngine->Client ? GEngine->Client->BumpmappingQuality : 0;
        if (GFlattenSpecularFade > 0.f && Quality >= 2)
            FlattenEnvPass(Shader, DiffusePass + 1, OuterUV, Depth, Out);
        return true;
    }
    return FlattenEnvPass(Shader, Type, OuterUV, Depth, Out);
}

// 0x0027256f: a texture's own flags count only when it is the whole material and nothing above set a blend
void ApplyTextureFlags(UMaterial* Material, FFlatMaterial& Out)
{
    if (Out.bHasBlend)
        return;
    while (UModifier* Modifier = Cast<UModifier>(Material))
        Material = Modifier->Material;
    UTexture* Texture = Cast<UTexture>(Material);
    if (!Texture)
        return;
    if (Texture->bMasked)
        Out.AlphaRef = 127.f / 255.f;
    else if (Texture->bAlphaTexture)
    {
        Out.BlendMode = Blend::Alpha;
        Out.DepthWrite = false;
    }
    if (Texture->bTwoSided)
        Out.TwoSided = true;
}

// the base texture under any modifiers, as 0x0026f7e4 walks them
UTexture* BaseTextureOf(UMaterial* Material)
{
    while (UModifier* Modifier = Cast<UModifier>(Material))
        Material = Modifier->Material;
    return Cast<UTexture>(Material);
}

// 0x0027622c and 0x0027256f: the shader's detail or else its base texture's, at coordinates scaled by the detail scale
void ResolveDetail(UMaterial* Material, FFlatMaterial& Out)
{
    UClient* Client = UTexture::__Client;
    if (!Client || !Client->Engine || !Client->Engine->GRenDev || !Client->Engine->GRenDev->DetailTextures)
        return;
    FFlatMaterial Flat;
    while (UModifier* Modifier = Cast<UModifier>(Material))
    {
        UTexModifier* TexModifier = Cast<UTexModifier>(Modifier);
        if (TexModifier && !Cast<UTexEnvMap>(TexModifier))
        {
            if (FMatrix* Matrix = TexModifier->GetMatrix(GFlattenTime))
                ApplyUVMatrix(Flat, *Matrix);
        }
        Material = Modifier->Material;
    }
    UMaterial* Detail = nullptr;
    FLOAT Scale = 1.f;
    if (UShader* Shader = Cast<UShader>(Material))
    {
        Detail = Shader->Detail;
        Scale = Shader->DetailScale;
        if (!Detail)
            Material = Shader->Diffuse;
    }
    if (!Detail)
    {
        UTexture* Base = BaseTextureOf(Material);
        if (!Base || !Base->Detail)
            return;
        Detail = Base->Detail;
        Scale = Base->DetailScale;
    }
    FMatrix ScaleMatrix = FMatrix::Identity;
    ScaleMatrix.M[0][0] = ScaleMatrix.M[1][1] = Scale;
    ApplyUVMatrix(Flat, ScaleMatrix);
    Flatten(Detail, Flat, 1);
    Out.Detail = Flat.Texture;
    memcpy(Out.DetailUV, Flat.UV, sizeof(Out.DetailUV));
}

// one stream's bytes and where each vertex function sits in them

struct FStreamView
{
    const BYTE* Data = nullptr;      // cpu bytes; a kept stream's are read only when the hardware shader path needs them
    FVertexStream* Source = nullptr; // the kept stream behind a view without cpu bytes
    INT Stride = 0;
    INT Offsets[16];
    BYTE Types[16];
    port::gfx::Stream Gpu;           // what the backend draws from
    std::vector<BYTE> Converted;     // a one draw copy with its packed normals unpacked
    // motion vectors: a skinned stream's vertex positions as they were in the frame before (three floats a vertex), null when it has none
    const float* PrevPositions = nullptr;
    INT PrevCount = 0;               // vertices in PrevPositions
    unsigned PrevSerial = 0;         // not 0: PrevPositions holds the same bytes as every other draw with this number
    // a skinned mesh the backend poses itself (SupportsGpuSkin): no cpu bytes, the backend gets SkinJob. LazyStream can still make the bytes.
    bool bGpuSkin = false;
    port::gfx::SkinJob SkinJob;
    FVertexStream* LazyStream = nullptr;

    FStreamView() { memset(Offsets, 0xff, sizeof(Offsets)); }
    bool PackedNormal() const { return Offsets[FVF_Normal] != -1 && Types[FVF_Normal] == CT_PackedNormal; }
    // the backend's copy holds a float normal: in place, or after the vertex when it was packed
    INT GpuNormal() const { return Offsets[FVF_Normal] == -1 ? -1 : Types[FVF_Normal] == CT_Float3 ? Offsets[FVF_Normal] : PackedNormal() ? Stride : -1; }
    INT GpuStride() const { return PackedNormal() ? Stride + 12 : Stride; }
};

// a stream as the backend reads it: packed normals are unpacked after each vertex, and the end is padded because
// coordinates are read wider than some streams give them
void GpuBytes(const BYTE* Data, INT Bytes, const FStreamView& View, std::vector<BYTE>& Out)
{
    if (!View.PackedNormal() || View.Stride <= 0)
    {
        Out.assign(Bytes + 16, 0);
        memcpy(Out.data(), Data, Bytes);
        return;
    }
    const INT Count = Bytes / View.Stride;
    const INT Stride = View.GpuStride();
    Out.assign(Count * Stride + 16, 0);
    for (INT i = 0; i < Count; i++)
    {
        BYTE* To = Out.data() + i * Stride;
        const BYTE* From = Data + i * View.Stride;
        memcpy(To, From, View.Stride);
        FPackedNormal Packed;
        memcpy(&Packed.Packed, From + View.Offsets[FVF_Normal], 4);
        const FVector N = Packed.Unpack();
        memcpy(To + View.Stride, &N, 12);
    }
}

void ReadLayout(FVertexStream* Stream, FStreamView& View)
{
    FVertexComponent Components[16];
    const INT Count = Stream->GetComponents(Components);
    INT Offset = 0;
    View.Stride = Stream->GetStride();
    for (INT i = 0; i < Count; i++)
    {
        const BYTE Function = Components[i].Function;
        if (Function < 16)
        {
            View.Offsets[Function] = Offset;
            View.Types[Function] = Components[i].Type;
        }
        switch (Components[i].Type)
        {
        case CT_Float4: Offset += 16; break;
        case CT_Float3: Offset += 12; break;
        case CT_Float2: Offset += 8; break;
        case CT_Float1: Offset += 4; break;
        default: Offset += 4; break;
        }
    }
}

struct FCachedBytes
{
    INT Revision = -1;
    std::vector<BYTE> Bytes;
};

struct FKeptBuffer
{
    INT Revision = -1;
    void* Buffer = nullptr;
};

struct FCachedTexture
{
    INT Revision = -1;
    void* Handle = nullptr;
    // a movie frame's size: the next frame of the same size is uploaded into the same texture
    INT MovieW = 0, MovieH = 0;
};

// a translated hardware shader, keyed by its vertex resource's cache id like the xbox driver's shader cache
struct FCachedHwProgram
{
    INT Revision = -1;
    void* Program = nullptr;
    // the stages the program was translated to sample as cubes
    unsigned CubeStages = 0;
};

}

class FPortRenderInterface : public FRenderInterface
{
public:
    explicit FPortRenderInterface(UPortRenderDevice* InDevice) : Device(InDevice) { Reset(); }

    void PushState(DWORD Flags) override
    {
        Stack.push_back(State);
        Stack.back().HwSave = -1;
    }
    void PopState(DWORD Flags) override
    {
        if (!Stack.empty())
        {
            State = Stack.back();
            Stack.pop_back();
            if (State.HwSave >= 0)
            {
                HwConstants = HwSaves[State.HwSave];
                HwSaves.resize(State.HwSave);
                State.HwSave = -1;
            }
            port::gfx::SetRenderTarget(State.Target);
            port::gfx::SetViewport(State.ViewX, State.ViewY, State.ViewW, State.ViewH);
        }
    }
    UBOOL SetRenderTarget(FRenderTarget* RenderTarget, UBOOL bOwnDepthBuffer) override;
    void SetViewport(INT X, INT Y, INT Width, INT Height) override
    {
        State.ViewX = X;
        State.ViewY = Y;
        State.ViewW = Width;
        State.ViewH = Height;
        port::gfx::SetViewport(X, Y, Width, Height);
    }
    void Clear(UBOOL UseColor, FColor Color, UBOOL UseDepth, FLOAT Depth, UBOOL UseStencil, DWORD Stencil) override
    {
        port::gfx::Clear(UseColor != 0, Color.R / 255.f, Color.G / 255.f, Color.B / 255.f, Color.A / 255.f, UseDepth != 0, Depth, UseStencil != 0, Stencil);
    }
    void SetCullMode(ECullMode CullMode) override { State.Cull = CullMode; }
    void SetAmbientLight(FColor Color) override { State.Ambient = Color; }
    void EnableLighting(UBOOL UseDynamic, UBOOL UseStatic, UBOOL Modulate2X, FBaseTexture* Lightmap, UBOOL LightingOnly,
        const FSphere& LitSphere, INT Unknown) override
    {
        State.bStaticLight = UseStatic != 0;
        State.bDynamicLight = UseDynamic != 0;
        State.NumLights = 0;
        State.bModulate2X = Modulate2X != 0;
        State.Lightmap = Lightmap;
        State.LitSphere = LitSphere;
    }
    void SetLight(INT LightIndex, FDynamicLight* Light, FLOAT Scale) override
    {
        if (LightIndex < 0 || LightIndex >= MaxLights)
            return;
        // as 0x0025f022 the light is read when it is set: callers free theirs before drawing (the deco layers' sun lights)
        if (Light)
        {
            State.LightCopies[LightIndex] = *Light;
            Light = &State.LightCopies[LightIndex];
        }
        State.Lights[LightIndex] = Light;
        // as 0x0025f022: under modulate 2x the light's diffuse is halved, since the pixel stage doubles it
        State.LightScales[LightIndex] = State.bModulate2X ? Scale * 0.5f : Scale;
        State.LightFits[LightIndex] = Light ? FitLight(Light) : FLightFit();
        State.NumLights = Max(State.NumLights, LightIndex + 1);
    }
    // 0x0025f022's light model: a point light's attenuation is fitted to twice the engine's linear falloff at the near
    // and far side of the lit sphere; effect 0x14, or no sphere, is quadratic to the radius; the sun is directional
    FLightFit FitLight(const FDynamicLight* Light) const
    {
        FLightFit Fit;
        const AActor* Actor = Light->Actor;
        const FLOAT R = Light->Radius, Inner = Light->InnerRadius;
        if (Actor && Actor->LightEffect == 0x13)
        {
            Fit.Type = 2;
            return Fit;
        }
        if ((Actor && Actor->LightEffect == 0x14) || State.LitSphere.W == -1.f)
        {
            Fit.Type = 1;
            Fit.A0 = Fit.A1 = 0.f;
            Fit.A2 = 8.f / (R * R);
            Fit.Range = R;
            return Fit;
        }
        // a cone makes a d3d spot: falloff 1, phi = 1.15 acos((1 - cone/256)^2), theta = phi / 20, then the point fit
        const UBOOL bSpot = Actor && Actor->LightCone;
        if (bSpot)
        {
            const FLOAT Edge = 1.f - Actor->LightCone * 0.00390625f;
            const FLOAT Phi = acosf(Edge * Edge) * 1.15f;
            Fit.CosPhi = cosf(Phi * 0.5f);
            Fit.CosTheta = cosf(Phi * 0.05f * 0.5f);
        }
        const auto Falloff = [&](FLOAT X)
        {
            if (R < X)
                return 0.f;
            return Clamp(1.f - (X - Inner) / (R - Inner), 0.f, 1.f) * 2.f;
        };
        const FVector Center(State.LitSphere.X, State.LitSphere.Y, State.LitSphere.Z);
        FLOAT Distance = (Center - Light->Position).Size();
        if (Distance <= 0.1f)
            Distance = 0.1f;
        FLOAT Far = R * 0.05f;
        if (Far <= State.LitSphere.W + Distance)
            Far = Min(State.LitSphere.W + Distance, R * 0.9f);
        FLOAT Near = R * 0.1f;
        if (Near <= Distance - State.LitSphere.W)
            Near = Min(Distance - State.LitSphere.W, R * 0.95f);
        const FLOAT AtNear = 1.f / Falloff(Near);
        const FLOAT AtFar = 1.f / Falloff(Far);
        Fit.Type = bSpot ? 4 : 1;
        if (Abs(AtNear - AtFar) >= 1e-8f)
        {
            Fit.A0 = Max(AtNear - ((AtFar - AtNear) / (Far - Near)) * Near, 0.01f);
            Fit.A1 = Max((AtNear - Fit.A0) / Near, 0.f);
        }
        else
        {
            Fit.A0 = AtNear;
            Fit.A1 = 0.f;
        }
        Fit.A2 = 0.f;
        Fit.Range = (256.f - Fit.A0) / Max(Fit.A1, 0.01f);
        // an unlit near side leaves an infinite attenuation: the light adds nothing
        if (!std::isfinite(Fit.A0) || !std::isfinite(Fit.Range))
            Fit.Type = 0;
        return Fit;
    }
    // as 0x0025b2e2: only the light is kept, the scale is ignored
    void SetShaderLight(INT LightIndex, FDynamicLight* Light, FLOAT Scale) override
    {
        if (LightIndex < 0 || LightIndex >= MaxLights)
            return;
        State.Lights[LightIndex] = Light;
        State.LightScales[LightIndex] = 1.f;
        // no d3d light is set, so fixed function lighting leaves it out
        State.LightFits[LightIndex] = FLightFit();
        State.NumLights = Max(State.NumLights, LightIndex + 1);
    }
    void SetDistanceFog(UBOOL Enable, FLOAT FogStart, FLOAT FogEnd, FColor Color) override
    {
        State.bFog = Enable != 0;
        State.FogStart = FogStart;
        State.FogEnd = FogEnd;
        State.FogColor = Color;
    }
    void SetGlobalColor(FColor Color) override { State.GlobalColor = Color; }
    void SetTransform(ETransformType Type, const FMatrix& Matrix) override
    {
#ifdef _WIN32
        TrackTransform(Type, Matrix);
#endif
        State.Transforms[Type] = Matrix;
    }
    FMatrix GetTransform(ETransformType Type) const override { return State.Transforms[Type]; }
    void SetMaterial(UMaterial* Material, FString* ErrorString, UMaterial** ErrorMaterial, INT* NumPasses) override
    {
        // as 0x002671f0: sequences and their children advance to the level time first
        UViewport* Viewport = LockedViewportOf(Device);
        if (Material && Viewport && Viewport->Actor)
            Material->CheckFallback()->PreSetMaterial(Viewport->Actor->Level->TimeSeconds);
        // dev aid: DELTASQUAD_MAT_LOG=<level seconds> logs every material set in the first frame past that time
        {
            static const char* MatLog = getenv("DELTASQUAD_MAT_LOG");
            static INT MatFrame = -1;
            if (MatLog && Material && (MatFrame == FrameIndex || (MatFrame < 0 && GFlattenTime >= atof(MatLog))))
            {
                MatFrame = FrameIndex;
                fprintf(stderr, "material %s (%s)", Material->GetPathName(), Material->GetClass()->GetName());
                for (UMaterial* Inner = Material; Inner && Inner->IsA(UModifier::StaticClass());)
                {
                    Inner = static_cast<UModifier*>(Inner)->Material;
                    fprintf(stderr, " > %s (%s)", Inner ? Inner->GetPathName() : "none", Inner ? Inner->GetClass()->GetName() : "");
                }
                fprintf(stderr, "\n");
            }
        }
        State.Material = FFlatMaterial();
        GFlattenTime = CurrentLevelTime();
        GFlattenDiffuseFade = DiffuseFade;
        GFlattenSpecularFade = SpecularFade;
        Flatten(Material, State.Material);
        ApplyTextureFlags(Material, State.Material);
        ResolveDetail(Material, State.Material);
        State.Hardware = nullptr;
        State.HwProgram = nullptr;
        if (UHardwareShaderWrapper* Wrapper = Cast<UHardwareShaderWrapper>(Material))
        {
            Wrapper->SetupShaderWrapper(this);
            if (!State.Hardware && Wrapper->ShaderImplementation)
                SetHardwareShaderMaterial(Wrapper->ShaderImplementation);
        }
        else if (UHardwareShader* Hardware = Cast<UHardwareShader>(Material))
            SetHardwareShaderMaterial(Hardware);
        // a bumped material whose program could not be translated is drawn as a plain one: its diffuse texture at its own tiling, with the mesh's baked
        // light (the program lit the surface itself, so the flat material leaves the vertex colour out)
        if (State.Hardware && !State.HwProgram)
        {
            FHsBumpParts Parts;
            if (HsBumpParts(Material, Parts) && Parts.Diffuse)
            {
                State.Material.UV[0] *= Parts.DiffScale;
                State.Material.UV[3] *= Parts.DiffScale;
                State.Material.bIgnoreVertexColor = false;
            }
        }
        if (Logging() && Material)
        {
            if (UCombiner* C = Cast<UCombiner>(Material))
                fprintf(stderr, "comb %s op %d alpha %d m1 %s m2 %s mask %s\n", C->GetName(), C->CombineOperation, C->AlphaOperation,
                    C->Material1 ? C->Material1->GetName() : "-", C->Material2 ? C->Material2->GetName() : "-", C->Mask ? C->Mask->GetName() : "-");
            FBaseTexture* T = State.Material.Texture;
            fprintf(stderr, "mat %s.%s class %s tex format %d size %d mips %d/%d blend %d\n", Material->GetOuter()->GetName(), Material->GetName(), Material->GetClass()->GetName(),
                T ? T->GetFormat() : -1, T ? T->GetWidth() : 0, T ? T->GetFirstMip() : 0, T ? T->GetNumMips() : 0, static_cast<int>(State.Material.BlendMode));
        }
        // the mip data can only be read until the frame's ResetLoaders, so a precache has to upload now
        if (bPrecaching)
        {
            bool ClampU, ClampV;
            ResolveTexture(State.Material.Texture, ClampU, ClampV);
            ResolveTexture(State.Material.Texture2, ClampU, ClampV);
            ResolveTexture(State.Material.MaskTexture, ClampU, ClampV);
            ResolveTexture(State.Material.Emissive, ClampU, ClampV);
            ResolveTexture(State.Material.EmissiveMask, ClampU, ClampV);
            ResolveCubemap(State.Material.Cube);
            ResolveTexture(State.Material.CubeMask, ClampU, ClampV);
            if (State.Material.DiffuseEnv && State.Material.DiffuseEnv->GetCubemapInterface())
                ResolveCubemap(State.Material.DiffuseEnv);
            else
                ResolveTexture(State.Material.DiffuseEnv, ClampU, ClampV);
            ResolveTexture(State.Material.Bump, ClampU, ClampV);
            if (State.Material.SpecEnv && State.Material.SpecEnv->GetCubemapInterface())
                ResolveCubemap(State.Material.SpecEnv);
            else
                ResolveTexture(State.Material.SpecEnv, ClampU, ClampV);
            ResolveTexture(State.Material.SpecMask, ClampU, ClampV);
            ResolveTexture(State.Material.Gradient, ClampU, ClampV);
            if (State.HwProgram)
            {
                for (INT i = 0; i < 4; i++)
                    ResolveHwStage(i, ClampU, ClampV);
            }
        }
        if (NumPasses)
            *NumPasses = 1;
    }
    // wrappers change the shader, call this, and put the shader back, so the values have to be copied here
    UBOOL SetHardwareShaderMaterial(UHardwareShader* Material, FString* ErrorString = nullptr, UMaterial** ErrorMaterial = nullptr) override
    {
        State.Hardware = Material;
        State.HwProgram = Material ? GetHwProgram(Material).Program : nullptr;
        if (Material)
        {
            if (!Stack.empty() && Stack.back().HwSave < 0)
            {
                Stack.back().HwSave = static_cast<INT>(HwSaves.size());
                HwSaves.push_back(HwConstants);
            }
            memcpy(HwConstants.VS, Material->VSConstants, sizeof(HwConstants.VS));
            memcpy(HwConstants.PS, Material->PSConstants, sizeof(HwConstants.PS));
            memcpy(State.HwTextures, Material->Textures, sizeof(State.HwTextures));
            // as the plain bitmap path does: the material picks its bitmap for this moment, which steps animated textures
            if (UClient* Client = UTexture::__Client)
            {
                if (Client->Viewports.Num())
                {
                    UViewport* Viewport = Client->Viewports[0];
                    for (INT i = 0; i < 4; i++)
                    {
                        if (State.HwTextures[i])
                        {
                            if (UBitmapMaterial* Current = State.HwTextures[i]->Get(Viewport->LockTime, Viewport))
                                State.HwTextures[i] = Current;
                        }
                    }
                }
            }
            State.HwAlphaBlending = Material->AlphaBlending != 0;
            State.HwAlphaTest = Material->AlphaTest != 0;
            State.HwAlphaRef = Material->AlphaRef;
            State.HwSrcBlend = Material->SrcBlend;
            State.HwDestBlend = Material->DestBlend;
            // as 0x0027023d's caller: a proxy's bump size counts in texels, at most 8
            for (INT i = 0; i < 4; i++)
            {
                FLOAT Size = Material->BumpSettings[i].BumpSize;
                if (UProxyBitmapMaterial* Proxy = Cast<UProxyBitmapMaterial>(Material->Textures[i]))
                {
                    // port: the targets are as wide as the screen, so the xbox's 8 texel limit is scaled by the screen's width over 640
                    // (a fixed 8 texels is a much smaller part of a wide screen, which flattened the water ripple)
                    FLOAT Limit = 8.f;
                    if (GEngine && GEngine->Client && GEngine->Client->WindowedViewportX > 640.f)
                        Limit = 8.f * GEngine->Client->WindowedViewportX / 640.f;
                    Size = Min(Proxy->USize * Size, Limit);
                }
                State.HwBump[i] = Size;
            }
        }
        return 1;
    }
    void SetStencilOp(INT Test, DWORD Ref, DWORD Mask, INT FailOp, INT ZFailOp, INT PassOp, DWORD WriteMask) override
    {
        State.StencilTest = Test;
        State.StencilFail = FailOp;
        State.StencilZFail = ZFailOp;
        State.StencilPass = PassOp;
        State.StencilRef = Ref;
        State.StencilMask = Mask;
        State.StencilWriteMask = WriteMask;
    }
    void EnableStencil(UBOOL Enable) override {}
    void EnableDepth(UBOOL Enable) override { State.bDepth = Enable != 0; }
    void SetPrecacheMode(INT PrecacheMode) override { bPrecaching = PrecacheMode != 0; }
    void SetZBias(INT ZBias) override { State.ZBias = ZBias; }
    // as 0x002664b1 and 0x002664c2
    void SetLODDiffuseFade(FLOAT Distance) override { DiffuseFade = Distance; }
    void SetLODSpecularFade(FLOAT Distance) override { SpecularFade = Distance; }
    // the engine names a query only at its end, and the backend needs a slot at its start
    // d3d allows one occlusion query at a time. An actor drawn inside another's query (a squadmate's weapon, a rider)
    // is not queried itself: the outer query counts its pixels, and the inner one reports as visible.
    UBOOL BeginOcclusionQuery() override
    {
        if (!QueryStack.empty())
        {
            QueryStack.push_back(-1);
            return 1;
        }
        CurrentQuerySlot = NextQuerySlot;
        NextQuerySlot = (NextQuerySlot + 1) % port::gfx::MaxQueries;
        port::gfx::BeginQuery(CurrentQuerySlot);
        QueryStack.push_back(CurrentQuerySlot);
        return 1;
    }
    UBOOL EndOcclusionQuery(DWORD QueryNum) override
    {
        const INT Slot = QueryStack.empty() ? -1 : QueryStack.back();
        if (!QueryStack.empty())
            QueryStack.pop_back();
        if (Slot >= 0)
            port::gfx::EndQuery();
        if (QueryNum < port::gfx::MaxQueries)
            QuerySlots[QueryNum] = Slot;
        return 1;
    }
    UBOOL GetOcclusionQueryResults(DWORD QueryNum, DWORD& Pixels) override
    {
        // a query that was never issued has no slot
        if (QueryNum >= port::gfx::MaxQueries)
            return 1;
        // nested inside another actor's query: nothing was counted, so it counts as seen
        if (QuerySlots[QueryNum] < 0)
        {
            Pixels = 1;
            return 1;
        }
        unsigned Samples = 0;
        if (!port::gfx::QueryResult(QuerySlots[QueryNum], Samples))
            return 0;
        Pixels = Samples;
        return 1;
    }
    std::vector<INT> QueryStack;
    INT CurrentQuerySlot = 0;
    INT NextQuerySlot = 0;
    INT QuerySlots[port::gfx::MaxQueries] = {};
    INT SetVertexStreams(EVertexShader Shader, FVertexStream** Streams, INT NumStreams) override;
    INT SetDynamicStream(EVertexShader Shader, FVertexStream* Stream) override;
    INT SetIndexBuffer(FIndexBuffer* IndexBuffer, INT BaseIndex) override;
    INT SetDynamicIndexBuffer(FIndexBuffer* IndexBuffer, INT BaseIndex) override;
    void DrawPrimitive(EPrimitiveType PrimitiveType, INT FirstIndex, INT NumPrimitives, INT MinIndex, INT MaxIndex) override;
    INT SetUserStream(EVertexShader Shader, FVertexStream* Stream) override;
    UBOOL DrawPrimitiveUP(INT NumPrimitives, INT Stride, void* Data, EPrimitiveType PrimitiveType) override;
    DWORD* BeginPush(DWORD Size, UBOOL SetupMaterial, UBOOL ResetTexCoords) override;
    void EndPush(DWORD* Push) override;
    void SetupPushPasses(INT* Passes, UBOOL bSorted) override;
    // drops what the caches hold for a resource the engine is done with
    void FlushResource(QWORD CacheId);
    void FlushCaches();
    INT CullOverride = -1;
    INT UVSplit = 0; // FillGeometry's choice for VertexWork::UVSplit

    void Reset();
    // motion vectors: a new frame starts (what was drawn is now the frame before), and the engine names the actor it is drawing
    void StartMotionFrame();
    void NextLock();
    void SetMotionObject(const void* Object);
    void DropMotionHistory();
    static constexpr INT MaxLights = 16;
    bool Logging()
    {
        static const char* LogFrame = getenv("DELTASQUAD_GPU_LOG");
        return LogFrame && !bLogged && FrameIndex >= atoi(LogFrame) - 1;
    }
    bool bLogged = false;
    bool bPrecaching = false;
    INT FrameIndex = 0;
    INT DrawCalls = 0;

private:
    struct FState
    {
        FMatrix Transforms[3];
        // the same three as they were in the frame before, found when each was set (see TrackTransform), so a pop restores them with the others
        FMatrix PrevTransforms[3];
        FFlatMaterial Material;
        UHardwareShader* Hardware = nullptr;
        void* HwProgram = nullptr;
        INT ZBias = 0;
        // HwVS and HwPS live outside the state (HwConstants): they are most of its size, and push and pop copy it
        INT HwSave = -1;
        UBitmapMaterial* HwTextures[4] = {};
        FLOAT HwBump[4] = {};
        bool HwAlphaBlending = false, HwAlphaTest = false;
        BYTE HwAlphaRef = 0, HwSrcBlend = 0, HwDestBlend = 0;
        INT StencilTest = 8, StencilFail = 1, StencilZFail = 1, StencilPass = 1;
        DWORD StencilRef = 0, StencilMask = 0xff, StencilWriteMask = 0xff;
        static constexpr INT MaxLightsInState = 16;
        bool bDynamicLight = false;
        INT NumLights = 0;
        FDynamicLight* Lights[MaxLightsInState] = {};
        // fixed function lights point here: the state is only ever this one object, so a pop restores them too
        FDynamicLight LightCopies[MaxLightsInState];
        FLOAT LightScales[MaxLightsInState] = {};
        FLightFit LightFits[MaxLightsInState];
        FSphere LitSphere = FSphere(FVector(0.f, 0.f, 0.f), 0.f);
        FColor Ambient = FColor(0, 0, 0, 255);
        FColor GlobalColor = FColor(255, 255, 255, 255);
        bool bFog = false;
        FLOAT FogStart = 0.f, FogEnd = 0.f;
        FColor FogColor = FColor(0, 0, 0, 255);
        INT ViewX = 0, ViewY = 0, ViewW = 0, ViewH = 0;
        INT Cull = CM_None;
        bool bDepth = true;
        bool bStaticLight = false;
        bool bModulate2X = false;
        FBaseTexture* Lightmap = nullptr;
        void* Target = nullptr;
    };

    // ---- motion vectors ----
    // an object (an actor, named by the engine through GPortMotionObject) and the order its distinct local to world transforms are
    // set in: a skeletal mesh sets one for the body and one for each rigid bone part, always in the same order
    struct FMotionKey
    {
        const void* Object;
        INT Ordinal;
        bool operator==(const FMotionKey& Other) const { return Object == Other.Object && Ordinal == Other.Ordinal; }
    };
    struct FMotionKeyHash
    {
        size_t operator()(const FMotionKey& Key) const
        {
            return std::hash<const void*>()(Key.Object) * 0x9e3779b1u ^ static_cast<size_t>(Key.Ordinal) * 0x85ebca6bu;
        }
    };
    // a skinned mesh's vertex positions in the frame being drawn and the one before
    struct FSkinHistory
    {
        std::vector<float> Cur, Prev;
        INT Frame = -1;          // the motion frame Cur belongs to
        bool bPrevValid = false; // Prev is the frame before Frame's, for the same number of vertices
        unsigned PrevSerial = 0; // a new number each time Prev is replaced
        // the same for a mesh the backend poses from bones: this frame's and last frame's, sixteen floats a bone
        std::vector<float> BonesCur, BonesPrev;
        INT BoneFrame = -1;
        bool bBonesPrevValid = false;
    };
    static constexpr INT MaxCameraOrdinal = 64;
    static constexpr INT MaxLocks = 8;
    static constexpr INT ObjectOrdinalSpan = 4096;
    INT LockInFrame = 0; // the game locks more than once per frame: each lock's transforms are kept apart in the history
    void TrackTransform(ETransformType Type, const FMatrix& Matrix);
    void TrackSkin(FVertexStream* Stream, FStreamView& View);
    bool TryGpuSkin(FVertexStream* Stream, FStreamView& View);
    void MaterializeSkin(FStreamView& View);
    std::unordered_map<FMotionKey, FMatrix, FMotionKeyHash> ObjectPrev, ObjectCur;
    // the camera's world to camera (0) and camera to screen (1) in the order each was set: the world's, then the first person
    // weapon's if it has a projection of its own, and so on
    std::vector<FMatrix> CameraPrev[2], CameraCur[2];
    std::unordered_map<const void*, FSkinHistory> SkinHistory;
    const void* MotionObject = nullptr;
    bool bMotionObjectFresh = false; // the next local to world is the object's first, even when it equals the one held
    INT MotionOrdinal = 0;
    // DELTASQUAD_VELOCITY_LOG: what the actor tracking found, reported once a second
    struct FMotionStats
    {
        INT Frames = 0, Objects = 0, Matched = 0, Moving = 0, TooFar = 0, Skins = 0, SkinsMatched = 0;
        char LastMoving[64] = "none";
        double Start = 0.0;
    } MotionStats;
    INT CameraOrdinal[2] = {0, 0};
    bool bCameraCut = false;   // the camera jumped this frame: its history (and the temporal history) is dropped
    INT MotionFrame = 0;
    // previous positions of the hardware shader input rows being drawn: four floats a row, and the input register they replace
    std::vector<float> HwPrevRows;
    INT HwPrevRegister = -1;

    void SetStreams(FVertexStream** Streams, INT NumStreams, bool bDynamic);
    void SetTransient(FStreamView& View, const BYTE* Data, INT Bytes);
    void* KeptStream(FVertexStream* Stream, const FStreamView& View);
    void FillDrawState(port::gfx::DrawState& Draw);
    void FillGeometry(port::gfx::Geometry& G);
    void FillWork(port::gfx::VertexWork& W, const port::gfx::Geometry& G);
    void SubmitFixed(EPrimitiveType Type, INT NumPrimitives, port::gfx::Geometry& G, const BYTE* CpuIndices, INT CpuIndexSize);
    void SubmitHw(EPrimitiveType Type, INT NumPrimitives, const uint32_t* SourceIndices, INT VertexCount, void* KeptIndices16 = nullptr);
    void* HwKeptIndices32 = nullptr; // set by DrawPrimitive for a draw whose indices are the kept index buffer's own, read where they are
    INT HwKeptIndexFirst = 0;
    void DrawIndices(EPrimitiveType Type, INT NumPrimitives, std::vector<uint32_t>& Source, INT Base);
    void* ResolveTexture(FBaseTexture* Base, bool& ClampU, bool& ClampV);
    void* TargetHandle(FBaseTexture* Target);
    void* ResolveComposite(FBaseTexture* Base, FCompositeTexture* Composite);
    void* ResolveCubemap(FBaseTexture* Base);
    void* ResolveHwStage(INT Stage, bool& ClampU, bool& ClampV);
    const BYTE* CachedStream(FVertexStream* Stream);

    UPortRenderDevice* Device;
    FState State;
    // the hardware shader constants of State; a pushed state saves them only when they are written while it is the top
    // of the stack, and its pop puts them back, so a pop leaves the values the push saw
    struct FHwConstants
    {
        FSConstantsInfo VS[96];
        FSConstantsInfo PS[8];
    };
    FHwConstants HwConstants;
    std::vector<FHwConstants> HwSaves;
    FLOAT DiffuseFade = 1.f;
    FLOAT SpecularFade = 1.f;
    std::vector<FState> Stack;

    std::vector<FStreamView> Views;
    std::vector<std::vector<BYTE>> DynamicCopies;
    std::unordered_map<QWORD, FCachedBytes> StreamCache;
    std::unordered_map<QWORD, FCachedBytes> IndexCache;
    std::unordered_map<QWORD, FKeptBuffer> GpuStreams;
    std::unordered_map<QWORD, FKeptBuffer> GpuIndices;
    std::unordered_map<QWORD, FCachedTexture> TextureCache;
    // the last plain textures resolved, by object, in front of TextureCache; cleared when a texture is flushed
    struct FFastTexture
    {
        FBaseTexture* Base = nullptr;
        QWORD CacheId = 0;
        INT Revision = -1;
        void* Handle = nullptr;
        bool ClampU = false, ClampV = false;
    };
    FFastTexture FastTextures[1024];
    // engine objects come from a pool of 1 KB blocks, so their low address bits repeat: higher bits are mixed in, or
    // most textures shared a few slots and pushed each other out to the slow path
    static UPTRINT FastSlot(const void* Base)
    {
        const UPTRINT P = reinterpret_cast<UPTRINT>(Base);
        return ((P >> 4) ^ (P >> 10) ^ (P >> 16)) & 1023;
    }
    std::unordered_map<QWORD, FCachedHwProgram> HwPrograms;
    std::vector<float> HwInputs;
    INT HwInputsPerVertex = 0;
    const float* HwInputData = nullptr; // what the draw uses: HwInputs, or a cached copy
    void* HwInputBuffer = nullptr;      // the backend's kept copy of a cached one
    // a backend that draws hardware shaders from the streams gets which stream feeds each input register instead
    bool bHwDirect = false;
    port::gfx::HwInput HwDirectInputs[16];
    port::gfx::Stream HwDirectStreams[port::gfx::MaxStreams];
    INT HwDirectStreamCount = 0, HwDirectFirst = 0;
    // a direct draw's previous positions (a skinned mesh's, three floats a vertex) and the register they stand in for
    const float* HwDirectPrev = nullptr;
    INT HwDirectPrevCount = 0;
    unsigned HwDirectPrevSerial = 0;
    const port::gfx::SkinJob* HwDirectPrevSkin = nullptr; // or the same from a mesh the backend poses
    bool HwStreamInputs(INT First);
    // inputs built from kept streams only depend on these, so they are built once (a fifth of a frame on the vita)
    struct FHwInputsKey
    {
        UHardwareShader* Shader;
        FVertexStream* Sources[4];
        INT Revisions[4];
        INT First, Count;
        bool operator==(const FHwInputsKey& O) const { return memcmp(this, &O, sizeof(*this)) == 0; }
    };
    struct FHwInputsKeyHash
    {
        size_t operator()(const FHwInputsKey& K) const
        {
            size_t H = 1469598103934665603ull;
            const BYTE* Bytes = reinterpret_cast<const BYTE*>(&K);
            for (size_t i = 0; i < sizeof(K); i++)
                H = (H ^ Bytes[i]) * 1099511628211ull;
            return H;
        }
    };
    struct FHwInputsCache
    {
        std::vector<float> Inputs;
        void* Buffer = nullptr;
        INT LastFrame = 0;
    };
    std::unordered_map<FHwInputsKey, FHwInputsCache, FHwInputsKeyHash> HwInputsCache;
    size_t HwInputsCacheBytes = 0;
    INT HwInputsSweepFrame = 0;
    // the rows built for the last draw, with what they were built from; a skinned mesh drawn again with the same skin result
    // (a section at a time) needs no new rows
    struct FHwMemo
    {
        UHardwareShader* Shader;
        INT First, Count, Mapped, PerVertex, NumViews;
        unsigned Version[4];
        const void* Source[4];
        INT Revision[4];
        const void* Prev[4];
        INT PrevCount[4];
        INT Stride[4];
    };
    FHwMemo HwMemo;
    bool HwMemoValid = false;
    unsigned HwMemoStamp = 0, HwStampCounter = 0, HwInputsStamp = 0;
    INT HwMemoPrevRegister = -1;
    FCachedHwProgram& GetHwProgram(UHardwareShader* Shader);
    void BuildHwInputs(INT First, INT Count);
    void FillHwConstants(port::gfx::HwDrawState& Hw);
    std::unordered_map<QWORD, void*> RenderTargets;
    std::unordered_map<QWORD, std::pair<INT, INT>> RenderTargetSizes;

    const BYTE* Indices = nullptr;
    void* IndexGpu = nullptr; // the backend's copy of a kept index buffer
    // lowest and highest index of a draw from a kept index buffer, found once; dropped whenever any index buffer's contents change
    struct FIndexRange { const BYTE* Data; INT First; INT Count; uint32_t Lowest, Highest; };
    std::vector<FIndexRange> IndexRanges;
    INT IndexSize = 2;
    INT BaseVertex = 0;
    std::vector<BYTE> DynamicIndices;

    std::vector<uint32_t> Remapped;
    // a compiled push buffer read back once: its indices and the backend's kept copy of them, so a mesh draw does no
    // per draw index work. the engine says when a push buffer is freed (GPortPushBufferFreed), which drops its entry.
    struct FPushCache
    {
        bool bBuilt = false;
        std::vector<uint32_t> Indices;
        std::vector<_WORD> Narrow; // the indices as 16 bit when they fit
        void* Buffer = nullptr;
        // for hardware shader draws: the indices counted from the lowest one, and their kept 16 bit copy
        bool bRebased = false;
        INT Lowest = 0, Highest = -1;
        std::vector<uint32_t> Rebased;
        void* RebasedBuffer = nullptr;
    };
    std::unordered_map<const void*, FPushCache> PushCache;
public:
    void ForgetPushBuffer(const void* Data)
    {
        auto Found = PushCache.find(Data);
        if (Found == PushCache.end())
            return;
        if (Found->second.Buffer)
            port::gfx::DestroyBuffer(Found->second.Buffer);
        if (Found->second.RebasedBuffer)
            port::gfx::DestroyBuffer(Found->second.RebasedBuffer);
        PushCache.erase(Found);
    }
private:
    size_t DynamicUsed = 0; // DynamicCopies in use this draw; the rest keep their memory for the next
    std::vector<DWORD> PushWords;
    std::vector<BYTE> PushVertices;
    std::vector<uint32_t> PushIndices;

    friend class UPortRenderDevice;
};

// the interface whose push buffer cache hears about freed push buffers
FPortRenderInterface* GPushBufferOwner = nullptr;
void PortPushBufferFreed(const void* Data)
{
    if (GPushBufferOwner)
        GPushBufferOwner->ForgetPushBuffer(Data);
}

#ifdef _WIN32
// the engine's actor draws report themselves here (GPortMotionObject)
FPortRenderInterface* GMotionOwner = nullptr;
void PortSetMotionObject(const void* Object)
{
    if (GMotionOwner)
        GMotionOwner->SetMotionObject(Object);
}
#endif

class UPortRenderDevice : public URenderDevice
{
    DECLARE_CLASS(UPortRenderDevice, URenderDevice, 0x4, UObject)
public:
    // codec 2 is xmv
    FMovie* GetNewMovie(INT Codec, FString Filename, UBOOL UseSound, INT FrameRate, INT Unknown) override
    {
        if (Codec == 2)
            return NewPortMovie(Filename, UseSound);
        return URenderDevice::GetNewMovie(Codec, Filename, UseSound, FrameRate, Unknown);
    }
    FPortRenderInterface* RenderInterface = nullptr;
    FRenderCaps Caps;
    UViewport* LockedViewport = nullptr;
    UBOOL bOpen = 0;
    UBOOL bFrameOpen = 0;

    UPortRenderDevice()
    {
        RenderInterface = new FPortRenderInterface(this);
        GPushBufferOwner = RenderInterface;
        GPortPushBufferFreed = PortPushBufferFreed;
#ifdef _WIN32
        GMotionOwner = RenderInterface;
        GPortMotionObject = PortSetMotionObject;
#endif
        Caps.MaxSimultaneousTerrainLayers = 1;
        Caps.PixelShaderVersion = 0;
        Caps.HardwareTL = 1;
        Unknown4C = 1;
    }
    void Destroy() override
    {
        if (GPushBufferOwner == RenderInterface)
        {
            GPushBufferOwner = nullptr;
            GPortPushBufferFreed = nullptr;
        }
#ifdef _WIN32
        if (GMotionOwner == RenderInterface)
        {
            GMotionOwner = nullptr;
            GPortMotionObject = nullptr;
        }
#endif
        delete RenderInterface;
        RenderInterface = nullptr;
        Super::Destroy();
    }

    UBOOL Init() override
    {
        // the device takes texbem, so distort vision modes use their full shaders as on the xbox
        Unknown60 = 1;
        // particle updates may run on the backend's worker during the tick
        GPortParticleRun = port::gfx::RunJob;
        GPortParticleWait = port::gfx::WaitJobs;
        return 1;
    }
    UBOOL SetRes(UViewport* Viewport, INT NewX, INT NewY, UBOOL Fullscreen, INT ColorBytes, UBOOL bSaveSize) override
    {
        if (!bOpen)
        {
            port::gfx::Open(NewX, NewY);
            bOpen = 1;
        }
        else
            port::gfx::Resize(NewX, NewY);
        Viewport->ResizeViewport(0x10, NewX, NewY, 1);
        return 1;
    }
    void Exit(UViewport* Viewport) override {}
    // the engine flushes when it leaves a level; static meshes never flush their own streams, so their buffers go here
    void Flush(UViewport* Viewport) override
    {
        if (RenderInterface)
            RenderInterface->FlushCaches();
        port::gfx::ReleaseFreed();
#ifdef _WIN32
        // a new level has no history to blend with or measure motion against
        port::gfx::ResetTemporalHistory();
        if (RenderInterface)
            RenderInterface->DropMotionHistory();
#endif
    }
    void FlushResource(QWORD CacheId) override
    {
        // the exit purge destroys the device before the textures, and nothing clears GRenDev
        if (RenderInterface)
            RenderInterface->FlushResource(CacheId);
    }
    void UpdateGamma(UViewport* Viewport) override
    {
#ifdef _WIN32
        // the brightness option sets the client's gamma; the picture is shown with it
        if (GEngine && GEngine->Client)
            port::gfx::SetGamma(GEngine->Client->Gamma);
#endif
    }
    void RestoreGamma() override {}
    UBOOL VSyncEnabled() override { return 1; }
    void EnableVSync(UBOOL bEnable) override {}
    FRenderInterface* Lock(UViewport* Viewport, BYTE* HitData, INT* HitSize) override
    {
        LockedViewport = Viewport;
        RenderInterface->Reset();
#ifdef _WIN32
        // the game locks more than once per frame: what was drawn is the frame before only when this lock starts a new one
        if (!bFrameOpen)
            RenderInterface->StartMotionFrame();
        else
            RenderInterface->NextLock();
#endif
        // a split screen view draws into its own part of the window
        RenderInterface->SetViewport(Viewport->Unknown88, Viewport->Unknown8C, Viewport->SizeX, Viewport->SizeY);
        // the game locks more than once per frame, and only the last present ends it
        if (!bFrameOpen)
        {
            port::gfx::BeginFrame();
            bFrameOpen = 1;
        }
        return RenderInterface;
    }
    void Unlock(FRenderInterface* RI) override {}
    void Present(UViewport* Viewport) override
    {
        if (RenderInterface->Logging() && RenderInterface->DrawCalls)
        {
            fprintf(stderr, "frame %d calls %d\n", RenderInterface->FrameIndex, RenderInterface->DrawCalls);
            RenderInterface->bLogged = true;
        }
        RenderInterface->DrawCalls = 0;
        // a frame whose 2D mostly sits elsewhere than its own blocks put it stays hidden (widescreen re-anchoring)
        FCanvasUtil* CanvasUtil = Viewport && Viewport->Canvas ? Viewport->Canvas->pCanvasUtil : nullptr;
        port::gfx::EndFrame(!(CanvasUtil && CanvasUtil->PortTakeSkip()));
        bFrameOpen = 0;
    }
    void ReadPixels(UViewport* Viewport, FColor* Pixels) override {}
    void SetEmulationMode(INT Mode) override {}
    FRenderCaps* GetRenderCaps() override { return &Caps; }
    void TakeScreenshot(const TCHAR* Name, UViewport* Viewport, INT Width, INT Height) override {}
    UBOOL SupportsTextureFormat(BYTE Format) override { return 1; }
};

IMPLEMENT_CLASS(UPortRenderDevice, PortDrv)

UViewport* LockedViewportOf(UPortRenderDevice* Device)
{
    return Device ? Device->LockedViewport : nullptr;
}

void FPortRenderInterface::Reset()
{
    FrameIndex++;
    PortProfileFrameStart();
    {
        // a frame that took much longer than the usual, described, so a hiccup can be told from its line
        static char SpikeReport[8192];
        if (PortProfileSpikeReport(SpikeReport, sizeof(SpikeReport), [](int Index) -> const char* {
                if (Index < 0)
                    return -Index < MAX_NATIVES && GPortNativeNames[-Index] ? GPortNativeNames[-Index] : "?";
                FNameEntry* Entry = Index < FName::GetMaxNames() ? FName::GetEntry(Index) : nullptr;
                return Entry ? Entry->Name : "?";
            }))
        {
            if (FILE* ProfileFile = PortProfileOpen("ab", true))
            {
                fprintf(ProfileFile, "%s\n", SpikeReport);
                fclose(ProfileFile);
            }
            for (char* Line = strtok(SpikeReport, "\n"); Line; Line = strtok(nullptr, "\n"))
                GLog->Logf(TEXT("%s"), Line);
        }
    }
    // the sampling profiler's last few seconds, logged from the game thread
    char Report[8192];
    if (PortProfileLevel() >= 2 && PortProfileReport(Report, sizeof(Report)))
    {
        // one log line per thread
        // the game's own log only goes to the console on Windows, so the report is also kept in profile.log next to the game
        FILE* ProfileFile = PortProfileOpen("ab");
        if (ProfileFile)
            fprintf(ProfileFile, "--- frame %d ---\n%s\n", static_cast<int>(FrameIndex), Report);
        for (char* Line = strtok(Report, "\n"); Line; Line = strtok(nullptr, "\n"))
            GLog->Logf(TEXT("%s"), Line);
        if (ProfileFile)
            fclose(ProfileFile);
    }
    // every 30 s, who the game thread's time in the tagged zones went to
    static char TagReport[16384];
    if (PortProfileLevel() >= 2 && PortProfileTagReport(TagReport, sizeof(TagReport), [](int Index) -> const char* {
            // a script native's tag is minus its index
            if (Index < 0)
                return -Index < MAX_NATIVES && GPortNativeNames[-Index] ? GPortNativeNames[-Index] : "?";
            FNameEntry* Entry = Index < FName::GetMaxNames() ? FName::GetEntry(Index) : nullptr;
            return Entry ? Entry->Name : "?";
        }))
    {
        if (FILE* ProfileFile = PortProfileOpen("ab"))
        {
            fprintf(ProfileFile, "--- tags, frame %d ---\n%s\n", static_cast<int>(FrameIndex), TagReport);
            fclose(ProfileFile);
        }
        for (char* Line = strtok(TagReport, "\n"); Line; Line = strtok(nullptr, "\n"))
            GLog->Logf(TEXT("%s"), Line);
    }
    bPrecaching = false;
    State = FState();
    State.Transforms[0] = State.Transforms[1] = State.Transforms[2] = FMatrix::Identity;
    State.PrevTransforms[0] = State.PrevTransforms[1] = State.PrevTransforms[2] = FMatrix::Identity;
    // each lock draws its scenes in the same order every frame, so the transforms are counted again from the first
    MotionObject = nullptr;
    bMotionObjectFresh = false;
    MotionOrdinal = 0;
    CameraOrdinal[0] = CameraOrdinal[1] = 0;
    Stack.clear();
    HwSaves.clear();
    Views.clear();
    Indices = nullptr;
    IndexGpu = nullptr;
}

// ---- motion vectors ----
// what the backend needs for a velocity image is where each thing drawn was in the frame before. the engine says which actor it is
// drawing (GPortMotionObject), and the transforms it sets while it does are matched with the ones that actor set last frame, by
// the order they come in. a draw's previous matrix is then last frame's local to world with last frame's camera. world geometry
// (no actor) has no local to world of its own, so it only moves with the camera.

void FPortRenderInterface::StartMotionFrame()
{
    {
        static const bool bLog = getenv("DELTASQUAD_VELOCITY_LOG") && getenv("DELTASQUAD_VELOCITY_LOG")[0] == '1';
        if (bLog)
        {
            MotionStats.Frames++;
            const double Now = appSeconds();
            if (MotionStats.Start == 0.0)
                MotionStats.Start = Now;
            if (Now - MotionStats.Start >= 1.0)
            {
                char Text[512];
                snprintf(Text, sizeof(Text), "motion log: %d frames, per frame: %.1f actor transforms, %.1f matched last frame, %.1f moved, %.1f too far, %.1f skins, %.1f skins matched; last mover %s\n",
                    MotionStats.Frames, MotionStats.Objects / (float)MotionStats.Frames, MotionStats.Matched / (float)MotionStats.Frames,
                    MotionStats.Moving / (float)MotionStats.Frames, MotionStats.TooFar / (float)MotionStats.Frames,
                    MotionStats.Skins / (float)MotionStats.Frames, MotionStats.SkinsMatched / (float)MotionStats.Frames, MotionStats.LastMoving);
                fputs(Text, stderr);
                fflush(stderr);
                // also in a file, since a console window is easy to lose
                if (FILE* File = fopen("velocity.log", "ab"))
                {
                    fputs(Text, File);
                    fclose(File);
                }
                MotionStats.Frames = MotionStats.Objects = MotionStats.Matched = MotionStats.Moving = MotionStats.TooFar = MotionStats.Skins = MotionStats.SkinsMatched = 0;
                MotionStats.Start = Now;
            }
        }
    }
    MotionFrame++;
    bCameraCut = false;
    LockInFrame = -1;
    NextLock();
    ObjectPrev.swap(ObjectCur);
    ObjectCur.clear();
    for (INT i = 0; i < 2; i++)
    {
        CameraPrev[i].swap(CameraCur[i]);
        CameraCur[i].clear();
    }
    // a pose is dropped when its mesh has not been drawn for a while
    if (MotionFrame % 600 == 0)
    {
        for (auto It = SkinHistory.begin(); It != SkinHistory.end();)
        {
            if (MotionFrame - It->second.Frame > 600 && MotionFrame - It->second.BoneFrame > 600)
                It = SkinHistory.erase(It);
            else
                ++It;
        }
    }
}

// a lock after the first in a frame (the 2D over the world, say) sets transforms of its own. they are counted from where the lock before
// left off in the history, so they do not take the place of the world's camera there
void FPortRenderInterface::NextLock()
{
    if (LockInFrame < MaxLocks - 1)
        LockInFrame++;
    CameraOrdinal[0] = CameraOrdinal[1] = LockInFrame * MaxCameraOrdinal;
    MotionOrdinal = LockInFrame * ObjectOrdinalSpan;
}

void FPortRenderInterface::DropMotionHistory()
{
    ObjectPrev.clear();
    ObjectCur.clear();
    SkinHistory.clear();
    for (INT i = 0; i < 2; i++)
    {
        CameraPrev[i].clear();
        CameraCur[i].clear();
    }
}

void FPortRenderInterface::SetMotionObject(const void* Object)
{
    MotionObject = Object;
    MotionOrdinal = LockInFrame * ObjectOrdinalSpan;
    bMotionObjectFresh = Object != nullptr;
}

namespace {

// where a world to camera matrix puts the camera, and which way it looks (the engine's matrices are for row vectors)
void CameraPose(const FMatrix& M, FLOAT Pos[3], FLOAT Forward[3])
{
    for (INT j = 0; j < 3; j++)
    {
        Pos[j] = -(M.M[3][0] * M.M[j][0] + M.M[3][1] * M.M[j][1] + M.M[3][2] * M.M[j][2]);
        Forward[j] = M.M[j][2];
    }
}

// a part that moved this far (in unreal units) in one frame was most likely put somewhere else, or matched to a different part, and has no
// motion to speak of. a camera that moved this far, or turned more than a quarter turn, was cut
constexpr FLOAT MaxObjectStep = 2048.f;
constexpr FLOAT MaxCameraStep = 400.f;

FLOAT TranslationDistance(const FMatrix& A, const FMatrix& B)
{
    const FLOAT X = A.M[3][0] - B.M[3][0], Y = A.M[3][1] - B.M[3][1], Z = A.M[3][2] - B.M[3][2];
    return appSqrt(X * X + Y * Y + Z * Z);
}

}

void FPortRenderInterface::TrackTransform(ETransformType Type, const FMatrix& Matrix)
{
    if (Type < TT_LocalToWorld || Type > TT_CameraToScreen)
        return;
    const bool bSame = memcmp(&State.Transforms[Type], &Matrix, sizeof(FMatrix)) == 0;
    if (Type == TT_LocalToWorld)
    {
        if (bSame && !bMotionObjectFresh)
            return;
        bMotionObjectFresh = false;
        if (!MotionObject)
        {
            State.PrevTransforms[TT_LocalToWorld] = Matrix;
            return;
        }
        const FMotionKey Key = {MotionObject, MotionOrdinal++};
        auto Found = ObjectPrev.find(Key);
        const bool bUsable = Found != ObjectPrev.end() && TranslationDistance(Found->second, Matrix) < MaxObjectStep;
        MotionStats.Objects++;
        if (Found != ObjectPrev.end())
        {
            MotionStats.Matched++;
            if (!bUsable)
                MotionStats.TooFar++;
            else if (memcmp(&Found->second, &Matrix, sizeof(FMatrix)) != 0)
            {
                MotionStats.Moving++;
                if (const AActor* Moving = static_cast<const AActor*>(MotionObject))
                    appStrncpy(MotionStats.LastMoving, Moving->GetClass()->GetName(), sizeof(MotionStats.LastMoving));
            }
        }
        State.PrevTransforms[TT_LocalToWorld] = bUsable ? Found->second : Matrix;
        ObjectCur[Key] = Matrix;
        return;
    }
    if (bSame)
        return;
    const INT Slot = Type - TT_WorldToCamera;
    const INT At = CameraOrdinal[Slot]++;
    if (At >= (LockInFrame + 1) * MaxCameraOrdinal)
    {
        State.PrevTransforms[Type] = Matrix;
        return;
    }
    const std::vector<FMatrix>& Prev = CameraPrev[Slot];
    if (Type == TT_WorldToCamera && At == 0 && !Prev.empty() && !bCameraCut)
    {
        FLOAT PosA[3], FwdA[3], PosB[3], FwdB[3];
        CameraPose(Prev[0], PosA, FwdA);
        CameraPose(Matrix, PosB, FwdB);
        const FLOAT Dx = PosA[0] - PosB[0], Dy = PosA[1] - PosB[1], Dz = PosA[2] - PosB[2];
        const FLOAT Turn = FwdA[0] * FwdB[0] + FwdA[1] * FwdB[1] + FwdA[2] * FwdB[2];
        if (Dx * Dx + Dy * Dy + Dz * Dz > MaxCameraStep * MaxCameraStep || Turn < 0.f)
        {
            bCameraCut = true;
            port::gfx::ResetTemporalHistory();
        }
    }
    State.PrevTransforms[Type] = !bCameraCut && At < static_cast<INT>(Prev.size()) ? Prev[At] : Matrix;
    std::vector<FMatrix>& Cur = CameraCur[Slot];
    if (static_cast<INT>(Cur.size()) <= At)
        Cur.resize(At + 1, Matrix);
    Cur[At] = Matrix;
}

// a skinned stream's positions: last frame's, found by the instance that poses them, and this frame's put away for the next
void FPortRenderInterface::TrackSkin(FVertexStream* Stream, FStreamView& View)
{
    View.PrevPositions = nullptr;
    View.PrevCount = 0;
    View.PrevSerial = 0;
    const void* Key = Stream->GetMotionKey();
    if (!Key || View.Offsets[FVF_Position] == -1 || View.Types[FVF_Position] != CT_Float3 || View.Stride < 12 || !View.Data)
        return;
    const INT Count = Stream->GetSize() / View.Stride;
    if (Count <= 0)
        return;
    FSkinHistory& History = SkinHistory[Key];
    if (History.Frame != MotionFrame)
    {
        MotionStats.Skins++;
        if (History.Frame == MotionFrame - 1)
            MotionStats.SkinsMatched++;
        // the first time this frame: what was current is previous, when it is from the frame just gone and the mesh has as many vertices
        History.Prev.swap(History.Cur);
        static unsigned PrevCounter = 0;
        History.PrevSerial = 0x80000000u | (++PrevCounter & 0x7fffffffu);
        History.bPrevValid = History.Frame == MotionFrame - 1 && static_cast<INT>(History.Prev.size()) == Count * 3;
        History.Frame = MotionFrame;
        History.Cur.resize(static_cast<size_t>(Count) * 3);
        const BYTE* From = View.Data + View.Offsets[FVF_Position];
        float* To = History.Cur.data();
        for (INT i = 0; i < Count; i++, From += View.Stride, To += 3)
            memcpy(To, From, 12);
    }
    if (History.bPrevValid)
    {
        View.PrevPositions = History.Prev.data();
        View.PrevCount = static_cast<INT>(History.Prev.size() / 3);
        View.PrevSerial = History.PrevSerial;
    }
}

UBOOL FPortRenderInterface::SetRenderTarget(FRenderTarget* RenderTarget, UBOOL bOwnDepthBuffer)
{
    void* Target = nullptr;
    if (RenderTarget && Device->LockedViewport && RenderTarget != &Device->LockedViewport->RenderTarget)
        Target = TargetHandle(RenderTarget);
    State.Target = Target;
    port::gfx::SetRenderTarget(Target);
    State.ViewX = State.ViewY = 0;
    // the locked viewport's own target is its part of the window when the screen is split
    if (RenderTarget && !Target && Device->LockedViewport)
    {
        UViewport* Viewport = Device->LockedViewport;
        SetViewport(Viewport->Unknown88, Viewport->Unknown8C, Viewport->SizeX, Viewport->SizeY);
    }
    else if (RenderTarget)
    {
        State.ViewW = RenderTarget->GetWidth();
        State.ViewH = RenderTarget->GetHeight();
        port::gfx::SetViewport(0, 0, State.ViewW, State.ViewH);
    }
    return 1;
}

void* FPortRenderInterface::TargetHandle(FBaseTexture* Target)
{
    void*& Handle = RenderTargets[Target->GetCacheId()];
    // the frame targets keep their cache id when the screen size changes
    std::pair<INT, INT>& Size = RenderTargetSizes[Target->GetCacheId()];
    const std::pair<INT, INT> Wanted(Target->GetWidth(), Target->GetHeight());
    if (!Handle)
        Handle = CreateRenderTarget(Wanted.first, Wanted.second);
    else if (Size != Wanted)
        port::gfx::ResizeRenderTarget(Handle, Wanted.first, Wanted.second);
    Size = Wanted;
    return Handle;
}

const BYTE* FPortRenderInterface::CachedStream(FVertexStream* Stream)
{
    FCachedBytes& Cached = StreamCache[Stream->GetCacheId()];
    if (Cached.Revision != Stream->GetRevision())
    {
        Cached.Bytes.resize(Stream->GetSize());
        Stream->GetStreamData(Cached.Bytes.data());
        Cached.Revision = Stream->GetRevision();
    }
    return Cached.Bytes.data();
}

void FPortRenderInterface::SetStreams(FVertexStream** Streams, INT NumStreams, bool bDynamic)
{
    FPortZone Zone(PZ_SetStreams);
    Views.clear();
    DynamicUsed = 0;
    for (INT i = 0; i < NumStreams; i++)
    {
        Views.emplace_back();
        FStreamView& View = Views.back();
        ReadLayout(Streams[i], View);
        if (bDynamic || !Streams[i]->GetCacheId() || Streams[i]->HintDynamic())
        {
#ifdef _WIN32
            // a big skinned mesh is posed by the backend, which gets its bones and not its vertices
            if (TryGpuSkin(Streams[i], View))
                continue;
#endif
            // a backend with frame memory gets the vertices written there, drawn without another copy; skinning
            // meanwhile may run on another core
            const INT Size = Streams[i]->GetSize();
            BYTE* Direct = !View.PackedNormal() && Size > 0 ? static_cast<BYTE*>(port::gfx::FrameAlloc(Size)) : nullptr;
            if (Direct)
            {
                GPortSkinAlloc = [](INT Bytes) { return port::gfx::FrameAlloc(Bytes); };
                GPortSkinRun = port::gfx::RunJob;
                GPortSkinSerial = 0;
                { FPortZone Zone(PZ_DynamicCopy); Streams[i]->GetStreamData(Direct); }
                const unsigned DirectSerial = GPortSkinSerial;
                GPortSkinAlloc = nullptr;
                GPortSkinRun = nullptr;
                View.Data = Direct;
                View.Gpu = port::gfx::Stream();
                View.Gpu.Stride = View.GpuStride();
                View.Gpu.Data = Direct;
                View.Gpu.Bytes = Size;
                View.Gpu.FrameData = true;
                View.Gpu.Version = DirectSerial;
                continue;
            }
            // the copies are kept between draws: a new one each draw was an allocation, a clear and a free
            if (DynamicUsed == DynamicCopies.size())
                DynamicCopies.emplace_back();
            std::vector<BYTE>& Copy = DynamicCopies[DynamicUsed++];
            // grown only: a resize up zero fills bytes the copy overwrites at once
            if (Copy.size() < static_cast<size_t>(Streams[i]->GetSize()))
                Copy.resize(Streams[i]->GetSize());
            GPortSkinSerial = 0;
            GPortSkinPath = 0;
            // a big skinned mesh may hand back where its result is kept instead of copying it here: the result stays as it is until the mesh
            // is posed differently, which is not before the draws of this stream are done
            GPortSkinPointer = nullptr;
            GPortSkinWantPointer = true;
            { FPortZone Zone(PZ_DynamicCopy); Streams[i]->GetStreamData(Copy.data()); }
            GPortSkinWantPointer = false;
            const BYTE* Pose = static_cast<const BYTE*>(GPortSkinPointer);
            GPortSkinPointer = nullptr;
            const unsigned SkinPath = GPortSkinPath;
            const unsigned Serial = GPortSkinSerial;
            SetTransient(View, Pose ? Pose : Copy.data(), Streams[i]->GetSize());
            // the vertices of a numbered skin result are the same each time it is asked for
            // (a packed normal stream is converted for the gpu from those same vertices, so it is the same each time too)
            if (Serial)
                View.Gpu.Version = Serial;
            if (Streams[i]->GetSize() >= (1 << 20))
            {
                // counts per kind of big stream, so the log shows which ones still carry no number
                static std::map<std::string, unsigned> Kinds;
                static unsigned Seen = 0;
                char Key[256];
                snprintf(Key, sizeof(Key), "%s, %d bytes, stride %d, packed normal %d, dynamic %d, numbered %d, skin path %u", typeid(*Streams[i]).name(),
                    static_cast<int>(Streams[i]->GetSize()), static_cast<int>(View.Stride), View.PackedNormal() ? 1 : 0, bDynamic ? 1 : 0, Serial ? 1 : 0, SkinPath);
                Kinds[Key]++;
                if (++Seen % 3000 == 0)
                {
                    if (FILE* Log = PortProfileOpen("a"))
                    {
                        fprintf(Log, "note: build upload-v9. big streams set so far (%u):\n", Seen);
                        for (const auto& Kind : Kinds)
                            fprintf(Log, "note:   %u x %s\n", Kind.second, Kind.first.c_str());
                        fclose(Log);
                    }
                }
            }
#ifdef _WIN32
            TrackSkin(Streams[i], View);
#endif
        }
        else
        {
            View.Source = Streams[i];
            View.Gpu.Buffer = KeptStream(Streams[i], View);
            View.Gpu.Stride = View.GpuStride();
        }
    }
    // the views are in their final place now, so the jobs can be pointed at
    for (FStreamView& View : Views)
    {
        if (View.bGpuSkin)
            View.Gpu.Skin = &View.SkinJob;
    }
}

// a skinned stream the backend poses itself: the vertex bytes are never made, the backend gets the mesh's points and the bones. the bones of the frame
// before are kept for the motion vectors.
bool FPortRenderInterface::TryGpuSkin(FVertexStream* Stream, FStreamView& View)
{
#ifndef _WIN32
    return false;
#else
    if (!port::gfx::SupportsGpuSkin() || View.PackedNormal() || View.Stride != 32 || View.Offsets[FVF_Position] != 0 || View.Types[FVF_Position] != CT_Float3
        || View.Offsets[FVF_Normal] != 12 || View.Types[FVF_Normal] != CT_Float3 || View.Offsets[FVF_TexCoord0] != 24 || View.Types[FVF_TexCoord0] != CT_Float2)
        return false;
    const void* Key = Stream->GetMotionKey();
    FPortGpuSkinJob Job;
    if (!Key || !Stream->PortGpuSkin(Job) || !Job.Serial || Job.NumVerts <= 0 || Job.NumVerts > 1000000 || Job.NumBones <= 0 || Stream->GetSize() != Job.NumVerts * 32)
        return false;
    port::gfx::SkinJob& Out = View.SkinJob;
    Out = port::gfx::SkinJob();
    Out.Key = Job.Key;
    Out.Generation = Job.Generation;
    Out.Words = reinterpret_cast<const uint32_t*>(Job.Words);
    Out.PointWords = Job.PointWords;
    Out.VertWords = Job.VertWords;
    Out.NumVerts = Job.NumVerts;
    Out.NumBones = Job.NumBones;
    Out.Serial = Job.Serial;
    FSkinHistory& History = SkinHistory[Key];
    const size_t Floats = static_cast<size_t>(Job.NumBones) * 16;
    if (History.BoneFrame != MotionFrame)
    {
        History.BonesPrev.swap(History.BonesCur);
        History.bBonesPrevValid = History.BoneFrame == MotionFrame - 1 && History.BonesPrev.size() == Floats;
        History.BoneFrame = MotionFrame;
    }
    History.BonesCur.assign(Job.Bones, Job.Bones + Floats);
    Out.Bones = History.BonesCur.data();
    Out.PrevBones = History.bBonesPrevValid ? History.BonesPrev.data() : nullptr;
    View.bGpuSkin = true;
    View.LazyStream = Stream;
    View.Data = nullptr;
    View.Gpu = port::gfx::Stream();
    View.Gpu.Stride = 32;
    View.Gpu.Bytes = Job.NumVerts * 32;
    View.Gpu.Version = Job.Serial;
    return true;
#endif
}

// a stream that was to be posed by the backend, posed here after all (a draw that needs the vertices)
void FPortRenderInterface::MaterializeSkin(FStreamView& View)
{
    FVertexStream* Stream = View.LazyStream;
    View.bGpuSkin = false;
    View.LazyStream = nullptr;
    View.Gpu = port::gfx::Stream();
    if (!Stream)
        return;
    const INT Size = Stream->GetSize();
    if (DynamicUsed == DynamicCopies.size())
        DynamicCopies.emplace_back();
    std::vector<BYTE>& Copy = DynamicCopies[DynamicUsed++];
    if (Copy.size() < static_cast<size_t>(Size))
        Copy.resize(Size);
    GPortSkinSerial = 0;
    GPortSkinPath = 0;
    GPortSkinPointer = nullptr;
    GPortSkinWantPointer = true;
    { FPortZone Zone(PZ_DynamicCopy); Stream->GetStreamData(Copy.data()); }
    GPortSkinWantPointer = false;
    const BYTE* Pose = static_cast<const BYTE*>(GPortSkinPointer);
    GPortSkinPointer = nullptr;
    const unsigned Serial = GPortSkinSerial;
    SetTransient(View, Pose ? Pose : Copy.data(), Size);
    if (Serial)
        View.Gpu.Version = Serial;
    TrackSkin(Stream, View);
}

// cpu bytes the backend copies for one draw
void FPortRenderInterface::SetTransient(FStreamView& View, const BYTE* Data, INT Bytes)
{
    View.Data = Data;
    View.Gpu = port::gfx::Stream();
    View.Gpu.Stride = View.GpuStride();
    if (View.PackedNormal())
    {
        GpuBytes(Data, Bytes, View, View.Converted);
        View.Gpu.Data = View.Converted.data();
        View.Gpu.Bytes = static_cast<int>(View.Converted.size());
    }
    else
    {
        View.Gpu.Data = Data;
        View.Gpu.Bytes = Bytes;
    }
}

// the backend's copy of a stream, made again when the stream's revision moves
void* FPortRenderInterface::KeptStream(FVertexStream* Stream, const FStreamView& View)
{
    FKeptBuffer& Kept = GpuStreams[Stream->GetCacheId()];
    if (Kept.Revision != Stream->GetRevision() || !Kept.Buffer)
    {
        std::vector<BYTE> Bytes(Stream->GetSize());
        Stream->GetStreamData(Bytes.data());
        std::vector<BYTE> Converted;
        GpuBytes(Bytes.data(), static_cast<INT>(Bytes.size()), View, Converted);
        if (Kept.Buffer)
            port::gfx::DestroyBuffer(Kept.Buffer);
        Kept.Buffer = port::gfx::CreateBuffer(Converted.data(), static_cast<int>(Converted.size()));
        Kept.Revision = Stream->GetRevision();
    }
    return Kept.Buffer;
}

INT FPortRenderInterface::SetVertexStreams(EVertexShader Shader, FVertexStream** Streams, INT NumStreams)
{
    SetStreams(Streams, NumStreams, false);
    return 0;
}

void FPortRenderInterface::FlushResource(QWORD CacheId)
{
    auto Texture = TextureCache.find(CacheId);
    if (Texture != TextureCache.end())
    {
        for (FFastTexture& Fast : FastTextures)
            Fast = FFastTexture();
        if (Texture->second.Handle)
            DestroyTexture(Texture->second.Handle);
        TextureCache.erase(Texture);
    }
    auto Target = RenderTargets.find(CacheId);
    if (Target != RenderTargets.end())
    {
        if (Target->second)
        {
            if (State.Target == Target->second)
                State.Target = nullptr;
            for (auto& Saved : Stack)
                if (Saved.Target == Target->second)
                    Saved.Target = nullptr;
            port::gfx::DestroyRenderTarget(Target->second);
        }
        RenderTargets.erase(Target);
        RenderTargetSizes.erase(CacheId);
    }
    StreamCache.erase(CacheId);
    IndexCache.erase(CacheId);
    IndexRanges.clear();
    for (std::unordered_map<QWORD, FKeptBuffer>* Kept : {&GpuStreams, &GpuIndices})
    {
        auto Found = Kept->find(CacheId);
        if (Found != Kept->end())
        {
            if (Found->second.Buffer)
                port::gfx::DestroyBuffer(Found->second.Buffer);
            Kept->erase(Found);
        }
    }
    HwPrograms.erase(CacheId);
}

// what can be rebuilt from data the engine keeps in memory; textures stay, as their mips cannot be read again once
// the loaders are reset
void FPortRenderInterface::FlushCaches()
{
    for (std::unordered_map<QWORD, FKeptBuffer>* Kept : {&GpuStreams, &GpuIndices})
    {
        for (auto& Entry : *Kept)
            if (Entry.second.Buffer)
                port::gfx::DestroyBuffer(Entry.second.Buffer);
        Kept->clear();
    }
    StreamCache.clear();
    IndexCache.clear();
    IndexRanges.clear();
    for (auto& Entry : HwInputsCache)
        if (Entry.second.Buffer)
            port::gfx::DestroyBuffer(Entry.second.Buffer);
    HwInputsCache.clear();
    HwInputsCacheBytes = 0;
}

INT FPortRenderInterface::SetDynamicStream(EVertexShader Shader, FVertexStream* Stream)
{
    SetStreams(&Stream, 1, true);
    return 0;
}

// a program stays null when its text uses something the translator does not handle, and the stand-in draws instead
// the sniper scope's full screen shader: its overlay (HUD_GlassSniper) is a 4:3 picture that the shader spreads over the whole
// screen. The port maps its texture coordinates through c5 and c6 so that the engine can keep it 4:3 and centred.
static bool IsSniperScopeShader(UHardwareShader* Shader)
{
    return Shader && Shader->Textures[2] && appStricmp(Shader->Textures[2]->GetName(), "HUD_GlassSniper") == 0;
}

// the bowcaster's scope shader: the zoomed vision mode of the bowcaster, found through the weapon's default object so it
// does not depend on when the shader is first drawn. its overlay is a 4:3 picture like the sniper scope's.
static bool IsBowcasterScopeShader(UHardwareShader* Shader)
{
    if (!Shader)
        return false;
    // by its overlay texture, as the sniper scope's is found. the opening's HUD_BoyVision overlay is a 4:3 picture too
    for (INT i = 0; i < 8; i++)
    {
        if (Shader->Textures[i] && (appStricmp(Shader->Textures[i]->GetName(), "HUD_GlassBowcaster") == 0
            || appStricmp(Shader->Textures[i]->GetName(), "HUD_BoyVision") == 0))
            return true;
    }
    for (const TCHAR* Name : { TEXT("Bowcaster"), TEXT("BowcasterMP") })
    {
        UClass* Class = static_cast<UClass*>(UObject::StaticFindObject(UClass::StaticClass(), ANY_PACKAGE, Name));
        AWeapon* Default = Class ? Cast<AWeapon>(Class->GetDefaultObject()) : nullptr;
        UVisionMode* Mode = Default ? Default->VisionWeaponZoom : nullptr;
        if (!Mode)
            continue;
        if (Mode->VisionShader == Shader)
            return true;
        if (UVisionModeDistort* Distort = Cast<UVisionModeDistort>(Mode))
        {
            if (Distort->AltVisionShader == Shader)
                return true;
        }
    }
    return false;
}

// the shader's overlay is the opening's HUD_BoyVision: only that stage's coordinates are mapped, as the shader has other textures
static const char* BoyVisionName(UHardwareShader* Shader)
{
    for (INT i = 0; i < 8; i++)
        if (Shader && Shader->Textures[i] && appStricmp(Shader->Textures[i]->GetName(), "HUD_BoyVision") == 0)
            return "HUD_BoyVision";
    return nullptr;
}

// maps the coordinates a scope's vertex program gives its overlay through c94 and c95, which the engine fills with the
// scale and offset that keep a 4:3 picture 4:3 and centred (UnRender.cpp, AccumulateFrameFX). the overlay is whatever
// stage's texture is not the scene or its blur, and its coordinates are the lines `mov oTn[.xy], vK` that write that
// stage. returns false when the text has no such line (or already uses c94 or c95), and Out stays empty.
static bool MapScopeOverlayCoordinates(UHardwareShader* Shader, const char* Text, std::string& Out, const char* OnlyTexture = nullptr)
{
    const std::string In = Text ? Text : "";
    std::string Lower = In;
    for (char& C : Lower)
        C = static_cast<char>(tolower(static_cast<unsigned char>(C)));
    if (Lower.find("c94") != std::string::npos || Lower.find("c95") != std::string::npos
        || Lower.find("c[94]") != std::string::npos || Lower.find("c[95]") != std::string::npos)
        return false;
    static const std::regex Move("^(\\s*)mov(\\s+)oT([0-7])(\\.[xyzwrgba]+)?(\\s*,\\s*)(v[0-9]+)(\\.[xyzwrgba]+)?([^\\n]*)$",
        std::regex::icase);
    std::string Result;
    bool bPatched = false;
    size_t Pos = 0;
    while (Pos < In.size())
    {
        const size_t Newline = In.find('\n', Pos);
        const size_t End = Newline == std::string::npos ? In.size() : Newline;
        const std::string Line = In.substr(Pos, End - Pos);
        std::smatch Match;
        bool bDone = false;
        if (std::regex_match(Line, Match, Move))
        {
            const INT Stage = Match[3].str()[0] - '0';
            UBitmapMaterial* Texture = Shader->Textures[Stage];
            if (Texture && !Cast<UProxyBitmapMaterial>(Texture) && (!OnlyTexture || appStricmp(Texture->GetName(), OnlyTexture) == 0))
            {
                Result += Match[1].str() + "mad" + Match[2].str() + "oT" + Match[3].str() + Match[4].str() + Match[5].str()
                    + Match[6].str() + Match[7].str() + ", c94, c95" + Match[8].str();
                bPatched = bDone = true;
            }
        }
        if (!bDone)
            Result += Line;
        if (Newline != std::string::npos)
            Result += '\n';
        Pos = Newline == std::string::npos ? In.size() : Newline + 1;
    }
    if (bPatched)
        Out = Result;
    return bPatched;
}

FCachedHwProgram& FPortRenderInterface::GetHwProgram(UHardwareShader* Shader)
{
    // keyed by the resource, not the object, so a shader freed at a level change never hands its program to a new one
    FCachedHwProgram& Cached = HwPrograms[Shader->VertexShader->CacheId];
    if (Cached.Revision == Shader->VertexShader->GetRevision())
        return Cached;
    void* Program = nullptr;
    // the pc driver takes its macros from this engine setting
    UHardwareShaderMacros* Macros = GEngine ? Cast<UHardwareShaderMacros>(GEngine->HBumpShaderMacros) : nullptr;
    unsigned CubeStages = 0;
    for (INT i = 0; i < 4; i++)
    {
        FBaseTexture* Base = Shader->Textures[i] ? Shader->Textures[i]->GetRenderInterface() : nullptr;
        if (Base && Base->GetCubemapInterface())
            CubeStages |= 1u << i;
    }
    // the registers fed vertex colours, which a backend may read in d3d's byte order
    unsigned ColorInputs = 0;
    for (INT i = 0; i < Min(Shader->StreamMapping.Num(), 16); i++)
    {
        if (Shader->StreamMapping[i] == FVF_Diffuse || Shader->StreamMapping[i] == FVF_Specular)
            ColorInputs |= 1u << i;
    }
    // as 0x0026aba2 and 0x00268f1e: the xbox texts win when they hold more than one character.
    // when the translator cannot take an xbox text, the pc text is tried.
    const TCHAR* MacroText = Macros ? *Macros->Macros : "";
    std::string ScopeVertexText;
    std::string ScopeXboxVertexText;
    const TCHAR* PcVertexText = *Shader->VertexShaderText;
    const TCHAR* XboxVertexText = *Shader->XVertexShaderText;
    const UBOOL bXboxVertex = Shader->XVertexShaderText.Len() > 1;
    const UBOOL bXboxPixel = Shader->XPixelShaderText.Len() > 1;
    if (IsSniperScopeShader(Shader))
    {
        ScopeVertexText = PcVertexText;
        const std::string Old = "mov oT2.xy, v1";
        const size_t At = ScopeVertexText.find(Old);
        if (At != std::string::npos)
        {
            ScopeVertexText.replace(At, Old.size(), "mad oT2.xy, v1, c5, c6");
            PcVertexText = ScopeVertexText.c_str();
        }
    }
    else if (IsBowcasterScopeShader(Shader))
    {
        // the same for the bowcaster's scope: its overlay is a 4:3 picture the shader spreads over the whole screen
        bool bMapped = false;
        if (MapScopeOverlayCoordinates(Shader, PcVertexText, ScopeVertexText, BoyVisionName(Shader)))
        {
            PcVertexText = ScopeVertexText.c_str();
            bMapped = true;
        }
        if (bXboxVertex && MapScopeOverlayCoordinates(Shader, XboxVertexText, ScopeXboxVertexText, BoyVisionName(Shader)))
        {
            XboxVertexText = ScopeXboxVertexText.c_str();
            bMapped = true;
        }
        fprintf(stderr, "port: bowcaster scope shader %s: %s\n", Shader->GetName(),
            bMapped ? "overlay coordinates mapped to stay 4:3" : "no overlay coordinate line found (run with DELTASQUAD_SCOPE_DUMP=1 and send the log)");
    }
    UBOOL bUsedXbox = 0;
    if (Shader->StreamMapping.Num() > 0)
    {
        if (bXboxVertex || bXboxPixel)
        {
            Program = port::gfx::CreateHwProgram(bXboxVertex ? XboxVertexText : PcVertexText,
                bXboxPixel ? *Shader->XPixelShaderText : *Shader->PixelShaderText, MacroText, CubeStages, ColorInputs);
            bUsedXbox = Program != nullptr;
        }
        if (!Program)
            Program = port::gfx::CreateHwProgram(PcVertexText, *Shader->PixelShaderText, MacroText, CubeStages, ColorInputs);
    }
    if (getenv("DELTASQUAD_TEX_LOG"))
        fprintf(stderr, "hwshader %s %s\n", Shader->GetName(), !Program ? "stand-in" : bUsedXbox ? "translated xbox" : (bXboxVertex || bXboxPixel) ? "translated pc, xbox failed" : "translated");
    Cached.Revision = Shader->VertexShader->GetRevision();
    Cached.Program = Program;
    Cached.CubeStages = CubeStages;
    return Cached;
}

// port: notes for profile.log. ProfileNote throttles itself to one a few seconds, ProfileNoteOnce says each reason once a shader
static void ProfileNoteText(const char* Text)
{
    if (FILE* File = PortProfileOpen("ab"))
    {
        fprintf(File, "note: %s\n", Text);
        fclose(File);
    }
}
static void ProfileNote(bool bWhen, const char* Format, ...)
{
    static unsigned Counter = 0;
    if (!bWhen || (Counter++ % 600) != 0)
        return;
    char Text[512];
    va_list Args;
    va_start(Args, Format);
    vsnprintf(Text, sizeof(Text), Format, Args);
    va_end(Args);
    ProfileNoteText(Text);
}
static void ProfileNoteOnce(const void* Key, int Reason, const char* Format, ...)
{
    static std::unordered_set<unsigned long long> Seen;
    if (!Seen.insert((reinterpret_cast<unsigned long long>(Key) << 8) ^ static_cast<unsigned>(Reason)).second)
        return;
    char Text[512];
    va_list Args;
    va_start(Args, Format);
    vsnprintf(Text, sizeof(Text), Format, Args);
    va_end(Args);
    ProfileNoteText(Text);
}

// each input register straight from a stream: floats, colours as bytes, and packed normals from the unpacked copy in
// the backend's stream; other packed types need the built rows
bool FPortRenderInterface::HwStreamInputs(INT First)
{
    if (!port::gfx::SupportsHwStreams() || Views.size() > port::gfx::MaxStreams)
    {
        ProfileNoteOnce(State.Hardware, 1, "hw streams rejected: backend supports them %d, views %d (max %d)", port::gfx::SupportsHwStreams() ? 1 : 0,
            static_cast<int>(Views.size()), port::gfx::MaxStreams);
        return false;
    }
    UHardwareShader* Shader = State.Hardware;
    const INT Mapped = Min(Shader->StreamMapping.Num(), 16);
#ifdef _WIN32
    // the Vulkan backend reads the streams' words from its ring (bytes the cpu holds, uploaded for the draw, or a skinned mesh's pose) or from
    // one buffer it keeps, and in whole words. other draws keep the built rows, which are kept between draws.
    INT KeptViews = 0;
    // DELTASQUAD_HW_KEPT=0 keeps the draws of streams the card holds on the built rows, as before they were read where they are
    static const bool bKeptOff = [] { const char* Text = getenv("DELTASQUAD_HW_KEPT"); return Text && Text[0] == '0'; }();
    for (const FStreamView& View : Views)
    {
        KeptViews += View.Gpu.Buffer ? 1 : 0;
        if (bKeptOff && View.Gpu.Buffer)
            return false;
        if (View.Gpu.Stride <= 0 || (View.Gpu.Stride & 3) || (View.Gpu.Bytes & 3) || (!View.Gpu.Buffer && !View.bGpuSkin && !View.Gpu.Data) || KeptViews > 1)
        {
            ProfileNoteOnce(State.Hardware, 100, "hw streams rejected: shader %s has a stream that is not in whole words, has no bytes, or is a second kept one (buffer %d, data %d, kept %d, stride %d)",
                Shader->GetName(), View.Gpu.Buffer ? 1 : 0, View.Gpu.Data ? 1 : 0, static_cast<int>(KeptViews), View.Gpu.Stride);
            return false;
        }
    }
#endif
    const float* PrevPositions = nullptr;
    const port::gfx::SkinJob* PrevSkin = nullptr;
    INT PrevCount = 0;
    unsigned PrevSerial = 0;
    INT PrevRegister = -1;
    for (INT Register = 0; Register < HwInputsPerVertex; Register++)
    {
        port::gfx::HwInput& In = HwDirectInputs[Register];
        In = port::gfx::HwInput();
        if (Register >= Mapped)
            continue;
        In.Constant[3] = 1.f;
        const BYTE Function = Shader->StreamMapping[Register];
        if (Function >= 16)
            continue;
        for (size_t v = 0; v < Views.size(); v++)
        {
            const FStreamView& View = Views[v];
            if (View.Offsets[Function] == -1 || (!View.Gpu.Buffer && !View.Gpu.Data && !View.bGpuSkin))
                continue;
            switch (View.Types[Function])
            {
            case CT_Float1: In.Components = 1; In.Offset = View.Offsets[Function]; break;
            case CT_Float2: In.Components = 2; In.Offset = View.Offsets[Function]; break;
            case CT_Float3: In.Components = 3; In.Offset = View.Offsets[Function]; break;
            case CT_Float4: In.Components = 4; In.Offset = View.Offsets[Function]; break;
            case CT_PackedNormal: In.Components = 3; In.Offset = View.GpuNormal(); break;
            case CT_Color: In.Components = 4; In.Bytes = true; In.Offset = View.Offsets[Function]; break;
            default:
                ProfileNoteOnce(State.Hardware, 2 + Register, "hw streams rejected: shader %s register %d (function %d) has vertex component type %d, which only the built rows handle",
                    Shader->GetName(), static_cast<int>(Register), static_cast<int>(Function), static_cast<int>(View.Types[Function]));
                return false;
            }
            In.Stream = static_cast<int>(v);
#ifdef _WIN32
            if (In.Offset & 3)
            {
                ProfileNoteOnce(State.Hardware, 120 + Register, "hw streams rejected: shader %s register %d starts at byte %d, not a whole word", Shader->GetName(),
                    static_cast<int>(Register), static_cast<int>(In.Offset));
                return false;
            }
#endif
            // a skinned mesh's position register also takes last frame's positions, for the motion vectors
            if (Function == FVF_Position && View.PrevPositions && View.Types[Function] == CT_Float3 && PrevRegister < 0)
            {
                PrevRegister = Register;
                PrevPositions = View.PrevPositions;
                PrevCount = View.PrevCount;
                PrevSerial = View.PrevSerial;
            }
            else if (Function == FVF_Position && View.bGpuSkin && View.SkinJob.PrevBones && View.Types[Function] == CT_Float3 && PrevRegister < 0)
            {
                PrevRegister = Register;
                PrevSkin = &View.SkinJob;
            }
            break;
        }
    }
    HwDirectPrev = PrevPositions;
    HwDirectPrevCount = PrevCount;
    HwDirectPrevSerial = PrevSerial;
    HwDirectPrevSkin = PrevSkin;
    HwPrevRegister = PrevPositions || PrevSkin ? PrevRegister : -1;
    HwDirectStreamCount = static_cast<INT>(Views.size());
    for (INT v = 0; v < HwDirectStreamCount; v++)
        HwDirectStreams[v] = Views[v].Gpu;
    HwDirectFirst = First;
    return true;
}

void FPortRenderInterface::BuildHwInputs(INT First, INT Count)
{
    FPortZone Zone(PZ_HwInputs);
    UHardwareShader* Shader = State.Hardware;
    // rows as wide as the program reads, so the backend needs no padded copy
    const INT Mapped = Min(Shader->StreamMapping.Num(), 16);
    HwInputsPerVertex = Max(Mapped, Min(port::gfx::HwProgramInputCount(State.HwProgram), 16));
    HwInputData = HwInputs.data();
    HwInputBuffer = nullptr;
    HwPrevRegister = -1;
    HwInputsStamp = 0;
    HwDirectPrev = nullptr;
    HwDirectPrevCount = 0;
    HwDirectPrevSerial = 0;
    HwDirectPrevSkin = nullptr;
    bHwDirect = HwStreamInputs(First);
    if (bHwDirect)
        return;
    // the rows are built from the vertices, so a mesh the backend would have posed is posed here
    for (FStreamView& View : Views)
    {
        if (View.bGpuSkin)
            MaterializeSkin(View);
    }
    // the rows below read the streams, which a job may still be writing
    port::gfx::WaitJobs();

    // only kept streams give the same inputs every time; a view refilled for one draw has no kept buffer
    FHwInputsKey Key;
    memset(&Key, 0, sizeof(Key));
    bool bCacheable = Views.size() <= 4;
    for (size_t i = 0; i < Views.size() && bCacheable; i++)
    {
        if (!Views[i].Source || !Views[i].Gpu.Buffer)
            bCacheable = false;
        else
        {
            Key.Sources[i] = Views[i].Source;
            Key.Revisions[i] = Views[i].Source->GetRevision();
        }
    }
    if (FrameIndex - HwInputsSweepFrame > 1000)
    {
        HwInputsSweepFrame = FrameIndex;
        for (auto It = HwInputsCache.begin(); It != HwInputsCache.end();)
        {
            if (FrameIndex - It->second.LastFrame > 1000)
            {
                HwInputsCacheBytes -= It->second.Inputs.size() * sizeof(float);
                if (It->second.Buffer)
                    port::gfx::DestroyBuffer(It->second.Buffer);
                It = HwInputsCache.erase(It);
            }
            else
                ++It;
        }
    }
    if (bCacheable)
    {
        Key.Shader = Shader;
        Key.First = First;
        Key.Count = Count;
        auto Found = HwInputsCache.find(Key);
        if (Found != HwInputsCache.end())
        {
            Found->second.LastFrame = FrameIndex;
            HwInputData = Found->second.Inputs.data();
            HwInputBuffer = Found->second.Buffer;
            return;
        }
    }

    // the same rows as the last build?
    FHwMemo Memo;
    memset(&Memo, 0, sizeof(Memo));
    bool bMemo = Views.size() <= 4;
    Memo.Shader = Shader;
    Memo.First = First;
    Memo.Count = Count;
    Memo.Mapped = Mapped;
    Memo.PerVertex = HwInputsPerVertex;
    Memo.NumViews = static_cast<INT>(Views.size());
    for (size_t i = 0; i < Views.size() && bMemo; i++)
    {
        const FStreamView& View = Views[i];
        if (View.Source && View.Gpu.Buffer)
        {
            Memo.Source[i] = View.Source;
            Memo.Revision[i] = View.Source->GetRevision();
        }
        else if (View.Gpu.Version)
            Memo.Version[i] = View.Gpu.Version;
        else
            bMemo = false;
        Memo.Prev[i] = View.PrevPositions;
        Memo.PrevCount[i] = View.PrevCount;
        Memo.Stride[i] = View.Stride;
    }
    {
        static unsigned Asked = 0, Same = 0, Unkeyed = 0;
        Asked++;
        if (!bMemo)
            Unkeyed++;
        if (bMemo && HwMemoValid && memcmp(&HwMemo, &Memo, sizeof(Memo)) == 0)
        {
            Same++;
            HwInputData = HwInputs.data();
            HwInputsStamp = HwMemoStamp;
            HwPrevRegister = HwMemoPrevRegister;
            if (Asked % 3000 == 0)
                if (FILE* Log = PortProfileOpen("a")) { fprintf(Log, "note: hw rows: %u builds asked, %u same as the last (skipped), %u could not be keyed\n", Asked, Same, Unkeyed); fclose(Log); }
            return;
        }
        if (Asked % 3000 == 0)
            if (FILE* Log = PortProfileOpen("a")) { fprintf(Log, "note: hw rows: %u builds asked, %u same as the last (skipped), %u could not be keyed\n", Asked, Same, Unkeyed); fclose(Log); }
    }
    HwMemoValid = false;

    // grown only, as every row is written below; the cache takes the used part
    const size_t HwFloats = static_cast<size_t>(Count) * HwInputsPerVertex * 4;
    if (HwInputs.size() < HwFloats)
        HwInputs.resize(HwFloats);
    HwInputData = HwInputs.data();
    for (FStreamView& View : Views)
    {
        if (!View.Data && View.Source)
            View.Data = CachedStream(View.Source);
    }
    // each register reads from the first stream that has its component; found once, then copied in one loop per
    // register (the per vertex search and switch was a fifth of a frame on the vita)
    const INT Step = HwInputsPerVertex * 4;
    // the rows of vertices Lo to Hi; vertices do not depend on each other, so big draws build them on several cores
    {
        bool bNeedPrev = false;
        for (const FStreamView& View : Views)
            bNeedPrev = bNeedPrev || (View.PrevPositions && View.Data);
        if (bNeedPrev)
            HwPrevRows.resize(static_cast<size_t>(Count) * 4);
    }
    const auto BuildRows = [&](INT Lo, INT Hi)
    {
        const INT Span = Hi - Lo;
        for (INT Register = 0; Register < HwInputsPerVertex; Register++)
        {
            float* Row = HwInputs.data() + Register * 4 + static_cast<size_t>(Lo) * Step;
            // registers past the mapping are padding the program reads as zero
            if (Register >= Mapped)
            {
                for (INT i = 0; i < Span; i++, Row += Step)
                    Row[0] = Row[1] = Row[2] = Row[3] = 0.f;
                continue;
            }
            const BYTE Function = Shader->StreamMapping[Register];
            const FStreamView* From = nullptr;
            for (const FStreamView& View : Views)
            {
                if (View.Data && Function < 16 && View.Offsets[Function] != -1)
                {
                    From = &View;
                    break;
                }
            }
            float* Out = HwInputs.data() + Register * 4 + static_cast<size_t>(Lo) * Step;
    #ifdef _WIN32
            // a skinned mesh's position register also gets last frame's position of every vertex, for the motion vectors
            if (From && Function == FVF_Position && From->PrevPositions && From->Types[Function] == CT_Float3)
            {
                for (INT i = Lo; i < Hi; i++)
                {
                    const INT Vertex = First + i;
                    float* P = &HwPrevRows[static_cast<size_t>(i) * 4];
                    if (Vertex < From->PrevCount)
                        memcpy(P, From->PrevPositions + static_cast<size_t>(Vertex) * 3, 12);
                    else
                        memcpy(P, From->Data + static_cast<size_t>(Vertex) * From->Stride + From->Offsets[Function], 12);
                    P[3] = 1.f;
                }
                if (Lo == 0)
                    HwPrevRegister = Register;
            }
    #endif
            if (!From)
            {
                for (INT i = 0; i < Span; i++, Out += Step)
                {
                    Out[0] = Out[1] = Out[2] = 0.f;
                    Out[3] = 1.f;
                }
                continue;
            }
            const INT Stride = From->Stride;
            const BYTE* Base = From->Data + static_cast<size_t>(First + Lo) * Stride + From->Offsets[Function];
            switch (From->Types[Function])
            {
            case CT_Float4:
                for (INT i = 0; i < Span; i++, Out += Step, Base += Stride)
                    memcpy(Out, Base, 16);
                break;
            case CT_Float3:
                for (INT i = 0; i < Span; i++, Out += Step, Base += Stride)
                {
                    memcpy(Out, Base, 12);
                    Out[3] = 1.f;
                }
                break;
            case CT_Float2:
                for (INT i = 0; i < Span; i++, Out += Step, Base += Stride)
                {
                    memcpy(Out, Base, 8);
                    Out[2] = 0.f;
                    Out[3] = 1.f;
                }
                break;
            case CT_Float1:
                for (INT i = 0; i < Span; i++, Out += Step, Base += Stride)
                {
                    memcpy(Out, Base, 4);
                    Out[1] = Out[2] = 0.f;
                    Out[3] = 1.f;
                }
                break;
            case CT_PackedNormal:
                // the xbox unpacks these in the vertex fetch
                for (INT i = 0; i < Span; i++, Out += Step, Base += Stride)
                {
                    FPackedNormal Packed;
                    memcpy(&Packed.Packed, Base, 4);
                    const FVector N = Packed.Unpack();
                    Out[0] = N.X;
                    Out[1] = N.Y;
                    Out[2] = N.Z;
                    Out[3] = 1.f;
                }
                break;
            default:
                for (INT i = 0; i < Span; i++, Out += Step, Base += Stride)
                {
                    Out[0] = Base[2] * (1.f / 255.f);
                    Out[1] = Base[1] * (1.f / 255.f);
                    Out[2] = Base[0] * (1.f / 255.f);
                    Out[3] = Base[3] * (1.f / 255.f);
                }
                break;
            }
        }
    };
    constexpr INT RowPiece = 16384;
    if (Count < 2 * RowPiece)
        BuildRows(0, Count);
    else
    {
        struct FRowJob { decltype(BuildRows)* Build; INT Count; };
        FRowJob Job = {&BuildRows, Count};
        PortParallelFor((Count + RowPiece - 1) / RowPiece, [](void* Arg, int Piece)
        {
            FRowJob& J = *static_cast<FRowJob*>(Arg);
            (*J.Build)(Piece * RowPiece, Min<INT>(J.Count, (Piece + 1) * RowPiece));
        }, &Job);
    }

    // kept up to 24 MB; past that the inputs are built each draw as before
    const size_t Bytes = HwFloats * sizeof(float);
    // the cap was 24 MB; a level with many static meshes went past it and rebuilt their rows every draw
    constexpr size_t HwInputsCacheCap = 96u * 1024 * 1024;
    {
        static unsigned Builds = 0, Refused = 0;
        Builds++;
        if (bCacheable && HwInputsCacheBytes + Bytes > HwInputsCacheCap)
            Refused++;
        if (Builds % 2000 == 0)
        {
            if (FILE* Log = PortProfileOpen("a"))
            {
                fprintf(Log, "note: hw input cache: %.1f MB of %.0f MB in %u entries; of %u row builds, %u could not be kept (cache full)\n",
                    HwInputsCacheBytes / 1048576.0, HwInputsCacheCap / 1048576.0, static_cast<unsigned>(HwInputsCache.size()), Builds, Refused);
                fclose(Log);
            }
            Builds = Refused = 0;
        }
    }
    if (bCacheable && HwInputsCacheBytes + Bytes <= HwInputsCacheCap)
    {
        FHwInputsCache& Entry = HwInputsCache[Key];
        Entry.Inputs.assign(HwInputs.begin(), HwInputs.begin() + HwFloats);
        Entry.LastFrame = FrameIndex;
        Entry.Buffer = port::gfx::CreateBuffer(Entry.Inputs.data(), static_cast<int>(Bytes));
        HwInputsCacheBytes += Bytes;
        HwInputData = Entry.Inputs.data();
        HwInputBuffer = Entry.Buffer;
    }
    else if (bMemo)
    {
        HwMemo = Memo;
        HwMemoValid = true;
        HwMemoStamp = ++HwStampCounter;
        HwInputsStamp = HwMemoStamp;
        HwMemoPrevRegister = HwPrevRegister;
    }
}

// matrices fill four registers as transposed rows; the numbering is the SDK's EVC list
void FPortRenderInterface::FillHwConstants(port::gfx::HwDrawState& Hw)
{
    const FMatrix& LocalToWorld = State.Transforms[TT_LocalToWorld];
    const FMatrix& WorldToCamera = State.Transforms[TT_WorldToCamera];
    const FMatrix& CameraToScreen = State.Transforms[TT_CameraToScreen];
    const FMatrix CameraToWorld = WorldToCamera.Inverse();
    const FVector Eye(CameraToWorld.M[3][0], CameraToWorld.M[3][1], CameraToWorld.M[3][2]);
    // 0x0025b796: the level time wrapped to two minutes
    const FLOAT Time = fmodf(GUnknown462110, 120.f);
    const FMatrix WorldToObject = LocalToWorld.Inverse();
    AActor* CurrentActor = GCubemapManager ? GCubemapManager->CurrentActor : nullptr;
    const FDynamicLight* FirstLight = State.NumLights > 0 ? State.Lights[0] : nullptr;

    memset(Hw.VertexConstants, 0, sizeof(Hw.VertexConstants));
    const auto SetVector = [&](INT Register, FLOAT X, FLOAT Y, FLOAT Z, FLOAT W)
    {
        float* Out = &Hw.VertexConstants[Register * 4];
        Out[0] = X;
        Out[1] = Y;
        Out[2] = Z;
        Out[3] = W;
    };
    const auto SetMatrix = [&](INT Register, const FMatrix& M)
    {
        for (INT Row = 0; Row < 4 && Register + Row < 96; Row++)
            SetVector(Register + Row, M.M[0][Row], M.M[1][Row], M.M[2][Row], M.M[3][Row]);
    };

    // follows 0x0025b71f, the xbox driver's constant fill
    for (INT i = 0; i < 96; i++)
    {
        const FSConstantsInfo& Info = HwConstants.VS[i];
        const BYTE Type = Info.Type;
        if (Type >= 14 && Type <= 25)
        {
            const INT Slot = (Type - 14) / 3;
            const INT Kind = (Type - 14) % 3;
            const FDynamicLight* Light = Slot < State.NumLights ? State.Lights[Slot] : nullptr;
            if (!Light || !Light->Actor)
            {
                if (Kind == 1)
                    SetVector(i, 0.f, 0.f, 0.f, 0.f);
                else
                    SetVector(i, 1e7f, 1e7f, 1e7f, 0.f);
                continue;
            }
            const bool bSun = Light->Actor->LightEffect == 0x13;
            if (Kind == 0)
            {
                FVector World = Light->Position;
                if (bSun)
                    World = FVector(LocalToWorld.M[3][0], LocalToWorld.M[3][1], LocalToWorld.M[3][2]) - Light->Direction * 65365.f;
                const FVector Local = WorldToObject.TransformFVector(World);
                SetVector(i, Local.X, Local.Y, Local.Z, 1.f);
            }
            else if (Kind == 1)
            {
                const bool bChanging = (CurrentActor && !CurrentActor->bStatic) || Light->Dynamic || Light->Changed;
                const FLOAT Scale = 2.f * Light->Alpha;
                SetVector(i, Light->Color.X * Scale, Light->Color.Y * Scale, Light->Color.Z * Scale, bChanging ? 0.f : 1.f);
            }
            else if (bSun)
                SetVector(i, 1e-8f, 1e-8f, Light->Radius - Light->InnerRadius, 1.f);
            else
            {
                const FLOAT AxisX = FVector(LocalToWorld.M[0][0], LocalToWorld.M[0][1], LocalToWorld.M[0][2]).Size();
                const FLOAT Range = AxisX / (Light->Radius - Light->InnerRadius);
                SetVector(i, Range, Range, Light->InnerRadius, 1.f);
            }
            continue;
        }
        switch (Type)
        {
        case 2: SetMatrix(i, WorldToCamera * CameraToScreen); i += 3; break;
        case 3: SetMatrix(i, LocalToWorld * WorldToCamera * CameraToScreen); i += 3; break;
        case 4: SetMatrix(i, LocalToWorld); i += 3; break;
        case 5: SetMatrix(i, CameraToWorld); i += 3; break;
        case 6: SetMatrix(i, WorldToCamera); i += 3; break;
        case 7: SetMatrix(i, WorldToObject); i += 3; break;
        case 8: SetVector(i, Time, Time, Time, 1.f); break;
        case 9:
        case 10:
        case 11:
        {
            const FLOAT Rate = Info.Value.X != 0.f ? Info.Value.X : 1.f;
            const FLOAT V = Type == 9 ? cosf(Rate * Time) : Type == 10 ? sinf(Rate * Time) : tanf(Rate * Time);
            SetVector(i, V, V, V, V);
            break;
        }
        case 12: SetVector(i, Eye.X, Eye.Y, Eye.Z, 1.f); break;
        case 13: SetVector(i, cosf(Time) * 500.f, sinf(Time) * 500.f, 0.f, 1.f); break;
        case 26: SetVector(i, State.Ambient.R / 127.5f, State.Ambient.G / 127.5f, State.Ambient.B / 127.5f, 2.f); break;
        case 27:
        {
            // three random numbers shared by every flicker constant, rolled once per level tick
            static FLOAT LastTick = -1.f, RollA = 0.f, RollB = 0.f, RollC = 0.f;
            if (GUnknown462110 != LastTick)
            {
                LastTick = GUnknown462110;
                RollA = appFrand();
                RollB = appFrand();
                RollC = appFrand();
            }
            const FLOAT Threshold = Info.Value.X;
            const FLOAT Amount = Info.Value.Y;
            const auto Flicker = [&](FLOAT Test, FLOAT Roll) { return Test <= Threshold ? 1.f : Amount * Roll + (1.f - Amount); };
            SetVector(i, Flicker(RollA, RollC), Flicker(RollB, RollA), Flicker(RollC, RollB), 1.f);
            break;
        }
        case 28:
            if (FirstLight && FirstLight->Actor && FirstLight->Actor->LightCone)
                SetVector(i, FirstLight->Direction.X, FirstLight->Direction.Y, FirstLight->Direction.Z, 1.f);
            else
                SetVector(i, 1.f, 0.f, 0.f, 1.f);
            break;
        case 29:
            if (FirstLight && FirstLight->Actor && FirstLight->Actor->LightCone)
            {
                const FLOAT Cone = 1.f - FirstLight->Actor->LightCone * 0.0009766f;
                const FLOAT CosCone = Cone * Cone * 1.075f;
                const FLOAT Falloff = CosCone * 0.1f;
                SetVector(i, CosCone, Falloff, 1.f / Falloff, 1.f);
            }
            else
                SetVector(i, 0.f, 0.f, 0.f, 1.f);
            break;
        case 30:
            if (CurrentActor)
                SetVector(i, CurrentActor->DrawScale3D.X, CurrentActor->DrawScale3D.Y, CurrentActor->DrawScale3D.Z, 0.f);
            else
                SetVector(i, FVector(LocalToWorld.M[0][0], LocalToWorld.M[0][1], LocalToWorld.M[0][2]).Size(),
                    FVector(LocalToWorld.M[1][0], LocalToWorld.M[1][1], LocalToWorld.M[1][2]).Size(),
                    FVector(LocalToWorld.M[2][0], LocalToWorld.M[2][1], LocalToWorld.M[2][2]).Size(), 1.f);
            break;
        case 31:
        {
            const FLOAT Inverse = 1.f / (State.FogEnd - State.FogStart);
            SetVector(i, State.FogStart, State.FogEnd, State.FogEnd * Inverse, Inverse);
            break;
        }
        case 32: SetMatrix(i, LocalToWorld * WorldToCamera); i += 3; break;
        case 33:
        {
            const FVector Local = WorldToObject.TransformFVector(Eye);
            SetVector(i, Local.X, Local.Y, Local.Z, 1.f);
            break;
        }
        case 34:
        {
            const FLOAT Angle = Info.Value.X * Time;
            SetVector(i, cosf(Angle), -sinf(Angle), 0.f, 0.f);
            if (i + 1 < 96)
                SetVector(i + 1, sinf(Angle), cosf(Angle), 0.f, 0.f);
            i += 1;
            break;
        }
        default: SetVector(i, Info.Value.X, Info.Value.Y, Info.Value.Z, Info.Value.W); break;
        }
    }
#ifdef _WIN32
    // the same constants as the frame before had them: the registers that hold a transform again from last frame's transforms
    Hw.HasPrev = true;
    memcpy(Hw.PrevVertexConstants, Hw.VertexConstants, sizeof(Hw.PrevVertexConstants));
    {
        const FMatrix& PrevLocalToWorld = State.PrevTransforms[TT_LocalToWorld];
        const FMatrix& PrevWorldToCamera = State.PrevTransforms[TT_WorldToCamera];
        const FMatrix& PrevCameraToScreen = State.PrevTransforms[TT_CameraToScreen];
        const auto SetPrev = [&](INT Register, const FMatrix& M)
        {
            for (INT Row = 0; Row < 4 && Register + Row < 96; Row++)
            {
                float* Out = &Hw.PrevVertexConstants[(Register + Row) * 4];
                Out[0] = M.M[0][Row];
                Out[1] = M.M[1][Row];
                Out[2] = M.M[2][Row];
                Out[3] = M.M[3][Row];
            }
        };
        for (INT i = 0; i < 96; i++)
        {
            switch (HwConstants.VS[i].Type)
            {
            case 2: SetPrev(i, PrevWorldToCamera * PrevCameraToScreen); i += 3; break;
            case 3: SetPrev(i, PrevLocalToWorld * PrevWorldToCamera * PrevCameraToScreen); i += 3; break;
            case 4: SetPrev(i, PrevLocalToWorld); i += 3; break;
            case 5: SetPrev(i, PrevWorldToCamera.Inverse()); i += 3; break;
            case 6: SetPrev(i, PrevWorldToCamera); i += 3; break;
            case 7: SetPrev(i, PrevLocalToWorld.Inverse()); i += 3; break;
            case 32: SetPrev(i, PrevLocalToWorld * PrevWorldToCamera); i += 3; break;
            case 34: i += 1; break;
            default: break;
            }
        }
    }
#else
    Hw.HasPrev = false;
#endif
    for (INT i = 0; i < 8; i++)
    {
        const FPlane& Value = HwConstants.PS[i].Value;
        float* Out = &Hw.PixelConstants[i * 4];
        Out[0] = Value.X;
        Out[1] = Value.Y;
        Out[2] = Value.Z;
        Out[3] = Value.W;
    }
}

// particles write nv2a words: decode them back into vertices and draw through the normal path
DWORD* FPortRenderInterface::BeginPush(DWORD Size, UBOOL SetupMaterial, UBOOL ResetTexCoords)
{
    PushWords.resize(Size / sizeof(DWORD) + 16);
    return PushWords.data();
}

void FPortRenderInterface::EndPush(DWORD* Push)
{
    FPortZone Zone(PZ_Canvas);
    if (Views.empty() || Views[0].Stride <= 0)
        return;
    const DWORD* Word = PushWords.data();
    DWORD Mode = 0;
    PushVertices.clear();
    while (Word < Push)
    {
        const DWORD Header = *Word++;
        if (Header == 0x417fc)
        {
            const DWORD Value = *Word++;
            if (Value)
            {
                Mode = Value;
                continue;
            }
            const INT Count = static_cast<INT>(PushVertices.size()) / Views[0].Stride;
            PushIndices.clear();
            if (Mode == 8)
            {
                for (INT Quad = 0; Quad + 4 <= Count; Quad += 4)
                    for (INT Offset : {0, 1, 2, 0, 2, 3})
                        PushIndices.push_back(Quad + Offset);
            }
            else if (Mode == 9)
            {
                for (INT Pair = 0; Pair + 4 <= Count; Pair += 2)
                    for (INT Offset : {0, 1, 3, 0, 3, 2})
                        PushIndices.push_back(Pair + Offset);
            }
            if (!PushIndices.empty())
            {
                SetTransient(Views[0], PushVertices.data(), static_cast<INT>(PushVertices.size()));
                const INT NumTriangles = static_cast<INT>(PushIndices.size()) / 3;
                if (State.HwProgram)
                {
                    BuildHwInputs(0, Count);
                    SubmitHw(PT_TriangleList, NumTriangles, PushIndices.data(), Count);
                }
                else
                {
                    port::gfx::Geometry G;
                    FillGeometry(G);
                    G.IndexData = PushIndices.data();
                    G.IndexSize = 4;
                    SubmitFixed(PT_TriangleList, NumTriangles, G, reinterpret_cast<const BYTE*>(PushIndices.data()), 4);
                }
                Views[0].Data = nullptr;
                Views[0].Gpu = port::gfx::Stream();
            }
            PushVertices.clear();
        }
        else if ((Header & 0xffff) == 0x1818)
        {
            const DWORD Count = (Header >> 18) & 0x7ff;
            const BYTE* Bytes = reinterpret_cast<const BYTE*>(Word);
            PushVertices.insert(PushVertices.end(), Bytes, Bytes + Count * sizeof(DWORD));
            Word += Count;
        }
    }
}

INT FPortRenderInterface::SetUserStream(EVertexShader Shader, FVertexStream* Stream)
{
    Views.clear();
    FStreamView View;
    ReadLayout(Stream, View);
    Views.push_back(View);
    return 0;
}

INT FPortRenderInterface::SetIndexBuffer(FIndexBuffer* IndexBuffer, INT BaseIndex)
{
    BaseVertex = BaseIndex;
    IndexGpu = nullptr;
    if (!IndexBuffer)
    {
        Indices = nullptr;
        return 0;
    }
    FPortZone IndexZone(PZ_SkelIndices);
    FCachedBytes& Cached = IndexCache[IndexBuffer->GetCacheId()];
    const bool bChanged = Cached.Revision != IndexBuffer->GetRevision() || !IndexBuffer->GetCacheId();
    if (bChanged)
    {
        IndexRanges.clear();
        Cached.Bytes.resize(IndexBuffer->GetSize());
        IndexBuffer->GetContents(Cached.Bytes.data());
        Cached.Revision = IndexBuffer->GetRevision();
    }
    Indices = Cached.Bytes.data();
    IndexSize = IndexBuffer->GetIndexSize();
    if (IndexBuffer->GetCacheId())
    {
        FKeptBuffer& Kept = GpuIndices[IndexBuffer->GetCacheId()];
        if (bChanged || Kept.Revision != Cached.Revision || !Kept.Buffer)
        {
            if (Kept.Buffer)
                port::gfx::DestroyBuffer(Kept.Buffer);
            Kept.Buffer = port::gfx::CreateBuffer(Cached.Bytes.data(), static_cast<int>(Cached.Bytes.size()));
            Kept.Revision = Cached.Revision;
        }
        IndexGpu = Kept.Buffer;
    }
    return 0;
}

INT FPortRenderInterface::SetDynamicIndexBuffer(FIndexBuffer* IndexBuffer, INT BaseIndex)
{
    BaseVertex = BaseIndex;
    IndexGpu = nullptr;
    DynamicIndices.resize(IndexBuffer->GetSize());
    IndexBuffer->GetContents(DynamicIndices.data());
    Indices = DynamicIndices.data();
    IndexSize = IndexBuffer->GetIndexSize();
    return 0;
}

// which stream feeds each input of the vertex program. a later stream overrides an earlier one.
void FPortRenderInterface::FillGeometry(port::gfx::Geometry& G)
{
    using namespace port::gfx;
    const FFlatMaterial& M = State.Material;
    G.NumStreams = Min(static_cast<INT>(Views.size()), MaxStreams);
    // combiner inputs on different sets (the geo briefing cliffs: sand on the second set over rock on the first): the
    // vertex program swaps in the second set where one input wants it. the sets often come in separate streams.
    UVSplit = 0;
    if (M.Texture2 && !M.bStaticProjector && !M.bTerrain && M.UVSource != M.UV2Source)
    {
        bool bSet0 = false, bSet1 = false;
        for (INT i = 0; i < G.NumStreams; i++)
        {
            bSet0 |= Views[i].Offsets[FVF_TexCoord0] != -1;
            bSet1 |= Views[i].Offsets[FVF_TexCoord1] != -1;
        }
        if (bSet0 && bSet1)
            UVSplit = M.UVSource == 1 && M.UV2Source == 0 ? 1 : M.UVSource == 0 && M.UV2Source == 1 ? 2 : 0;
    }
    for (INT i = 0; i < G.NumStreams; i++)
    {
        const FStreamView& View = Views[i];
        G.Streams[i] = View.Gpu;
        const auto Set = [&](Attrib Input, AttribType Type, INT Offset) { G.Attribs[Input] = { Type, i, Offset }; };
        if (View.Offsets[FVF_Position] != -1)
            Set(AttribPosition, AttribType::Float3, View.Offsets[FVF_Position]);
        if (View.GpuNormal() != -1)
            Set(AttribNormal, AttribType::Float3, View.GpuNormal());
        const INT BaseUV = UVSplit == 1 ? FVF_TexCoord0 : FVF_TexCoord0 + M.UVSource;
        if (BaseUV < 16 && View.Offsets[BaseUV] != -1)
            Set(AttribUV, AttribType::Float2, View.Offsets[BaseUV]);
        if (State.Material.bStaticProjector && View.Offsets[FVF_TexCoord0] != -1)
            Set(AttribProjector, AttribType::Float3, View.Offsets[FVF_TexCoord0]);
        if (View.Offsets[FVF_TexCoord1] != -1)
            Set(AttribUV2, AttribType::Float2, View.Offsets[FVF_TexCoord1]);
        if (View.Offsets[FVF_Diffuse] != -1)
            Set(AttribDiffuse, AttribType::Color, View.Offsets[FVF_Diffuse]);
        if (View.Offsets[FVF_Specular] != -1)
            Set(AttribSpecular, AttribType::Color, View.Offsets[FVF_Specular]);
    }
    // a skinned mesh's positions of the frame before, drawn from a stream of their own (one vertex of the stream is three floats)
    for (INT i = 0; i < Min(G.NumStreams, static_cast<INT>(Views.size())) && G.NumStreams < MaxStreams; i++)
    {
        const FStreamView& View = Views[i];
        const bool bSkinPrev = View.bGpuSkin && View.SkinJob.PrevBones;
        if ((!View.PrevPositions && !bSkinPrev) || View.Offsets[FVF_Position] == -1 || G.Attribs[AttribPosition].Stream != i)
            continue;
        Stream& Prev = G.Streams[G.NumStreams];
        Prev = Stream();
        if (bSkinPrev)
        {
            Prev.Skin = &View.SkinJob;
            Prev.SkinPrev = true;
            Prev.Bytes = View.SkinJob.NumVerts * 12;
        }
        else
        {
            Prev.Data = View.PrevPositions;
            Prev.Bytes = View.PrevCount * 12;
            Prev.Version = View.PrevSerial;
        }
        Prev.Stride = 12;
        G.Attribs[AttribPrevPosition] = { AttribType::Float3, G.NumStreams, 0 };
        G.NumStreams++;
        break;
    }
}

namespace {

// a generated vector from the texture coordinate source as 0x0026d61c sets up texgen. generated vectors are taken as
// directions, so the inverse view's translation does not move them (port choice).
port::gfx::EnvGen MakeEnvGen(INT Source, bool bSphereMap)
{
    port::gfx::EnvGen Gen;
    Gen.On = true;
    // 0x10 to 0x13 and 0x14 take the normal where 10, 11, 14, 15 and 0x15 take the reflection; 0x14 and 0x15 stay in camera space
    Gen.Normal = (Source >= 0x10 && Source <= 0x13) || Source == 0x14;
    // world space sources turn back by the view's inverse
    Gen.World = Source == 10 || Source == 0x10 || Source == 0xe || Source == 0x12;
    Gen.Sphere = bSphereMap && (Source == 0xe || Source == 0xf || (Source >= 0x12 && Source <= 0x15));
    return Gen;
}

void SetEnvMatrix(port::gfx::EnvGen& Gen, const FMatrix& M)
{
    Gen.HasMatrix = true;
    for (INT Row = 0; Row < 3; Row++)
        for (INT Col = 0; Col < 3; Col++)
            Gen.Matrix[Row * 3 + Col] = M.M[Row][Col];
}

// the column of a row vector matrix that a local (x, y, z, 1) is dotted with
void MatrixColumn(const FMatrix& M, INT Col, float* Out)
{
    for (INT Row = 0; Row < 4; Row++)
        Out[Row] = M.M[Row][Col];
}

}

void FPortRenderInterface::FillWork(port::gfx::VertexWork& W, const port::gfx::Geometry& G)
{
    using namespace port::gfx;
    const FMatrix& LocalToWorld = State.Transforms[TT_LocalToWorld];
    const FMatrix& WorldToCamera = State.Transforms[TT_WorldToCamera];
    const FMatrix CameraToWorld = WorldToCamera.Inverse();
    const FMatrix LocalToCamera = LocalToWorld * WorldToCamera;
    memcpy(W.LocalToWorld, &LocalToWorld, sizeof(W.LocalToWorld));
    memcpy(W.LocalToCamera, &LocalToCamera, sizeof(W.LocalToCamera));
    memcpy(W.CameraToWorld, &CameraToWorld, sizeof(W.CameraToWorld));
    W.Eye[0] = CameraToWorld.M[3][0];
    W.Eye[1] = CameraToWorld.M[3][1];
    W.Eye[2] = CameraToWorld.M[3][2];

    const FFlatMaterial& M = State.Material;
    const bool bNormal = G.Attribs[AttribNormal].Type != AttribType::None;
    const bool bDiffuse = G.Attribs[AttribDiffuse].Type != AttribType::None;
    const bool bSpecular = G.Attribs[AttribSpecular].Type != AttribType::None;

    W.ColorSource = M.bIgnoreVertexColor ? 0 : bDiffuse ? 1 : (bSpecular && State.bStaticLight) ? 2 : 0;
    // a static mesh's alpha stream comes as the specular colour: where the material takes its opacity from the vertices,
    // its alpha is kept (GEO_01C's sky haze fades out by it), else it is full as before
    if (M.bVertexAlpha && !bDiffuse && bSpecular)
        W.ColorSource = 4;
    // the terrain deco layers (plants, rocks) carry their shading in the per-instance colour, not in the mesh
    if (M.bUseGlobalColor || (GPortDecoColor && !bDiffuse && !M.bIgnoreVertexColor))
    {
        W.ColorSource = 3;
        W.GlobalColor[0] = State.GlobalColor.R / 255.f;
        W.GlobalColor[1] = State.GlobalColor.G / 255.f;
        W.GlobalColor[2] = State.GlobalColor.B / 255.f;
        W.GlobalColor[3] = State.GlobalColor.A / 255.f;
    }

    W.Lit = State.bDynamicLight && bNormal && !M.bIgnoreVertexColor;
    W.NumLights = 0;
    if (W.Lit)
    {
        W.StaticAdd = State.bStaticLight && (bDiffuse || bSpecular);
        W.Ambient[0] = State.Ambient.R / 255.f;
        W.Ambient[1] = State.Ambient.G / 255.f;
        W.Ambient[2] = State.Ambient.B / 255.f;
        W.NumLights = Min(State.NumLights, MaxLights);
        for (INT i = 0; i < W.NumLights; i++)
        {
            Light& Out = W.Lights[i];
            Out = Light();
            const FDynamicLight* Source = State.Lights[i];
            // as 0x0025f022: the colour is scaled by the light's visibility fade, attenuated as its d3d light
            const FLightFit& Fit = State.LightFits[i];
            if (!Source || (Fit.Type != 1 && Fit.Type != 2 && Fit.Type != 4))
                continue;
            Out.Type = Fit.Type;
            const FLOAT Scale = Source->Alpha * State.LightScales[i];
            Out.Color[0] = Source->Color.X * Scale;
            Out.Color[1] = Source->Color.Y * Scale;
            Out.Color[2] = Source->Color.Z * Scale;
            memcpy(Out.Position, &Source->Position, 12);
            memcpy(Out.Direction, &Source->Direction, 12);
            const FVector Spot = Source->Direction.SafeNormal();
            memcpy(Out.SpotDirection, &Spot, 12);
            Out.A0 = Fit.A0;
            Out.A1 = Fit.A1;
            Out.A2 = Fit.A2;
            Out.Range = Fit.Range;
            Out.CosTheta = Fit.CosTheta;
            Out.CosPhi = Fit.CosPhi;
        }
    }

    // texture coordinate source 8, world coordinates; the weight map keeps the stream's
    W.Terrain = M.bTerrain;
    W.UVSplit = M.bTerrain ? 0 : UVSplit;
    if (W.Terrain)
    {
        const FMatrix Terrain = LocalToWorld * M.TerrainMatrix;
        MatrixColumn(Terrain, 0, W.TerrainU);
        MatrixColumn(Terrain, 1, W.TerrainV);
    }

    W.Projector = 0;
    W.ProjectorAtten = false;
    if (M.ProjectorFB >= 0)
    {
        // a batch stream holds the projector coordinates first and the base second
        W.Projector = G.Attribs[AttribProjector].Type != AttribType::None ? 1 : 2;
        if (W.Projector == 2)
        {
            const FMatrix& P = M.ProjectorMatrix;
            const FMatrix Projector = LocalToWorld * P;
            const FMatrix Gradient = LocalToWorld * M.GradientMatrix;
            MatrixColumn(Projector, 0, W.ProjS);
            MatrixColumn(Projector, 1, W.ProjT);
            if (M.bProjected)
                MatrixColumn(Projector, 2, W.ProjQ);
            else
                W.ProjQ[0] = W.ProjQ[1] = W.ProjQ[2] = 0.f, W.ProjQ[3] = 1.f;
            MatrixColumn(Gradient, 0, W.GradS);
            MatrixColumn(Gradient, 1, W.GradT);
            W.ProjectorAtten = !M.bBackfaces && bNormal;
            const FVector Axis = FVector(P.M[0][2], P.M[1][2], P.M[2][2]).SafeNormal();
            memcpy(W.ProjectorAxis, &Axis, 12);
        }
    }

    // an env map picks camera space or the normal; the sphere scale does not apply to a cube lookup
    W.CubeReflect = M.Cube && bNormal;
    W.CubeGen = EnvGen();
    if (W.CubeReflect && M.EnvSource)
        W.CubeGen = MakeEnvGen(M.EnvSource, false);
    W.DiffuseGen = EnvGen();
    if (M.DiffuseEnv && bNormal)
    {
        W.DiffuseGen = MakeEnvGen(M.DiffuseEnvSource, true);
        if (M.bDiffuseEnvMatrix)
            SetEnvMatrix(W.DiffuseGen, M.DiffuseEnvMatrix);
    }
    W.SpecGen = EnvGen();
    if (M.SpecEnv && bNormal)
    {
        W.SpecGen = MakeEnvGen(M.SpecEnvSource, true);
        if (M.bSpecEnvMatrix)
            SetEnvMatrix(W.SpecGen, M.SpecEnvMatrix);
    }
    // a 2d specular under an env map, or an env mapped base texture that is not a cubemap
    const bool bEnvCoords = M.EnvSource && (M.EnvTexture || (!M.Cube && M.Texture && !M.Texture->GetCubemapInterface()));
    W.CoordsGen = EnvGen();
    W.CoordsToRefl = false;
    if (bEnvCoords && bNormal)
    {
        W.CoordsGen = MakeEnvGen(M.EnvSource, true);
        W.CoordsToRefl = M.EnvTexture != nullptr;
        memcpy(W.EnvUV, M.EnvUV, sizeof(W.EnvUV));
    }
}

void* FPortRenderInterface::ResolveTexture(FBaseTexture* Base, bool& ClampU, bool& ClampV)
{
    FPortZone Zone(PZ_Textures);
    ClampU = ClampV = false;
    if (!Base)
        return nullptr;
    // port: a texture seen before is found by its pointer first, with two virtual calls instead of the eight below;
    // only plain textures are put here, so a match is one
    FFastTexture& Fast = FastTextures[FastSlot(Base)];
    if (Fast.Base == Base)
    {
        const INT FastRevision = Base->GetRevision();
        if (Fast.Revision == FastRevision && Fast.CacheId == Base->GetCacheId())
        {
            ClampU = Fast.ClampU;
            ClampV = Fast.ClampV;
            return Fast.Handle;
        }
    }
    if (Base->GetRenderTargetInterface())
    {
        ClampU = ClampV = true;
        return RenderTargetColor(TargetHandle(Base));
    }
    if (FCompositeTexture* Composite = Base->GetCompositeTextureInterface())
        return ResolveComposite(Base, Composite);
    FTexture* Source = Base->GetTextureInterface();
    if (!Source)
        return nullptr;
    ClampU = Base->GetUClamp() != 0;
    ClampV = Base->GetVClamp() != 0;

    const QWORD CacheId = Base->GetCacheId();
    const INT Revision = Base->GetRevision();
    FCachedTexture& Cached = TextureCache[CacheId];
    if (Cached.Revision == Revision)
    {
        Fast.Base = Base;
        Fast.CacheId = CacheId;
        Fast.Revision = Revision;
        Fast.Handle = Cached.Handle;
        Fast.ClampU = ClampU;
        Fast.ClampV = ClampV;
        return Cached.Handle;
    }
    const BYTE SourceFormat = Base->GetFormat();
    // a movie's frame: the engine fills the first mip directly, and it has no static texture data to read. each frame
    // goes into the texture the last one used when the size holds, instead of a new texture a frame
    if (SourceFormat == 13)
    {
        UTexture* Movie = Source->GetUTexture();
        if (!Movie || !Movie->Mips.Num() || !Movie->Mips[0].DataArray.Num())
            return nullptr;
        if (Cached.Handle && (Cached.MovieW != Movie->USize || Cached.MovieH != Movie->VSize))
        {
            DestroyTexture(Cached.Handle);
            Cached.Handle = nullptr;
        }
        Cached.Revision = Revision;
        if (!Cached.Handle)
        {
            Cached.Handle = CreateTexture(Format::BGRA8, Movie->USize, Movie->VSize, 1);
            Cached.MovieW = Movie->USize;
            Cached.MovieH = Movie->VSize;
        }
        UploadTexture(Cached.Handle, 0, Movie->USize, Movie->VSize, &Movie->Mips[0].DataArray[0], Movie->USize * 4);
        return Cached.Handle;
    }
    if (Cached.Handle)
    {
        DestroyTexture(Cached.Handle);
        Cached.Handle = nullptr;
    }
    Cached.MovieW = Cached.MovieH = 0;
    Cached.Revision = Base->GetRevision();
    Format Target = Format::BGRA8;
    INT BlockBytes = 0;
    if (SourceFormat == 3) { Target = Format::DXT1; BlockBytes = 8; }
    else if (SourceFormat == 7) { Target = Format::DXT3; BlockBytes = 16; }
    else if (SourceFormat == 8) { Target = Format::DXT5; BlockBytes = 16; }
    // port: block compressed formats a mod's loose textures keep as they are
    else if (SourceFormat == PORT_TEXF_BC7) { Target = Format::BC7; BlockBytes = 16; }
    else if (SourceFormat == PORT_TEXF_BC6H) { Target = Format::BC6H; BlockBytes = 16; }
    else if (SourceFormat == 12) Target = Format::V8U8;
    // L6V5U5 is widened to four signed bytes: u, v, 0 and the luminance
    else if (SourceFormat == 14) Target = Format::RGBA8Snorm;
    // format 10, 16 bit grey, is expanded to rgba by the static texture
    else if (SourceFormat != 0 && SourceFormat != 5 && SourceFormat != 10) return nullptr;
    // uncompressed data comes as rgba, except V8U8, which is copied as it is
    const INT TexelBytes = SourceFormat == 12 || SourceFormat == 14 ? 2 : 4;
    const BYTE RawFormat = SourceFormat == 12 || SourceFormat == 14 ? SourceFormat : 5;
    std::vector<BYTE> Widened;

    std::vector<BYTE> Buffer;
    const auto MipHasData = [&](INT Mip)
    {
        const INT W = Max(Base->GetWidth() >> Mip, 1);
        const INT H = Max(Base->GetHeight() >> Mip, 1);
        const INT Row = BlockBytes ? (Max(W, 4) / 4) * BlockBytes : W * TexelBytes;
        Buffer.resize(Row * (BlockBytes ? Max(H, 4) / 4 : H));
        return Source->GetTextureData(Mip, Buffer.data(), Row, BlockBytes ? SourceFormat : RawFormat, 0, 0) != 0;
    };

    // cooked packages keep only some mips, so start at the nearest one the engine's choice can use
    const INT NumMips = Base->GetNumMips();
    const INT Wanted = Base->GetFirstMip();
    INT First = INDEX_NONE;
    for (INT Mip = Wanted; Mip < NumMips && First == INDEX_NONE; Mip++)
    {
        if (MipHasData(Mip))
            First = Mip;
    }
    for (INT Mip = Wanted - 1; Mip >= 0 && First == INDEX_NONE; Mip--)
    {
        if (MipHasData(Mip))
            First = Mip;
    }
    if (First == INDEX_NONE)
        return nullptr;
    INT Levels = 1;
    while (First + Levels < NumMips && MipHasData(First + Levels))
        Levels++;

    const INT Width = Base->GetWidth() >> First;
    const INT Height = Base->GetHeight() >> First;
    if (Width <= 0 || Height <= 0)
        return nullptr;

    Cached.Handle = CreateTexture(Target, Width, Height, Levels);
    for (INT Level = 0; Level < Levels; Level++)
    {
        const INT W = Max(Width >> Level, 1);
        const INT H = Max(Height >> Level, 1);
        const INT BlocksWide = Max(W, 4) / 4;
        const INT BlocksHigh = Max(H, 4) / 4;
        const INT Row = BlockBytes ? BlocksWide * BlockBytes : W * TexelBytes;
        Buffer.resize(Row * (BlockBytes ? BlocksHigh : H));
        const UBOOL bGot = Source->GetTextureData(First + Level, Buffer.data(), Row, BlockBytes ? SourceFormat : RawFormat, 0, 0);
        if (bGot && SourceFormat == 14)
        {
            // u in bits 0 to 4 and v in 5 to 9, both signed; the luminance in 10 to 15
            Widened.resize(W * H * 4);
            for (INT y = 0; y < H; y++)
            {
                for (INT x = 0; x < W; x++)
                {
                    const _WORD Texel = *reinterpret_cast<const _WORD*>(&Buffer[y * Row + x * 2]);
                    const INT U = static_cast<INT>(Texel << 27) >> 27;
                    const INT V = static_cast<INT>((Texel >> 5) << 27) >> 27;
                    const INT L = Texel >> 10;
                    BYTE* Out = &Widened[(y * W + x) * 4];
                    Out[0] = static_cast<BYTE>(static_cast<SBYTE>(Clamp(U * 127 / 15, -127, 127)));
                    Out[1] = static_cast<BYTE>(static_cast<SBYTE>(Clamp(V * 127 / 15, -127, 127)));
                    Out[2] = 0;
                    Out[3] = static_cast<BYTE>(L * 127 / 63);
                }
            }
            UploadTexture(Cached.Handle, Level, W, H, Widened.data(), W * 4);
        }
        else if (bGot)
            UploadTexture(Cached.Handle, Level, W, H, Buffer.data(), Row);
        else if (Level == 0)
        {
            // no data: leave it untextured instead of sampling uninitialized memory
            DestroyTexture(Cached.Handle);
            Cached.Handle = nullptr;
            return nullptr;
        }
        static const char* TexLog = getenv("DELTASQUAD_TEX_LOG");
        if (TexLog && Level == 0)
        {
            UTexture* Named = Source->GetUTexture();
            fprintf(stderr, "tex %s fmt %d %dx%d got %d row %d:", Named ? Named->GetName() : "?", SourceFormat, W, H, bGot, Row);
            for (INT b = 0; b < 16; b++)
                fprintf(stderr, " %02x", Buffer[b]);
            fprintf(stderr, " mid:");
            for (INT b = 0; b < 16; b++)
                fprintf(stderr, " %02x", Buffer[Buffer.size() / 2 + b]);
            fprintf(stderr, "\n");
        }
    }
    return Cached.Handle;
}

// one mip of six static faces. faces rendered at runtime have no texels to read and leave it unbound.
void* FPortRenderInterface::ResolveHwStage(INT Stage, bool& ClampU, bool& ClampV)
{
    FBaseTexture* Base = State.HwTextures[Stage] ? State.HwTextures[Stage]->GetRenderInterface() : nullptr;
    if (Base && Base->GetCubemapInterface())
    {
        ClampU = ClampV = false;
        return ResolveCubemap(Base);
    }
    void* Handle = ResolveTexture(Base, ClampU, ClampV);
    // the scope's overlay is drawn smaller than the screen on a wide one, and must not repeat beyond its edge
    if (Stage == 2 && IsSniperScopeShader(State.Hardware))
        ClampU = ClampV = true;
    // the bowcaster's too: its overlay stage is the one holding HUD_GlassBowcaster, else any stage that is not the scene or its blur
    else if (State.Hardware && State.HwTextures[Stage] && !Cast<UProxyBitmapMaterial>(State.HwTextures[Stage]) && IsBowcasterScopeShader(State.Hardware))
    {
        bool bNamed = false;
        for (INT i = 0; i < 8; i++)
            bNamed |= State.Hardware->Textures[i] && (appStricmp(State.Hardware->Textures[i]->GetName(), "HUD_GlassBowcaster") == 0
                || appStricmp(State.Hardware->Textures[i]->GetName(), "HUD_BoyVision") == 0);
        if (!bNamed || appStricmp(State.HwTextures[Stage]->GetName(), "HUD_GlassBowcaster") == 0
            || appStricmp(State.HwTextures[Stage]->GetName(), "HUD_BoyVision") == 0)
            ClampU = ClampV = true;
    }
    return Handle;
}

void* FPortRenderInterface::ResolveCubemap(FBaseTexture* Base)
{
    FCubemap* Cube = Base ? Base->GetCubemapInterface() : nullptr;
    if (!Cube)
        return nullptr;
    FCachedTexture& Cached = TextureCache[Base->GetCacheId()];
    if (Cached.Revision == Base->GetRevision())
        return Cached.Handle;
    if (Cached.Handle)
    {
        DestroyTexture(Cached.Handle);
        Cached.Handle = nullptr;
    }
    Cached.Revision = Base->GetRevision();

    FBaseTexture* First = Cube->GetFace(0);
    FTexture* FirstSource = First ? First->GetTextureInterface() : nullptr;
    if (!FirstSource)
        return nullptr;
    const BYTE SourceFormat = First->GetFormat();
    Format Target = Format::BGRA8;
    INT BlockBytes = 0;
    if (SourceFormat == 3) { Target = Format::DXT1; BlockBytes = 8; }
    else if (SourceFormat == 7) { Target = Format::DXT3; BlockBytes = 16; }
    else if (SourceFormat == 8) { Target = Format::DXT5; BlockBytes = 16; }
    // port: block formats of a mod's loose faces (a cubemap keeps one mip, the first one the detail setting picks)
    else if (SourceFormat == PORT_TEXF_BC7) { Target = Format::BC7; BlockBytes = 16; }
    else if (SourceFormat == PORT_TEXF_BC6H) { Target = Format::BC6H; BlockBytes = 16; }
    else if (SourceFormat != 0 && SourceFormat != 5) return nullptr;

    std::vector<BYTE> Buffer;
    const auto ReadFace = [&](FTexture* Source, INT Mip, INT Size, INT& Row)
    {
        Row = BlockBytes ? (Max(Size, 4) / 4) * BlockBytes : Size * 4;
        Buffer.resize(Row * (BlockBytes ? Max(Size, 4) / 4 : Size));
        return Source->GetTextureData(Mip, Buffer.data(), Row, BlockBytes ? SourceFormat : 5, 0, 0) != 0;
    };

    INT Mip = First->GetFirstMip();
    INT Row = 0;
    while (Mip < First->GetNumMips() && !ReadFace(FirstSource, Mip, Max(First->GetWidth() >> Mip, 1), Row))
        Mip++;
    if (Mip >= First->GetNumMips())
        return nullptr;
    const INT Size = Max(First->GetWidth() >> Mip, 1);
    void* Handle = CreateCubeTexture(Target, Size);
    for (INT Face = 0; Face < 6; Face++)
    {
        FBaseTexture* FaceBase = Cube->GetFace(Face);
        FTexture* Source = FaceBase ? FaceBase->GetTextureInterface() : nullptr;
        if (FaceBase && (FaceBase->GetFormat() != SourceFormat || FaceBase->GetWidth() != First->GetWidth() || FaceBase->GetNumMips() != First->GetNumMips()))
        {
            static std::unordered_set<QWORD> Logged;
            if (Logged.insert(Base->GetCacheId()).second)
                GLog->Logf(TEXT("cubemap face %d: format %d %dx%d %d mips, face 0 format %d %dx%d %d mips"), Face, FaceBase->GetFormat(), FaceBase->GetWidth(),
                    FaceBase->GetHeight(), FaceBase->GetNumMips(), SourceFormat, First->GetWidth(), First->GetHeight(), First->GetNumMips());
        }
        if (!Source || !ReadFace(Source, Mip, Size, Row))
        {
            DestroyTexture(Handle);
            return nullptr;
        }
        UploadCubeFace(Handle, Face, Size, Buffer.data(), Row);
    }
    Cached.Handle = Handle;
    return Handle;
}

// a composite is a lightmap atlas: its children are pasted into one texture
void* FPortRenderInterface::ResolveComposite(FBaseTexture* Base, FCompositeTexture* Composite)
{
    FCachedTexture& Cached = TextureCache[Base->GetCacheId()];
    if (Cached.Revision == Base->GetRevision())
        return Cached.Handle;
    if (Cached.Handle)
        DestroyTexture(Cached.Handle);
    Cached.Revision = Base->GetRevision();
    const INT Width = Base->GetWidth();
    const INT Height = Base->GetHeight();
    std::vector<BYTE> Pixels(Width * Height * 4, 0xff);
    for (INT i = 0; i < Composite->GetNumChildren(); i++)
    {
        INT X = 0, Y = 0;
        FTexture* Child = Composite->GetChild(i, &X, &Y);
        if (Child && X + Child->GetWidth() <= Width && Y + Child->GetHeight() <= Height)
            Child->GetTextureData(0, Pixels.data() + (Y * Width + X) * 4, Width * 4, 5, 0, 0);
    }
    Cached.Handle = CreateTexture(Format::BGRA8, Width, Height, 1);
    UploadTexture(Cached.Handle, 0, Width, Height, Pixels.data(), Width * 4);
    return Cached.Handle;
}

void FPortRenderInterface::FillDrawState(port::gfx::DrawState& Draw)
{
    // a blank state copied over, instead of building one each draw
    PortZoneEnter(PZ_FillMatrix);
    // the lights are left out: each one in use is set below and no backend reads past them
    static const port::gfx::DrawState Blank{};
    memcpy(&Draw, &Blank, offsetof(port::gfx::DrawState, Work) + offsetof(port::gfx::VertexWork, Lights));
    // a mesh's sections and passes repeat the same three transforms: the last product is reused when they match exactly
    static FMatrix LastInputs[3], LastCombined;
    static bool bLastValid = false;
    if (!bLastValid || memcmp(&LastInputs[0], &State.Transforms[TT_LocalToWorld], sizeof(FMatrix)) != 0
        || memcmp(&LastInputs[1], &State.Transforms[TT_WorldToCamera], sizeof(FMatrix)) != 0
        || memcmp(&LastInputs[2], &State.Transforms[TT_CameraToScreen], sizeof(FMatrix)) != 0)
    {
        LastInputs[0] = State.Transforms[TT_LocalToWorld];
        LastInputs[1] = State.Transforms[TT_WorldToCamera];
        LastInputs[2] = State.Transforms[TT_CameraToScreen];
        LastCombined = LastInputs[0] * LastInputs[1] * LastInputs[2];
        bLastValid = true;
    }
    memcpy(Draw.Matrix, &LastCombined, sizeof(Draw.Matrix));
#ifdef _WIN32
    {
        // the same product from last frame's three transforms; a draw whose three did not change reuses it
        static FMatrix LastPrevInputs[3], LastPrevCombined;
        static bool bLastPrevValid = false;
        if (!bLastPrevValid || memcmp(&LastPrevInputs[0], &State.PrevTransforms[TT_LocalToWorld], sizeof(FMatrix)) != 0
            || memcmp(&LastPrevInputs[1], &State.PrevTransforms[TT_WorldToCamera], sizeof(FMatrix)) != 0
            || memcmp(&LastPrevInputs[2], &State.PrevTransforms[TT_CameraToScreen], sizeof(FMatrix)) != 0)
        {
            LastPrevInputs[0] = State.PrevTransforms[TT_LocalToWorld];
            LastPrevInputs[1] = State.PrevTransforms[TT_WorldToCamera];
            LastPrevInputs[2] = State.PrevTransforms[TT_CameraToScreen];
            LastPrevCombined = LastPrevInputs[0] * LastPrevInputs[1] * LastPrevInputs[2];
            bLastPrevValid = true;
        }
        memcpy(Draw.PrevMatrix, &LastPrevCombined, sizeof(Draw.PrevMatrix));
    }
#else
    memcpy(Draw.PrevMatrix, &LastCombined, sizeof(Draw.PrevMatrix));
#endif
    PortZoneLeave();
    memcpy(Draw.Tint, State.Material.Tint, sizeof(Draw.Tint));
    memcpy(Draw.UV, State.Material.UV, sizeof(Draw.UV));
    memcpy(Draw.UV2, State.Material.UV2, sizeof(Draw.UV2));
    memcpy(Draw.MaskUV, State.Material.MaskUV, sizeof(Draw.MaskUV));
    bool CombineClampU, CombineClampV;
    Draw.Texture2 = ResolveTexture(State.Material.Texture2, CombineClampU, CombineClampV);
    Draw.MaskTexture = ResolveTexture(State.Material.MaskTexture, CombineClampU, CombineClampV);
    Draw.CombineOp = State.Material.CombineOp;
    Draw.AlphaOp = State.Material.AlphaOp;
    Draw.InvertMask = State.Material.InvertMask;
    Draw.CombineScale = State.Material.CombineScale;
    memcpy(Draw.EmissiveUV, State.Material.EmissiveUV, sizeof(Draw.EmissiveUV));
    memcpy(Draw.EmissiveMaskUV, State.Material.EmissiveMaskUV, sizeof(Draw.EmissiveMaskUV));
    Draw.Emissive = ResolveTexture(State.Material.Emissive, CombineClampU, CombineClampV);
    Draw.EmissiveMask = ResolveTexture(State.Material.EmissiveMask, CombineClampU, CombineClampV);

    // additive surfaces fade to black and modulated ones to white, so fog does not brighten them
    const bool bFogBlack = State.Material.BlendMode == Blend::Add || State.Material.BlendMode == Blend::Premultiplied
        || State.Material.BlendMode == Blend::Darken || State.Material.BlendMode == Blend::Screen || State.Material.BlendMode == Blend::AlphaAdd;
    const bool bFogWhite = State.Material.BlendMode == Blend::Modulate;
    PortZoneEnter(PZ_FillCubes);
    Draw.Cube = ResolveCubemap(State.Material.Cube);
    Draw.CubeMask = ResolveTexture(State.Material.CubeMask, CombineClampU, CombineClampV);
    {
        bool EnvClampU, EnvClampV;
        Draw.EnvTexture = ResolveTexture(State.Material.EnvTexture, EnvClampU, EnvClampV);
    }
    memcpy(Draw.CubeMaskUV, State.Material.CubeMaskUV, sizeof(Draw.CubeMaskUV));
    {
        bool EnvClampU, EnvClampV;
        Draw.DiffuseEnvCube = State.Material.DiffuseEnv && State.Material.DiffuseEnv->GetCubemapInterface();
        Draw.DiffuseEnv = Draw.DiffuseEnvCube ? ResolveCubemap(State.Material.DiffuseEnv) : ResolveTexture(State.Material.DiffuseEnv, EnvClampU, EnvClampV);
        Draw.DiffuseEnvOp = State.Material.DiffuseEnvOp;
        Draw.Bump = Draw.DiffuseEnv ? ResolveTexture(State.Material.Bump, EnvClampU, EnvClampV) : nullptr;
        memcpy(Draw.BumpUV, State.Material.BumpUV, sizeof(Draw.BumpUV));
        Draw.BumpScale = State.Material.BumpScale;
        Draw.BumpLuma = Draw.Bump != nullptr;
        Draw.LumaScale = State.Material.LumaScale;
        Draw.LumaOffset = State.Material.LumaOffset;
        Draw.SpecEnvCube = State.Material.SpecEnv && State.Material.SpecEnv->GetCubemapInterface();
        Draw.SpecEnv = Draw.SpecEnvCube ? ResolveCubemap(State.Material.SpecEnv) : ResolveTexture(State.Material.SpecEnv, EnvClampU, EnvClampV);
        if (Draw.SpecEnv && !Draw.Bump)
            Draw.Bump = ResolveTexture(State.Material.Bump, EnvClampU, EnvClampV);
        Draw.SpecOp = State.Material.SpecOp;
        Draw.SpecBumpScale = State.Material.SpecBumpScale;
        Draw.SpecLumaScale = State.Material.SpecLumaScale;
        Draw.SpecLumaOffset = State.Material.SpecLumaOffset;
        Draw.SpecMask = ResolveTexture(State.Material.SpecMask, EnvClampU, EnvClampV);
        memcpy(Draw.SpecMaskUV, State.Material.SpecMaskUV, sizeof(Draw.SpecMaskUV));
        Draw.SpecMaskFromBase = State.Material.bSpecMaskFromBase;
        Draw.BumpLuma = Draw.Bump != nullptr && Draw.DiffuseEnv != nullptr;
    }
    PortZoneLeave();
    Draw.StencilTest = State.StencilTest;
    Draw.StencilFail = State.StencilFail;
    Draw.StencilZFail = State.StencilZFail;
    Draw.StencilPass = State.StencilPass;
    Draw.StencilRef = State.StencilRef;
    Draw.StencilMask = State.StencilMask;
    Draw.StencilWriteMask = State.StencilWriteMask;
    Draw.Fog = State.bFog;
    Draw.FogStart = State.FogStart;
    Draw.FogEnd = State.FogEnd;
    const bool bFogGrey = State.Material.BlendMode == Blend::Modulate2X;
    Draw.FogColor[0] = bFogBlack ? 0.f : bFogWhite ? 1.f : bFogGrey ? 0.5f : State.FogColor.R / 255.f;
    Draw.FogColor[1] = bFogBlack ? 0.f : bFogWhite ? 1.f : bFogGrey ? 0.5f : State.FogColor.G / 255.f;
    Draw.FogColor[2] = bFogBlack ? 0.f : bFogWhite ? 1.f : bFogGrey ? 0.5f : State.FogColor.B / 255.f;
    Draw.Texture = ResolveTexture(State.Material.Texture, Draw.ClampU, Draw.ClampV);
    bool LightClampU, LightClampV;
    Draw.Lightmap = ResolveTexture(State.Lightmap, LightClampU, LightClampV);
    // the 2x is the lighting stage's: with no lightmap and no vertex lighting (an unlit bsp surface, as the sky zone's
    // panels) there is nothing to double, and doubling the bare texture blew GEO_01C's sky out to white
    Draw.Modulate2X = State.bModulate2X && (State.Lightmap || State.bStaticLight || State.bDynamicLight);
    Draw.BlendMode = State.Material.BlendMode;
    Draw.DepthTest = State.Material.DepthTest && State.bDepth;
    Draw.DepthWrite = State.Material.DepthWrite && State.bDepth;
    Draw.AlphaRef = State.Material.AlphaRef;
    Draw.Cull = CullOverride >= 0 ? CullOverride : (State.Material.TwoSided || State.Cull == CM_None) ? 0 : (State.Cull == CM_CW ? 1 : 2);
    Draw.ZBias = State.ZBias;
    Draw.ProjectorFB = State.Material.ProjectorFB;
    Draw.ProjectorBase = State.Material.ProjectorBase;
    Draw.Gradient = State.Material.Gradient ? ResolveTexture(State.Material.Gradient, CombineClampU, CombineClampV) : nullptr;
    Draw.TerrainWeight = State.Material.TerrainWeight;
    Draw.ParticleMode = State.Material.ParticleMode;
    Draw.MaskSource = State.Material.MaskSource;
    Draw.MaskConstant = State.Material.MaskConstant;
    Draw.MaskEmission = State.Material.bMaskEmission && (State.bDynamicLight || State.bStaticLight || State.Lightmap);
    {
        bool DetailClampU, DetailClampV;
        Draw.Detail = ResolveTexture(State.Material.Detail, DetailClampU, DetailClampV);
        Draw.Opacity = ResolveTexture(State.Material.Opacity, DetailClampU, DetailClampV);
    }
    memcpy(Draw.DetailUV, State.Material.DetailUV, sizeof(Draw.DetailUV));
    memcpy(Draw.OpacityUV, State.Material.OpacityUV, sizeof(Draw.OpacityUV));
    Draw.IgnoreTextureAlpha = State.Material.bIgnoreTextureAlpha;
    Draw.EmissiveColorEnable = State.Material.bEmissiveColor;
    memcpy(Draw.EmissiveColor, State.Material.EmissiveColor, sizeof(Draw.EmissiveColor));
}

namespace {

// the backend's primitive for an engine one, and the converted index list for those it lacks. At reads the source
// index i. returns the indices or vertices drawn, or -1 for a type that is not drawn.
template <typename FAt>
INT ConvertPrimitive(EPrimitiveType Type, INT NumPrimitives, FAt At, port::gfx::Prim& Output, std::vector<uint32_t>& Remapped)
{
    using port::gfx::Prim;
    Remapped.clear();
    Output = Prim::Triangles;
    switch (Type)
    {
    case PT_PointList: Output = Prim::Points; return NumPrimitives;
    case PT_LineList: Output = Prim::Lines; return NumPrimitives * 2;
    case PT_LineStrip: Output = Prim::LineStrip; return NumPrimitives + 1;
    case PT_TriangleList: return NumPrimitives * 3;
    case PT_TriangleStrip: Output = Prim::TriangleStrip; return NumPrimitives + 2;
    case PT_TriangleFan:
    case PT_Polygon:
        for (INT i = 0; i < NumPrimitives; i++)
        {
            Remapped.push_back(At(0));
            Remapped.push_back(At(i + 1));
            Remapped.push_back(At(i + 2));
        }
        return static_cast<INT>(Remapped.size());
    case PT_QuadList:
        for (INT i = 0; i < NumPrimitives; i++)
        {
            const INT Q = i * 4;
            for (INT Corner : {0, 1, 2, 0, 2, 3})
                Remapped.push_back(At(Q + Corner));
        }
        return static_cast<INT>(Remapped.size());
    case PT_QuadStrip:
        for (INT i = 0; i < NumPrimitives; i++)
        {
            const INT Q = i * 2;
            for (INT Corner : {0, 1, 2, 2, 1, 3})
                Remapped.push_back(At(Q + Corner));
        }
        return static_cast<INT>(Remapped.size());
    default:
        return -1;
    }
}

}

// a draw through the fixed function vertex program. CpuIndices are the draw's own indices, read for the primitive
// types the backend lacks; null for a draw without indices, which counts from G.FirstVertex.
void FPortRenderInterface::SubmitFixed(EPrimitiveType Type, INT NumPrimitives, port::gfx::Geometry& G, const BYTE* CpuIndices, INT CpuIndexSize)
{
    if (Views.empty() || bPrecaching)
        return;
    FPortZone Whole(PZ_SubmitFixed);
    static port::gfx::DrawState Draw;
    {
        FPortZone State(PZ_FillState);
        FillDrawState(Draw);
    }
    {
        FPortZone Work(PZ_FillWork);
        FillWork(Draw.Work, G);
    }

    const auto At = [&](INT i)
    {
        uint32_t Value = static_cast<uint32_t>(i);
        if (CpuIndices)
        {
            Value = 0;
            memcpy(&Value, CpuIndices + i * CpuIndexSize, CpuIndexSize);
        }
        return Value;
    };
    const INT Count = ConvertPrimitive(Type, NumPrimitives, At, G.Primitive, Remapped);
    if (Count <= 0)
        return;
    if (!Remapped.empty())
    {
        // the converted list replaces the draw's indices; a draw without them counted from its first vertex
        if (!CpuIndices)
            G.BaseVertex = G.FirstVertex;
        G.IndexBuffer = nullptr;
        G.IndexData = Remapped.data();
        G.IndexSize = 4;
        G.FirstIndex = 0;
        G.IndexCount = Count;
    }
    else if (G.IndexData)
        G.IndexCount = Count;
    else
        G.VertexCount = Count;

    // dev aid: DELTASQUAD_GPU_LOG=n logs every draw of the first frame after n that draws anything
    if (Logging())
        fprintf(stderr, "draw type %d prims %d count %d indexed %d tex %p blend %d depth %d/%d cull %d m0 %.3f m5 %.3f m14 %.3f target %p view %d %d %d %d\n",
            static_cast<int>(Type), NumPrimitives, Count, G.IndexData != nullptr, Draw.Texture, static_cast<int>(Draw.BlendMode), Draw.DepthTest,
            Draw.DepthWrite, Draw.Cull, Draw.Matrix[0], Draw.Matrix[5], Draw.Matrix[14], State.Target, State.ViewX, State.ViewY, State.ViewW, State.ViewH);
    FPortZone Backend(PZ_BackendDraw);
    port::gfx::Draw(Draw, G);
}

// a draw through a material's own vertex and pixel programs, from the inputs BuildHwInputs made for VertexCount vertices
void FPortRenderInterface::SubmitHw(EPrimitiveType Type, INT NumPrimitives, const uint32_t* SourceIndices, INT VertexCount, void* KeptIndices16)
{
    if (Views.empty() || bPrecaching || VertexCount <= 0)
        return;
    FPortZone Zone(PZ_SubmitHw);
    static port::gfx::HwDrawState Hw;
    FillDrawState(Hw.Base);
    const auto At = [&](INT i) { return SourceIndices ? SourceIndices[i] : static_cast<uint32_t>(i); };
    port::gfx::Prim Output;
    INT IndexCount;
    {
        FPortZone ConvertZone(PZ_IndexConvert);
        IndexCount = ConvertPrimitive(Type, NumPrimitives, At, Output, Remapped);
    }
    if (IndexCount <= 0)
        return;
    Hw.Program = State.HwProgram;
    FillHwConstants(Hw);
    Hw.PrevPositions = HwPrevRegister >= 0 && !bHwDirect ? HwPrevRows.data() : nullptr;
    Hw.PrevPositionRegister = Hw.PrevPositions ? HwPrevRegister : -1;
    Hw.PrevPositions3 = bHwDirect && HwPrevRegister >= 0 ? HwDirectPrev : nullptr;
    Hw.PrevCount3 = Hw.PrevPositions3 ? HwDirectPrevCount : 0;
    Hw.PrevSerial3 = Hw.PrevPositions3 ? HwDirectPrevSerial : 0;
    Hw.PrevSkin = bHwDirect && HwPrevRegister >= 0 ? HwDirectPrevSkin : nullptr;
    if (Hw.PrevPositions3 || Hw.PrevSkin)
        Hw.PrevPositionRegister = HwPrevRegister;
    Hw.InputsStamp = bHwDirect ? 0 : HwInputsStamp;
    Hw.Base.AlphaRef = State.HwAlphaTest ? State.HwAlphaRef / 255.f : -1.f;
    Hw.BlendEnable = State.HwAlphaBlending;
    Hw.SrcBlend = State.HwSrcBlend;
    Hw.DestBlend = State.HwDestBlend;
    for (INT i = 0; i < 4; i++)
    {
        Hw.Textures[i] = ResolveHwStage(i, Hw.ClampU[i], Hw.ClampV[i]);
        FBaseTexture* Base = State.HwTextures[i] ? State.HwTextures[i]->GetRenderInterface() : nullptr;
        Hw.Linear[i] = Base && (Base->GetRenderTargetInterface() || Base->GetFormat() == 13) ? 1 : 0;
        Hw.BumpScale[i] = State.HwBump[i];
    }
    Hw.CubeStages = GetHwProgram(State.Hardware).CubeStages;
    {
        // a stage bound with a cube where the program samples 2d, or the other way, logged once a shader
        unsigned Bound = 0;
        for (INT i = 0; i < 4; i++)
        {
            FBaseTexture* Base = State.HwTextures[i] ? State.HwTextures[i]->GetRenderInterface() : nullptr;
            if (Base && Base->GetCubemapInterface())
                Bound |= 1u << i;
        }
        static std::unordered_set<UHardwareShader*> Logged;
        if (Bound != Hw.CubeStages && Logged.insert(State.Hardware).second)
            GLog->Logf(TEXT("hw shader %s: cube stages bound 0x%x, program built for 0x%x; textures %s %s %s %s"), State.Hardware->GetName(), Bound,
                Hw.CubeStages, State.HwTextures[0] ? State.HwTextures[0]->GetName() : TEXT("none"), State.HwTextures[1] ? State.HwTextures[1]->GetName() : TEXT("none"),
                State.HwTextures[2] ? State.HwTextures[2]->GetName() : TEXT("none"), State.HwTextures[3] ? State.HwTextures[3]->GetName() : TEXT("none"));
    }
    if (Logging())
        fprintf(stderr, "hw draw type %d prims %d verts %d\n", static_cast<int>(Type), NumPrimitives, VertexCount);
    FPortZone Draw(PZ_DrawHw);
    if (bHwDirect)
    {
        const uint32_t* Indices = !Remapped.empty() ? Remapped.data() : SourceIndices;
        const INT Count = !Remapped.empty() ? static_cast<INT>(Remapped.size()) : SourceIndices ? IndexCount : 0;
        Hw.KeptIndices32 = Remapped.empty() && SourceIndices && IndexSize == 4 ? HwKeptIndices32 : nullptr;
        Hw.KeptIndexFirst = HwKeptIndexFirst;
        port::gfx::DrawHwStreams(Hw, Output, HwDirectStreams, HwDirectStreamCount, HwDirectInputs, HwInputsPerVertex, HwDirectFirst,
            Indices ? VertexCount : Min(VertexCount, IndexCount), Indices, Count, Remapped.empty() ? KeptIndices16 : nullptr);
        return;
    }
    if (!Remapped.empty())
        port::gfx::DrawHw(Hw, Output, HwInputData, VertexCount, HwInputsPerVertex, Remapped.data(), static_cast<int>(Remapped.size()), HwInputBuffer);
    else if (SourceIndices)
        port::gfx::DrawHw(Hw, Output, HwInputData, VertexCount, HwInputsPerVertex, SourceIndices, IndexCount, HwInputBuffer, KeptIndices16);
    else
        port::gfx::DrawHw(Hw, Output, HwInputData, Min(VertexCount, IndexCount), HwInputsPerVertex, nullptr, 0, HwInputBuffer);
}

static INT PrimitiveIndexCount(EPrimitiveType Type, INT NumPrimitives)
{
    switch (Type)
    {
    case PT_PointList: return NumPrimitives;
    case PT_LineList: return NumPrimitives * 2;
    case PT_LineStrip: return NumPrimitives + 1;
    case PT_TriangleList: return NumPrimitives * 3;
    case PT_TriangleStrip: return NumPrimitives + 2;
    case PT_TriangleFan: case PT_Polygon: return NumPrimitives + 2;
    case PT_QuadList: return NumPrimitives * 4;
    case PT_QuadStrip: return NumPrimitives * 2 + 2;
    default: return 0;
    }
}

void FPortRenderInterface::DrawPrimitive(EPrimitiveType PrimitiveType, INT FirstIndex, INT NumPrimitives, INT MinIndex, INT MaxIndex)
{
    DrawCalls++;
    if (Logging())
        fprintf(stderr, "prim type %d first %d num %d views %d indices %p\n", static_cast<int>(PrimitiveType), FirstIndex, NumPrimitives, static_cast<int>(Views.size()), Indices);
    if (Views.empty() || NumPrimitives <= 0)
        return;
    const INT Count = PrimitiveIndexCount(PrimitiveType, NumPrimitives);
    if (!Count)
        return;

    if (State.HwProgram)
    {
        if (!Indices)
        {
            BuildHwInputs(FirstIndex + BaseVertex, Count);
            SubmitHw(PrimitiveType, NumPrimitives, nullptr, Count);
            return;
        }
        ProfileNote(Count > 60000, "big hw draw: %d indices, index size %d, %d views, shader %s", Count, IndexSize, static_cast<int>(Views.size()), State.Hardware ? State.Hardware->GetName() : "?");
        // 32 bit indices are read where they are kept when they already start at vertex 0, which is what a whole mesh's draw does:
        // no copy of them and no rebase
        if (IndexSize == 4)
        {
            const uint32_t* Raw = reinterpret_cast<const uint32_t*>(Indices + static_cast<size_t>(FirstIndex) * 4);
            uint32_t Lowest = 0xffffffffu, Highest = 0;
            bool bKnown = false;
            if (IndexGpu)
            {
                for (const FIndexRange& Range : IndexRanges)
                    if (Range.Data == Indices && Range.First == FirstIndex && Range.Count == Count)
                    {
                        Lowest = Range.Lowest;
                        Highest = Range.Highest;
                        bKnown = true;
                        break;
                    }
            }
            if (!bKnown)
            {
                FPortZone RangeZone(PZ_IndexRange);
                for (INT i = 0; i < Count; i++)
                {
                    Lowest = Raw[i] < Lowest ? Raw[i] : Lowest;
                    Highest = Raw[i] > Highest ? Raw[i] : Highest;
                }
                if (IndexGpu && IndexRanges.size() < 64)
                    IndexRanges.push_back({Indices, FirstIndex, Count, Lowest, Highest});
            }
            if (Lowest == 0)
            {
                BuildHwInputs(BaseVertex, static_cast<INT>(Highest) + 1);
                HwKeptIndices32 = IndexGpu;
                HwKeptIndexFirst = FirstIndex;
                SubmitHw(PrimitiveType, NumPrimitives, Raw, static_cast<INT>(Highest) + 1);
                HwKeptIndices32 = nullptr;
                return;
            }
        }
        std::vector<uint32_t> Source;
        {
            FPortZone GatherZone(PZ_IndexGather);
            Source.resize(Count);
            if (IndexSize == 4)
                memcpy(Source.data(), Indices + static_cast<size_t>(FirstIndex) * 4, static_cast<size_t>(Count) * 4);
            else if (IndexSize == 2)
            {
                const uint16_t* Raw = reinterpret_cast<const uint16_t*>(Indices + static_cast<size_t>(FirstIndex) * 2);
                for (INT i = 0; i < Count; i++)
                    Source[i] = Raw[i];
            }
            else
            {
                for (INT i = 0; i < Count; i++)
                {
                    uint32_t Value = 0;
                    memcpy(&Value, Indices + (FirstIndex + i) * IndexSize, IndexSize);
                    Source[i] = Value;
                }
            }
        }
        DrawIndices(PrimitiveType, NumPrimitives, Source, BaseVertex);
        return;
    }

    port::gfx::Geometry G;
    FillGeometry(G);
    if (!Indices)
    {
        G.FirstVertex = FirstIndex + BaseVertex;
        SubmitFixed(PrimitiveType, NumPrimitives, G, nullptr, 0);
        return;
    }
    const BYTE* First = Indices + FirstIndex * IndexSize;
    G.IndexBuffer = IndexGpu;
    G.IndexData = First;
    G.IndexSize = IndexSize;
    G.FirstIndex = IndexGpu ? FirstIndex : 0;
    G.BaseVertex = BaseVertex;
    SubmitFixed(PrimitiveType, NumPrimitives, G, First, IndexSize);
}

// indices relative to vertex Base. the hardware shader path rebases them so only the vertices they use are built.
void FPortRenderInterface::DrawIndices(EPrimitiveType Type, INT NumPrimitives, std::vector<uint32_t>& Source, INT Base)
{
    if (State.HwProgram)
    {
        INT Lowest = INT_MAX, Highest = -1;
        {
            FPortZone RangeZone(PZ_IndexRange);
            for (uint32_t Value : Source)
            {
                Lowest = Min(Lowest, static_cast<INT>(Value));
                Highest = Max(Highest, static_cast<INT>(Value));
            }
            for (uint32_t& Value : Source)
                Value -= Lowest;
        }
        BuildHwInputs(Lowest + Base, Highest - Lowest + 1);
        SubmitHw(Type, NumPrimitives, Source.data(), Highest - Lowest + 1);
        return;
    }
    port::gfx::Geometry G;
    FillGeometry(G);
    G.IndexData = Source.data();
    G.IndexSize = 4;
    G.BaseVertex = Base;
    SubmitFixed(Type, NumPrimitives, G, reinterpret_cast<const BYTE*>(Source.data()), 4);
}

// 0x00260877 runs a compiled draw once per material pass. materials flatten to one pass here, so this
// reads the nv2a words back into indices. the indices are relative to the bound stream.
void FPortRenderInterface::SetupPushPasses(INT* Passes, UBOOL bSorted)
{
    FPortZone Zone(PZ_PushPasses);
    DrawCalls++;
    if (Views.empty())
        return;
    const FCompiledPushBuffer* Buffer = reinterpret_cast<const FCompiledPushBuffer*>(Passes);
    const DWORD* Words = static_cast<const DWORD*>(Buffer->Data);
    const size_t NumWords = Buffer->Size / sizeof(DWORD);
    FPushCache& Cache = PushCache[Buffer->Data];
    if (!Cache.bBuilt)
    {
        Cache.bBuilt = true;
        const DWORD* Word = Words;
        const DWORD* End = Words + NumWords;
        while (Word < End)
        {
            const DWORD Header = *Word++;
            const DWORD Method = Header & 0x1fff;
            const DWORD Count = (Header >> 18) & 0x7ff;
            // set_begin_end 0 closes the draw. the buffer size has one spare word after it, never written
            if (Method == 0x17fc && Word[0] == 0)
                break;
            if (Method == 0x1800)
            {
                for (DWORD i = 0; i < Count; i++)
                {
                    Cache.Indices.push_back(Word[i] & 0xffff);
                    Cache.Indices.push_back(Word[i] >> 16);
                }
            }
            else if (Method == 0x1808)
            {
                for (DWORD i = 0; i < Count; i++)
                    Cache.Indices.push_back(Word[i]);
            }
            Word += Count;
        }
        uint32_t Highest = 0;
        for (uint32_t Value : Cache.Indices)
            Highest = Max(Highest, Value);
        if (Highest < 0xffff)
            Cache.Narrow.assign(Cache.Indices.begin(), Cache.Indices.end());
        if (!Cache.Indices.empty())
            Cache.Buffer = Cache.Narrow.empty()
                ? port::gfx::CreateBuffer(Cache.Indices.data(), static_cast<int>(Cache.Indices.size() * 4))
                : port::gfx::CreateBuffer(Cache.Narrow.data(), static_cast<int>(Cache.Narrow.size() * 2));
    }
    if (Cache.Indices.empty())
        return;
    const INT NumTriangles = static_cast<INT>(Cache.Indices.size()) / 3;
    const bool bTwoSided = bSorted && State.Material.TwoSided && State.Cull != CM_None;
    // sorted two sided passes draw the far faces first
    const INT Culls[2] = { State.Cull == CM_CW ? 2 : 1, State.Cull == CM_CW ? 1 : 2 };
    for (INT Pass = bTwoSided ? 0 : 1; Pass < 2; Pass++)
    {
        if (bTwoSided)
            CullOverride = Culls[Pass];
        if (State.HwProgram)
        {
            // the hardware shader path draws the list rebased to its lowest vertex, kept from the first draw
            if (!Cache.bRebased)
            {
                Cache.bRebased = true;
                INT Lowest = INT_MAX, Highest = -1;
                for (uint32_t Value : Cache.Indices)
                {
                    Lowest = Min(Lowest, static_cast<INT>(Value));
                    Highest = Max(Highest, static_cast<INT>(Value));
                }
                Cache.Lowest = Lowest;
                Cache.Highest = Highest;
                Cache.Rebased.resize(Cache.Indices.size());
                for (size_t i = 0; i < Cache.Indices.size(); i++)
                    Cache.Rebased[i] = Cache.Indices[i] - Lowest;
                if (Highest - Lowest < 0xffff)
                {
                    std::vector<_WORD> Narrow(Cache.Rebased.begin(), Cache.Rebased.end());
                    Cache.RebasedBuffer = port::gfx::CreateBuffer(Narrow.data(), static_cast<int>(Narrow.size() * 2));
                }
            }
            if (!bPrecaching)
            {
                BuildHwInputs(Cache.Lowest, Cache.Highest - Cache.Lowest + 1);
                SubmitHw(PT_TriangleList, NumTriangles, Cache.Rebased.data(), Cache.Highest - Cache.Lowest + 1, Cache.RebasedBuffer);
            }
        }
        else if (!bPrecaching)
        {
            port::gfx::Geometry G;
            FillGeometry(G);
            G.IndexBuffer = Cache.Buffer;
            G.IndexSize = Cache.Narrow.empty() ? 4 : 2;
            G.IndexData = Cache.Narrow.empty() ? static_cast<const void*>(Cache.Indices.data()) : static_cast<const void*>(Cache.Narrow.data());
            G.FirstIndex = 0;
            G.BaseVertex = 0;
            SubmitFixed(PT_TriangleList, NumTriangles, G, nullptr, 0);
        }
    }
    CullOverride = -1;
}

UBOOL FPortRenderInterface::DrawPrimitiveUP(INT NumPrimitives, INT Stride, void* Data, EPrimitiveType PrimitiveType)
{
    FPortZone Zone(PZ_Canvas);
    DrawCalls++;
    if (Views.empty() || NumPrimitives <= 0)
        return 1;
    Views[0].Stride = Stride;
    const INT Count = PrimitiveIndexCount(PrimitiveType, NumPrimitives);
    SetTransient(Views[0], static_cast<const BYTE*>(Data), Count * Stride);
    if (State.HwProgram)
    {
        BuildHwInputs(0, Count);
        SubmitHw(PrimitiveType, NumPrimitives, nullptr, Count);
    }
    else
    {
        port::gfx::Geometry G;
        FillGeometry(G);
        SubmitFixed(PrimitiveType, NumPrimitives, G, nullptr, 0);
    }
    Views[0].Data = nullptr;
    Views[0].Gpu = port::gfx::Stream();
    return 1;
}

static_assert(!std::is_abstract_v<UPortRenderDevice> && !std::is_abstract_v<FPortRenderInterface>);

// a whole picture stretched over the window
void PortDrawFullscreen(UViewport* Viewport, const BYTE* Pixels, INT Width, INT Height)
{
    using namespace port::gfx;
    static void* Texture = nullptr;
    static INT TextureWidth = 0, TextureHeight = 0;
    if (!Texture || TextureWidth != Width || TextureHeight != Height)
    {
        if (Texture)
            DestroyTexture(Texture);
        Texture = CreateTexture(Format::BGRA8, Width, Height, 1);
        TextureWidth = Width;
        TextureHeight = Height;
    }
    UploadTexture(Texture, 0, Width, Height, Pixels, Width * 4);

    DrawState Draw = {};
    Draw.Matrix[0] = Draw.Matrix[5] = Draw.Matrix[10] = Draw.Matrix[15] = 1.f;
    for (INT i = 0; i < 4; i++)
        Draw.Tint[i] = 1.f;
    const float Identity[6] = { 1.f, 0.f, 0.f, 1.f, 0.f, 0.f };
    memcpy(Draw.UV, Identity, sizeof(Identity));
    memcpy(Draw.UV2, Identity, sizeof(Identity));
    memcpy(Draw.MaskUV, Identity, sizeof(Identity));
    Draw.Texture = Texture;
    Draw.CombineOp = -1;
    Draw.CombineScale = 1.f;
    Draw.ClampU = Draw.ClampV = true;
    Draw.BlendMode = Blend::Opaque;
    Draw.AlphaRef = -1.f;
    Draw.ProjectorFB = -1;
    Draw.StencilTest = 8;
    Draw.StencilFail = Draw.StencilZFail = Draw.StencilPass = 1;
    Draw.StencilMask = Draw.StencilWriteMask = 0xff;

    // x, y, z, u, v
    static const float Quad[4][5] = { { -1.f, 1.f, 0.f, 0.f, 0.f }, { 1.f, 1.f, 0.f, 1.f, 0.f }, { -1.f, -1.f, 0.f, 0.f, 1.f }, { 1.f, -1.f, 0.f, 1.f, 1.f } };
    Geometry G;
    G.Primitive = Prim::TriangleStrip;
    G.NumStreams = 1;
    G.Streams[0].Data = Quad;
    G.Streams[0].Bytes = sizeof(Quad);
    G.Streams[0].Stride = sizeof(Quad[0]);
    G.Attribs[AttribPosition] = { AttribType::Float3, 0, 0 };
    G.Attribs[AttribUV] = { AttribType::Float2, 0, 12 };
    G.VertexCount = 4;
    port::gfx::Draw(Draw, G);
}
