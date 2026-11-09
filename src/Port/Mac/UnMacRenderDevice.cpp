// the mac render device. the engine side of the backend, turning the game's draws into port::gfx calls.
#include "EngineClasses.h"
#include "UnRender.h"
#include "UnRenDev.h"
#include "UnEngineGlobals.h"
#include "UnCamera.h"
#include "PortGfx.h"
#include "HardwareShaderMsl.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <vector>

using namespace port::gfx;

class UMacRenderDevice;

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
    float Tint[4] = {1.f, 1.f, 1.f, 1.f};
    float UV[6] = {1.f, 0.f, 0.f, 1.f, 0.f, 0.f};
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
};

// level time for the texture modifiers of the material being flattened
FLOAT GFlattenTime = 0.f;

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

Blend FinalBlendMode(BYTE Mode, bool& DepthWrite)
{
    switch (Mode)
    {
    case 1: DepthWrite = false; return Blend::Modulate;
    case 2: DepthWrite = false; return Blend::Alpha;
    case 3: DepthWrite = false; return Blend::Modulate;
    case 4: DepthWrite = false; return Blend::Add;
    case 5: DepthWrite = false; return Blend::Modulate;
    case 6: DepthWrite = false; return Blend::Add;
    case 7: DepthWrite = false; return Blend::Invisible;
    case 8: DepthWrite = false; return Blend::Alpha;
    default: return Blend::Opaque;
    }
}

void Flatten(UMaterial* Material, FFlatMaterial& Out, INT Depth = 0)
{
    if (!Material || Depth > 16)
        return;
    if (UFinalBlend* Final = Cast<UFinalBlend>(Material))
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
    }
    else if (UMaterialSwitch* Switch = Cast<UMaterialSwitch>(Material))
    {
        if (Switch->Current >= 0 && Switch->Current < Switch->Materials.Num())
            Flatten(Switch->Materials[Switch->Current], Out, Depth + 1);
    }
    else if (UModifier* Modifier = Cast<UModifier>(Material))
    {
        // env maps need generated coordinates, which the backend does not have yet
        UTexModifier* TexModifier = Cast<UTexModifier>(Modifier);
        if (TexModifier && !Cast<UTexEnvMap>(TexModifier))
        {
            if (FMatrix* Matrix = TexModifier->GetMatrix(GFlattenTime))
                ApplyUVMatrix(Out, *Matrix);
        }
        Flatten(Modifier->Material, Out, Depth + 1);
    }
    else if (UShader* Shader = Cast<UShader>(Material))
    {
        if (Shader->TwoSided)
            Out.TwoSided = true;
        if (!Out.bHasBlend)
        {
            switch (Shader->OutputBlending)
            {
            case 1: Out.AlphaRef = 0.5f; break;
            case 2: Out.BlendMode = Blend::Modulate; Out.DepthWrite = false; Out.bHasBlend = true; break;
            case 3: Out.BlendMode = Blend::Add; Out.DepthWrite = false; Out.bHasBlend = true; break;
            case 4: Out.BlendMode = Blend::Invisible; Out.DepthWrite = false; Out.bHasBlend = true; break;
            case 5: Out.BlendMode = Blend::Add; Out.DepthWrite = false; Out.bHasBlend = true; break;
            case 6: Out.BlendMode = Blend::Modulate; Out.DepthWrite = false; Out.bHasBlend = true; break;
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
        Flatten(Shader->Diffuse, Out, Depth + 1);
        if (Shader->Specular)
        {
            FFlatMaterial Specular;
            Flatten(Shader->Specular, Specular, Depth + 1);
            if (Specular.Texture && Specular.Texture->GetCubemapInterface())
            {
                Flatten(Shader->SpecularityMask, SpecularMask, Depth + 1);
                Out.Cube = Specular.Texture;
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
            memcpy(Out.EmissiveUV, Emissive.UV, sizeof(Out.EmissiveUV));
            memcpy(Out.EmissiveMaskUV, EmissiveMask.UV, sizeof(Out.EmissiveMaskUV));
        }
    }
    else if (UCombiner* Combiner = Cast<UCombiner>(Material))
    {
        // inputs inherit any modifier outside the combiner, so copy it before Material1 adds its own
        FFlatMaterial Second, Mask;
        memcpy(Second.UV, Out.UV, sizeof(Out.UV));
        memcpy(Mask.UV, Out.UV, sizeof(Out.UV));
        Flatten(Combiner->Material1 ? Combiner->Material1 : Combiner->Material2, Out, Depth + 1);
        if (Combiner->Material1 && Combiner->Material2)
        {
            Flatten(Combiner->Material2, Second, Depth + 1);
            Flatten(Combiner->Mask, Mask, Depth + 1);
            Out.Texture2 = Second.Texture;
            Out.MaskTexture = Mask.Texture;
            memcpy(Out.UV2, Second.UV, sizeof(Out.UV2));
            memcpy(Out.MaskUV, Mask.UV, sizeof(Out.MaskUV));
            Out.CombineOp = Combiner->CombineOperation;
            Out.AlphaOp = Combiner->AlphaOperation;
            Out.InvertMask = Combiner->InvertMask != 0;
            Out.CombineScale = Combiner->Modulate4X ? 4.f : Combiner->Modulate2X ? 2.f : 1.f;
        }
    }
    else if (UParticleMaterial* Particle = Cast<UParticleMaterial>(Material))
    {
        Out.bHasBlend = true;
        Out.TwoSided = Particle->RenderTwoSided != 0;
        Out.DepthTest = Particle->ZTest != 0;
        Out.DepthWrite = Particle->ZWrite != 0;
        if (Particle->AlphaTest)
            Out.AlphaRef = Particle->AlphaRef / 255.f;
        switch (Particle->ParticleBlending)
        {
        case 1: case 4: Out.BlendMode = Blend::Alpha; break;
        case 2: case 5: Out.BlendMode = Blend::Modulate; break;
        case 3: case 6: Out.BlendMode = Blend::Add; break;
        default: Out.BlendMode = Blend::Opaque; break;
        }
        Flatten(Particle->BitmapMaterial, Out, Depth + 1);
    }
    else if (UConstantColor* Constant = Cast<UConstantColor>(Material))
    {
        Out.Tint[0] = Constant->Color.R / 255.f;
        Out.Tint[1] = Constant->Color.G / 255.f;
        Out.Tint[2] = Constant->Color.B / 255.f;
        Out.Tint[3] = Constant->Color.A / 255.f;
    }
    else if (UHsHologram* Hologram = Cast<UHsHologram>(Material))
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
    else if (UHardwareShaderWrapper* Wrapper = Cast<UHardwareShaderWrapper>(Material))
    {
        Flatten(Wrapper->ShaderImplementation, Out, Depth + 1);
    }
    else if (UHardwareShader* Hardware = Cast<UHardwareShader>(Material))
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
    else if (UBitmapMaterial* Bitmap = Cast<UBitmapMaterial>(Material))
    {
        Out.Texture = Bitmap->GetRenderInterface();
        if (UTexture* Texture = Cast<UTexture>(Bitmap))
        {
            if (!Out.bHasBlend)
            {
                if (Texture->bMasked)
                    Out.AlphaRef = 0.5f;
                else if (Texture->bAlphaTexture)
                {
                    Out.BlendMode = Blend::Alpha;
                    Out.DepthWrite = false;
                }
            }
        }
    }
}

// one stream's bytes and where each vertex function sits in them
struct FStreamView
{
    const BYTE* Data = nullptr;
    INT Stride = 0;
    INT Offsets[16];
    BYTE Types[16];

    FStreamView() { memset(Offsets, 0xff, sizeof(Offsets)); }
};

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

struct FCachedTexture
{
    INT Revision = -1;
    void* Handle = nullptr;
};

}

class FMacRenderInterface : public FRenderInterface
{
public:
    explicit FMacRenderInterface(UMacRenderDevice* InDevice) : Device(InDevice) { Reset(); }

    void PushState(DWORD Flags) override { Stack.push_back(State); }
    void PopState(DWORD Flags) override
    {
        if (!Stack.empty())
        {
            State = Stack.back();
            Stack.pop_back();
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
    }
    void SetLight(INT LightIndex, FDynamicLight* Light, FLOAT Scale) override
    {
        if (LightIndex < 0 || LightIndex >= MaxLights)
            return;
        State.Lights[LightIndex] = Light;
        State.LightScales[LightIndex] = Scale;
        State.NumLights = Max(State.NumLights, LightIndex + 1);
    }
    void SetShaderLight(INT LightIndex, FDynamicLight* Light, FLOAT Scale) override { SetLight(LightIndex, Light, Scale); }
    void SetDistanceFog(UBOOL Enable, FLOAT FogStart, FLOAT FogEnd, FColor Color) override
    {
        State.bFog = Enable != 0;
        State.FogStart = FogStart;
        State.FogEnd = FogEnd;
        State.FogColor = Color;
    }
    void SetGlobalColor(FColor Color) override {}
    void SetTransform(ETransformType Type, const FMatrix& Matrix) override { State.Transforms[Type] = Matrix; }
    FMatrix GetTransform(ETransformType Type) const override { return State.Transforms[Type]; }
    void SetMaterial(UMaterial* Material, FString* ErrorString, UMaterial** ErrorMaterial, INT* NumPasses) override
    {
        State.Material = FFlatMaterial();
        GFlattenTime = CurrentLevelTime();
        Flatten(Material, State.Material);
        UMaterial* Program = Material;
        if (UHardwareShaderWrapper* Wrapper = Cast<UHardwareShaderWrapper>(Program))
            Program = Wrapper->ShaderImplementation;
        State.Hardware = Cast<UHardwareShader>(Program);
        State.HwProgram = State.Hardware ? GetHwProgram(State.Hardware) : nullptr;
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
            if (State.HwProgram)
            {
                for (INT i = 0; i < 4; i++)
                    ResolveTexture(State.Hardware->Textures[i] ? State.Hardware->Textures[i]->GetRenderInterface() : nullptr, ClampU, ClampV);
            }
        }
        if (NumPasses)
            *NumPasses = 1;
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
    void SetZBias(INT ZBias) override {}
    INT SetVertexStreams(EVertexShader Shader, FVertexStream** Streams, INT NumStreams) override;
    INT SetDynamicStream(EVertexShader Shader, FVertexStream* Stream) override;
    INT SetIndexBuffer(FIndexBuffer* IndexBuffer, INT BaseIndex) override;
    INT SetDynamicIndexBuffer(FIndexBuffer* IndexBuffer, INT BaseIndex) override;
    void DrawPrimitive(EPrimitiveType PrimitiveType, INT FirstIndex, INT NumPrimitives, INT MinIndex, INT MaxIndex) override;
    INT SetUserStream(EVertexShader Shader, FVertexStream* Stream) override;
    UBOOL DrawPrimitiveUP(INT NumPrimitives, INT Stride, void* Data, EPrimitiveType PrimitiveType) override;
    DWORD* BeginPush(DWORD Size, UBOOL SetupMaterial, UBOOL ResetTexCoords) override;
    void EndPush(DWORD* Push) override;

    void Reset();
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
        FFlatMaterial Material;
        UHardwareShader* Hardware = nullptr;
        void* HwProgram = nullptr;
        INT StencilTest = 8, StencilFail = 1, StencilZFail = 1, StencilPass = 1;
        DWORD StencilRef = 0, StencilMask = 0xff, StencilWriteMask = 0xff;
        static constexpr INT MaxLightsInState = 16;
        bool bDynamicLight = false;
        INT NumLights = 0;
        FDynamicLight* Lights[MaxLightsInState] = {};
        FLOAT LightScales[MaxLightsInState] = {};
        FColor Ambient = FColor(0, 0, 0, 255);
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

    void SetStreams(FVertexStream** Streams, INT NumStreams, bool bDynamic);
    void BuildVertices(INT First, INT Count);
    void Submit(EPrimitiveType Type, INT NumPrimitives, const uint32_t* SourceIndices);
    void* ResolveTexture(FBaseTexture* Base, bool& ClampU, bool& ClampV);
    void* TargetHandle(FBaseTexture* Target);
    void* ResolveComposite(FBaseTexture* Base, FCompositeTexture* Composite);
    void* ResolveCubemap(FBaseTexture* Base);
    const BYTE* CachedStream(FVertexStream* Stream);

    UMacRenderDevice* Device;
    FState State;
    std::vector<FState> Stack;

    std::vector<FStreamView> Views;
    std::vector<std::vector<BYTE>> DynamicCopies;
    std::map<QWORD, FCachedBytes> StreamCache;
    std::map<QWORD, FCachedBytes> IndexCache;
    std::map<QWORD, FCachedTexture> TextureCache;
    std::map<UHardwareShader*, void*> HwPrograms;
    std::vector<float> HwInputs;
    INT HwInputsPerVertex = 0;
    void* GetHwProgram(UHardwareShader* Shader);
    void BuildHwInputs(INT First, INT Count);
    void FillHwConstants(port::gfx::HwDrawState& Hw);
    std::map<QWORD, void*> RenderTargets;

    const BYTE* Indices = nullptr;
    INT IndexSize = 2;
    INT BaseVertex = 0;
    std::vector<BYTE> DynamicIndices;

    std::vector<Vertex> Vertices;
    std::vector<uint32_t> Remapped;
    std::vector<DWORD> PushWords;
    std::vector<BYTE> PushVertices;
    std::vector<uint32_t> PushIndices;

    friend class UMacRenderDevice;
};

class UMacRenderDevice : public URenderDevice
{
    DECLARE_CLASS(UMacRenderDevice, URenderDevice, 0x4, UObject)
public:
    FMacRenderInterface* RenderInterface = nullptr;
    FRenderCaps Caps;
    UViewport* LockedViewport = nullptr;
    UBOOL bOpen = 0;
    UBOOL bFrameOpen = 0;

    UMacRenderDevice()
    {
        RenderInterface = new FMacRenderInterface(this);
        Caps.MaxSimultaneousTerrainLayers = 1;
        Caps.PixelShaderVersion = 0;
        Caps.HardwareTL = 1;
    }
    void Destroy() override
    {
        delete RenderInterface;
        RenderInterface = nullptr;
        Super::Destroy();
    }

    UBOOL Init() override { return 1; }
    UBOOL SetRes(UViewport* Viewport, INT NewX, INT NewY, UBOOL Fullscreen, INT ColorBytes, UBOOL bSaveSize) override
    {
        if (!bOpen)
        {
            port::gfx::Open(NewX, NewY);
            bOpen = 1;
        }
        Viewport->ResizeViewport(0x10, NewX, NewY, 1);
        return 1;
    }
    void Exit(UViewport* Viewport) override {}
    void Flush(UViewport* Viewport) override {}
    void FlushResource(QWORD CacheId) override {}
    void UpdateGamma(UViewport* Viewport) override {}
    void RestoreGamma() override {}
    UBOOL VSyncEnabled() override { return 1; }
    void EnableVSync(UBOOL bEnable) override {}
    FRenderInterface* Lock(UViewport* Viewport, BYTE* HitData, INT* HitSize) override
    {
        LockedViewport = Viewport;
        RenderInterface->Reset();
        RenderInterface->SetViewport(0, 0, Viewport->SizeX, Viewport->SizeY);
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
        port::gfx::EndFrame();
        bFrameOpen = 0;
    }
    void ReadPixels(UViewport* Viewport, FColor* Pixels) override {}
    void SetEmulationMode(INT Mode) override {}
    FRenderCaps* GetRenderCaps() override { return &Caps; }
    void TakeScreenshot(const TCHAR* Name, UViewport* Viewport, INT Width, INT Height) override {}
    UBOOL SupportsTextureFormat(BYTE Format) override { return 1; }
};

IMPLEMENT_CLASS(UMacRenderDevice, MacDrv)

void FMacRenderInterface::Reset()
{
    FrameIndex++;
    bPrecaching = false;
    State = FState();
    State.Transforms[0] = State.Transforms[1] = State.Transforms[2] = FMatrix::Identity;
    Stack.clear();
    Views.clear();
    Indices = nullptr;
}

UBOOL FMacRenderInterface::SetRenderTarget(FRenderTarget* RenderTarget, UBOOL bOwnDepthBuffer)
{
    void* Target = nullptr;
    if (RenderTarget && Device->LockedViewport && RenderTarget != &Device->LockedViewport->RenderTarget)
        Target = TargetHandle(RenderTarget);
    State.Target = Target;
    port::gfx::SetRenderTarget(Target);
    State.ViewX = State.ViewY = 0;
    if (RenderTarget)
    {
        State.ViewW = RenderTarget->GetWidth();
        State.ViewH = RenderTarget->GetHeight();
        port::gfx::SetViewport(0, 0, State.ViewW, State.ViewH);
    }
    return 1;
}

void* FMacRenderInterface::TargetHandle(FBaseTexture* Target)
{
    void*& Handle = RenderTargets[Target->GetCacheId()];
    if (!Handle)
        Handle = CreateRenderTarget(Target->GetWidth(), Target->GetHeight());
    return Handle;
}

const BYTE* FMacRenderInterface::CachedStream(FVertexStream* Stream)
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

void FMacRenderInterface::SetStreams(FVertexStream** Streams, INT NumStreams, bool bDynamic)
{
    Views.clear();
    DynamicCopies.clear();
    for (INT i = 0; i < NumStreams; i++)
    {
        FStreamView View;
        ReadLayout(Streams[i], View);
        if (bDynamic || !Streams[i]->GetCacheId() || Streams[i]->HintDynamic())
        {
            DynamicCopies.emplace_back(Streams[i]->GetSize());
            Streams[i]->GetStreamData(DynamicCopies.back().data());
            View.Data = DynamicCopies.back().data();
        }
        else
        {
            View.Data = CachedStream(Streams[i]);
        }
        Views.push_back(View);
    }
}

INT FMacRenderInterface::SetVertexStreams(EVertexShader Shader, FVertexStream** Streams, INT NumStreams)
{
    SetStreams(Streams, NumStreams, false);
    return 0;
}

INT FMacRenderInterface::SetDynamicStream(EVertexShader Shader, FVertexStream* Stream)
{
    SetStreams(&Stream, 1, true);
    return 0;
}

// a program stays null when its text uses something the translator does not handle, and the stand-in draws instead
void* FMacRenderInterface::GetHwProgram(UHardwareShader* Shader)
{
    auto Found = HwPrograms.find(Shader);
    if (Found != HwPrograms.end())
        return Found->second;
    void* Program = nullptr;
    std::string Source;
    if (Shader->StreamMapping.Num() > 0 && TranslateHardwareShader(*Shader->VertexShaderText, *Shader->PixelShaderText, Source))
        Program = port::gfx::CreateHwProgram(Source.c_str());
    if (getenv("DELTASQUAD_TEX_LOG"))
        fprintf(stderr, "hwshader %s %s\n", Shader->GetName(), Program ? "translated" : "stand-in");
    HwPrograms[Shader] = Program;
    return Program;
}

void FMacRenderInterface::BuildHwInputs(INT First, INT Count)
{
    UHardwareShader* Shader = State.Hardware;
    HwInputsPerVertex = Min(Shader->StreamMapping.Num(), 16);
    HwInputs.assign(Count * HwInputsPerVertex * 4, 0.f);
    for (INT i = 0; i < Count; i++)
    {
        for (INT Register = 0; Register < HwInputsPerVertex; Register++)
        {
            float* Out = &HwInputs[(i * HwInputsPerVertex + Register) * 4];
            Out[3] = 1.f;
            const BYTE Function = Shader->StreamMapping[Register];
            for (const FStreamView& View : Views)
            {
                if (!View.Data || Function >= 16 || View.Offsets[Function] == -1)
                    continue;
                const BYTE* Base = View.Data + (First + i) * View.Stride + View.Offsets[Function];
                switch (View.Types[Function])
                {
                case CT_Float4: memcpy(Out, Base, 16); break;
                case CT_Float3: memcpy(Out, Base, 12); break;
                case CT_Float2: memcpy(Out, Base, 8); break;
                case CT_Float1: memcpy(Out, Base, 4); break;
                default:
                    Out[0] = Base[2] / 255.f;
                    Out[1] = Base[1] / 255.f;
                    Out[2] = Base[0] / 255.f;
                    Out[3] = Base[3] / 255.f;
                    break;
                }
                break;
            }
        }
    }
}

// matrices fill four registers as transposed rows; the numbering is the SDK's EVC list
void FMacRenderInterface::FillHwConstants(port::gfx::HwDrawState& Hw)
{
    UHardwareShader* Shader = State.Hardware;
    const FMatrix& LocalToWorld = State.Transforms[TT_LocalToWorld];
    const FMatrix& WorldToCamera = State.Transforms[TT_WorldToCamera];
    const FMatrix& CameraToScreen = State.Transforms[TT_CameraToScreen];
    const FMatrix CameraToWorld = WorldToCamera.Inverse();
    const FVector Eye(CameraToWorld.M[3][0], CameraToWorld.M[3][1], CameraToWorld.M[3][2]);
    const FLOAT Time = GFlattenTime;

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

    for (INT i = 0; i < 96; i++)
    {
        const FSConstantsInfo& Info = Shader->VSConstants[i];
        const BYTE Type = Info.Type;
        if (Type >= 14 && Type <= 25)
        {
            const INT Light = (Type - 14) / 3;
            const FDynamicLight* Source = Light < State.NumLights ? State.Lights[Light] : nullptr;
            if (Source)
            {
                if ((Type - 14) % 3 == 0)
                    SetVector(i, Source->Position.X, Source->Position.Y, Source->Position.Z, 1.f);
                else if ((Type - 14) % 3 == 1)
                    SetVector(i, Source->Color.X, Source->Color.Y, Source->Color.Z, 1.f);
                else
                    SetVector(i, 1.f / Max(Source->Radius, 1.f), 0.f, 0.f, 0.f);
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
        case 7: SetMatrix(i, LocalToWorld.Inverse()); i += 3; break;
        case 8: SetVector(i, Time, Time, Time, Time); break;
        case 9: { const FLOAT V = cosf(Time); SetVector(i, V, V, V, V); break; }
        case 10: { const FLOAT V = sinf(Time); SetVector(i, V, V, V, V); break; }
        case 11: { const FLOAT V = tanf(Time); SetVector(i, V, V, V, V); break; }
        case 12: SetVector(i, Eye.X, Eye.Y, Eye.Z, 1.f); break;
        case 26: SetVector(i, State.Ambient.R / 255.f, State.Ambient.G / 255.f, State.Ambient.B / 255.f, 1.f); break;
        case 32: SetMatrix(i, LocalToWorld * WorldToCamera); i += 3; break;
        case 33:
        {
            const FVector Local = LocalToWorld.Inverse().TransformFVector(Eye);
            SetVector(i, Local.X, Local.Y, Local.Z, 1.f);
            break;
        }
        default: SetVector(i, Info.Value.X, Info.Value.Y, Info.Value.Z, Info.Value.W); break;
        }
    }
    for (INT i = 0; i < 8; i++)
    {
        const FPlane& Value = Shader->PSConstants[i].Value;
        float* Out = &Hw.PixelConstants[i * 4];
        Out[0] = Value.X;
        Out[1] = Value.Y;
        Out[2] = Value.Z;
        Out[3] = Value.W;
    }
}

// particles write nv2a words: decode them back into vertices and draw through the normal path
DWORD* FMacRenderInterface::BeginPush(DWORD Size, UBOOL SetupMaterial, UBOOL ResetTexCoords)
{
    PushWords.resize(Size / sizeof(DWORD) + 16);
    return PushWords.data();
}

void FMacRenderInterface::EndPush(DWORD* Push)
{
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
                Views[0].Data = PushVertices.data();
                BuildVertices(0, Count);
                Submit(PT_TriangleList, static_cast<INT>(PushIndices.size()) / 3, PushIndices.data());
                Views[0].Data = nullptr;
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

INT FMacRenderInterface::SetUserStream(EVertexShader Shader, FVertexStream* Stream)
{
    Views.clear();
    FStreamView View;
    ReadLayout(Stream, View);
    Views.push_back(View);
    return 0;
}

INT FMacRenderInterface::SetIndexBuffer(FIndexBuffer* IndexBuffer, INT BaseIndex)
{
    BaseVertex = BaseIndex;
    if (!IndexBuffer)
    {
        Indices = nullptr;
        return 0;
    }
    FCachedBytes& Cached = IndexCache[IndexBuffer->GetCacheId()];
    if (Cached.Revision != IndexBuffer->GetRevision() || !IndexBuffer->GetCacheId())
    {
        Cached.Bytes.resize(IndexBuffer->GetSize());
        IndexBuffer->GetContents(Cached.Bytes.data());
        Cached.Revision = IndexBuffer->GetRevision();
    }
    Indices = Cached.Bytes.data();
    IndexSize = IndexBuffer->GetIndexSize();
    return 0;
}

INT FMacRenderInterface::SetDynamicIndexBuffer(FIndexBuffer* IndexBuffer, INT BaseIndex)
{
    BaseVertex = BaseIndex;
    DynamicIndices.resize(IndexBuffer->GetSize());
    IndexBuffer->GetContents(DynamicIndices.data());
    Indices = DynamicIndices.data();
    IndexSize = IndexBuffer->GetIndexSize();
    return 0;
}

// the vertices First to First + Count - 1 in the port's own layout
void FMacRenderInterface::BuildVertices(INT First, INT Count)
{
    Vertices.resize(Count);
    FVector Eye(0.f, 0.f, 0.f);
    if (State.Material.Cube)
    {
        const FMatrix CameraToWorld = State.Transforms[TT_WorldToCamera].Inverse();
        Eye = FVector(CameraToWorld.M[3][0], CameraToWorld.M[3][1], CameraToWorld.M[3][2]);
    }
    for (INT i = 0; i < Count; i++)
    {
        Vertex& Out = Vertices[i];
        Out.X = Out.Y = Out.Z = 0.f;
        Out.U = Out.V = 0.f;
        Out.U2 = Out.V2 = 0.f;
        bool bHasDiffuse = false, bHasSpecular = false, bHasNormal = false;
        DWORD Diffuse = 0xffffffff, Specular = 0xffffffff;
        FVector Normal(0.f, 0.f, 1.f);
        const INT Index = First + i;
        for (const FStreamView& View : Views)
        {
            if (!View.Data)
                continue;
            const BYTE* Base = View.Data + Index * View.Stride;
            if (View.Offsets[FVF_Position] != -1)
                memcpy(&Out.X, Base + View.Offsets[FVF_Position], 12);
            if (View.Offsets[FVF_Normal] != -1 && View.Types[FVF_Normal] == CT_Float3)
            {
                memcpy(&Normal, Base + View.Offsets[FVF_Normal], 12);
                bHasNormal = true;
            }
            if (View.Offsets[FVF_TexCoord0] != -1)
                memcpy(&Out.U, Base + View.Offsets[FVF_TexCoord0], 8);
            if (View.Offsets[FVF_TexCoord1] != -1)
                memcpy(&Out.U2, Base + View.Offsets[FVF_TexCoord1], 8);
            if (View.Offsets[FVF_Diffuse] != -1)
            {
                memcpy(&Diffuse, Base + View.Offsets[FVF_Diffuse], 4);
                bHasDiffuse = true;
            }
            if (View.Offsets[FVF_Specular] != -1)
            {
                memcpy(&Specular, Base + View.Offsets[FVF_Specular], 4);
                bHasSpecular = true;
            }
        }
        Out.Color = State.Material.bIgnoreVertexColor ? 0xffffffff
            : bHasDiffuse ? Diffuse : (bHasSpecular && State.bStaticLight) ? (Specular | 0xff000000) : 0xffffffff;

        if (State.Material.Cube && bHasNormal)
        {
            const FMatrix& LocalToWorld = State.Transforms[TT_LocalToWorld];
            const FVector ToVertex = (LocalToWorld.TransformFVector(FVector(Out.X, Out.Y, Out.Z)) - Eye).SafeNormal();
            const FVector WorldNormal = LocalToWorld.TransformNormal(Normal).SafeNormal();
            const FVector Reflected = ToVertex - WorldNormal * (2.f * (ToVertex | WorldNormal));
            Out.RX = Reflected.X;
            Out.RY = Reflected.Y;
            Out.RZ = Reflected.Z;
        }

        if (State.bDynamicLight && bHasNormal && !State.Material.bIgnoreVertexColor)
        {
            const FMatrix& LocalToWorld = State.Transforms[TT_LocalToWorld];
            const FVector World = LocalToWorld.TransformFVector(FVector(Out.X, Out.Y, Out.Z));
            const FVector WorldNormal = LocalToWorld.TransformNormal(Normal).SafeNormal();
            FLOAT R = State.Ambient.R / 255.f, G = State.Ambient.G / 255.f, B = State.Ambient.B / 255.f;
            if (State.bStaticLight && (bHasDiffuse || bHasSpecular))
            {
                FColor Static;
                memcpy(&Static, &Out.Color, 4);
                R += Static.R / 255.f;
                G += Static.G / 255.f;
                B += Static.B / 255.f;
            }
            for (INT Light = 0; Light < State.NumLights; Light++)
            {
                const FDynamicLight* Source = State.Lights[Light];
                if (!Source)
                    continue;
                const FLOAT Intensity = Source->SampleIntensity(World, WorldNormal, 0) * State.LightScales[Light];
                R += Source->Color.X * Intensity;
                G += Source->Color.Y * Intensity;
                B += Source->Color.Z * Intensity;
            }
            FColor Lit;
            memcpy(&Lit, &Out.Color, 4);
            Lit.R = static_cast<BYTE>(Min(R, 1.f) * 255.f);
            Lit.G = static_cast<BYTE>(Min(G, 1.f) * 255.f);
            Lit.B = static_cast<BYTE>(Min(B, 1.f) * 255.f);
            memcpy(&Out.Color, &Lit, 4);
        }
    }
    if (State.HwProgram)
        BuildHwInputs(First, Count);
}

void* FMacRenderInterface::ResolveTexture(FBaseTexture* Base, bool& ClampU, bool& ClampV)
{
    ClampU = ClampV = false;
    if (!Base)
        return nullptr;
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

    FCachedTexture& Cached = TextureCache[Base->GetCacheId()];
    if (Cached.Revision == Base->GetRevision())
        return Cached.Handle;
    if (Cached.Handle)
    {
        DestroyTexture(Cached.Handle);
        Cached.Handle = nullptr;
    }
    Cached.Revision = Base->GetRevision();

    const BYTE SourceFormat = Base->GetFormat();
    Format Target = Format::BGRA8;
    INT BlockBytes = 0;
    if (SourceFormat == 3) { Target = Format::DXT1; BlockBytes = 8; }
    else if (SourceFormat == 7) { Target = Format::DXT3; BlockBytes = 16; }
    else if (SourceFormat == 8) { Target = Format::DXT5; BlockBytes = 16; }
    else if (SourceFormat != 0 && SourceFormat != 5) return nullptr;

    std::vector<BYTE> Buffer;
    const auto MipHasData = [&](INT Mip)
    {
        const INT W = Max(Base->GetWidth() >> Mip, 1);
        const INT H = Max(Base->GetHeight() >> Mip, 1);
        const INT Row = BlockBytes ? (Max(W, 4) / 4) * BlockBytes : W * 4;
        Buffer.resize(Row * (BlockBytes ? Max(H, 4) / 4 : H));
        return Source->GetTextureData(Mip, Buffer.data(), Row, BlockBytes ? SourceFormat : 5, 0, 0) != 0;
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
        const INT Row = BlockBytes ? BlocksWide * BlockBytes : W * 4;
        Buffer.resize(Row * (BlockBytes ? BlocksHigh : H));
        const UBOOL bGot = Source->GetTextureData(First + Level, Buffer.data(), Row, BlockBytes ? SourceFormat : 5, 0, 0);
        if (bGot)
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
void* FMacRenderInterface::ResolveCubemap(FBaseTexture* Base)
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
void* FMacRenderInterface::ResolveComposite(FBaseTexture* Base, FCompositeTexture* Composite)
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

void FMacRenderInterface::Submit(EPrimitiveType Type, INT NumPrimitives, const uint32_t* SourceIndices)
{
    if (Vertices.empty() || bPrecaching)
        return;
    DrawState Draw;
    const FMatrix Combined = State.Transforms[TT_LocalToWorld] * State.Transforms[TT_WorldToCamera] * State.Transforms[TT_CameraToScreen];
    memcpy(Draw.Matrix, &Combined, sizeof(Draw.Matrix));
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
    const bool bFogBlack = State.Material.BlendMode == Blend::Add;
    const bool bFogWhite = State.Material.BlendMode == Blend::Modulate;
    Draw.Cube = ResolveCubemap(State.Material.Cube);
    Draw.CubeMask = ResolveTexture(State.Material.CubeMask, CombineClampU, CombineClampV);
    memcpy(Draw.CubeMaskUV, State.Material.CubeMaskUV, sizeof(Draw.CubeMaskUV));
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
    Draw.FogColor[0] = bFogBlack ? 0.f : bFogWhite ? 1.f : State.FogColor.R / 255.f;
    Draw.FogColor[1] = bFogBlack ? 0.f : bFogWhite ? 1.f : State.FogColor.G / 255.f;
    Draw.FogColor[2] = bFogBlack ? 0.f : bFogWhite ? 1.f : State.FogColor.B / 255.f;
    Draw.Texture = ResolveTexture(State.Material.Texture, Draw.ClampU, Draw.ClampV);
    bool LightClampU, LightClampV;
    Draw.Lightmap = ResolveTexture(State.Lightmap, LightClampU, LightClampV);
    Draw.Modulate2X = State.bModulate2X;
    Draw.BlendMode = State.Material.BlendMode;
    Draw.DepthTest = State.Material.DepthTest && State.bDepth;
    Draw.DepthWrite = State.Material.DepthWrite && State.bDepth;
    Draw.AlphaRef = State.Material.AlphaRef;
    Draw.Cull = (State.Material.TwoSided || State.Cull == CM_None) ? 0 : (State.Cull == CM_CW ? 1 : 2);

    // dev aid: DELTASQUAD_GPU_LOG=n logs every draw of the first frame after n that draws anything
    if (Logging())
        fprintf(stderr, "draw type %d prims %d verts %d tex %p blend %d depth %d/%d cull %d m0 %.3f m5 %.3f m14 %.3f v0 %.1f %.1f %.1f\n", static_cast<int>(Type),
            NumPrimitives, static_cast<int>(Vertices.size()), Draw.Texture, static_cast<int>(Draw.BlendMode), Draw.DepthTest, Draw.DepthWrite, Draw.Cull,
            Draw.Matrix[0], Draw.Matrix[5], Draw.Matrix[14], Vertices[0].X, Vertices[0].Y, Vertices[0].Z);
    if (Logging())
    {
        const float* M = Draw.Matrix;
        const Vertex& V = Vertices[Vertices.size() / 2];
        const float C[4] = {V.X * M[0] + V.Y * M[4] + V.Z * M[8] + M[12], V.X * M[1] + V.Y * M[5] + V.Z * M[9] + M[13],
            V.X * M[2] + V.Y * M[6] + V.Z * M[10] + M[14], V.X * M[3] + V.Y * M[7] + V.Z * M[11] + M[15]};
        fprintf(stderr, "  target %p view %d %d %d %d clip %.3f %.3f %.3f color %08x tint %.2f %.2f %.2f %.2f ref %.2f\n", State.Target, State.ViewX, State.ViewY, State.ViewW, State.ViewH,
            C[0] / C[3], C[1] / C[3], C[2] / C[3], V.Color, Draw.Tint[0], Draw.Tint[1], Draw.Tint[2], Draw.Tint[3], Draw.AlphaRef);
    }

    Prim Output = Prim::Triangles;
    INT IndexCount = 0;
    const INT VertexCount = static_cast<INT>(Vertices.size());
    Remapped.clear();
    auto At = [&](INT i) { return SourceIndices ? SourceIndices[i] : static_cast<uint32_t>(i); };

    switch (Type)
    {
    case PT_PointList: Output = Prim::Points; IndexCount = NumPrimitives; break;
    case PT_LineList: Output = Prim::Lines; IndexCount = NumPrimitives * 2; break;
    case PT_LineStrip: Output = Prim::LineStrip; IndexCount = NumPrimitives + 1; break;
    case PT_TriangleList: IndexCount = NumPrimitives * 3; break;
    case PT_TriangleStrip: Output = Prim::TriangleStrip; IndexCount = NumPrimitives + 2; break;
    case PT_TriangleFan:
    case PT_Polygon:
        for (INT i = 0; i < NumPrimitives; i++)
        {
            Remapped.push_back(At(0));
            Remapped.push_back(At(i + 1));
            Remapped.push_back(At(i + 2));
        }
        break;
    case PT_QuadList:
        for (INT i = 0; i < NumPrimitives; i++)
        {
            const INT Q = i * 4;
            for (INT Corner : {0, 1, 2, 0, 2, 3})
                Remapped.push_back(At(Q + Corner));
        }
        break;
    case PT_QuadStrip:
        for (INT i = 0; i < NumPrimitives; i++)
        {
            const INT Q = i * 2;
            for (INT Corner : {0, 1, 2, 2, 1, 3})
                Remapped.push_back(At(Q + Corner));
        }
        break;
    default:
        return;
    }

    if (State.HwProgram)
    {
        static port::gfx::HwDrawState Hw;
        Hw.Base = Draw;
        Hw.Program = State.HwProgram;
        FillHwConstants(Hw);
        UHardwareShader* Shader = State.Hardware;
        Hw.Base.AlphaRef = Shader->AlphaTest ? Shader->AlphaRef / 255.f : -1.f;
        Hw.BlendEnable = Shader->AlphaBlending != 0;
        Hw.SrcBlend = Shader->SrcBlend;
        Hw.DestBlend = Shader->DestBlend;
        for (INT i = 0; i < 4; i++)
        {
            FBaseTexture* Base = Shader->Textures[i] ? Shader->Textures[i]->GetRenderInterface() : nullptr;
            Hw.Textures[i] = ResolveTexture(Base, Hw.ClampU[i], Hw.ClampV[i]);
            Hw.Linear[i] = Base && Base->GetRenderTargetInterface() ? 1 : 0;
        }
        if (!Remapped.empty())
            port::gfx::DrawHw(Hw, Output, HwInputs.data(), VertexCount, HwInputsPerVertex, Remapped.data(), static_cast<int>(Remapped.size()));
        else if (SourceIndices)
            port::gfx::DrawHw(Hw, Output, HwInputs.data(), VertexCount, HwInputsPerVertex, SourceIndices, IndexCount);
        else
            port::gfx::DrawHw(Hw, Output, HwInputs.data(), Min(VertexCount, IndexCount), HwInputsPerVertex, nullptr, 0);
        return;
    }

    if (!Remapped.empty())
        port::gfx::Draw(Draw, Output, Vertices.data(), VertexCount, Remapped.data(), static_cast<int>(Remapped.size()));
    else if (SourceIndices)
        port::gfx::Draw(Draw, Output, Vertices.data(), VertexCount, SourceIndices, IndexCount);
    else
        port::gfx::Draw(Draw, Output, Vertices.data(), Min(VertexCount, IndexCount), nullptr, 0);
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

void FMacRenderInterface::DrawPrimitive(EPrimitiveType PrimitiveType, INT FirstIndex, INT NumPrimitives, INT MinIndex, INT MaxIndex)
{
    DrawCalls++;
    if (Logging())
        fprintf(stderr, "prim type %d first %d num %d views %d indices %p\n", static_cast<int>(PrimitiveType), FirstIndex, NumPrimitives, static_cast<int>(Views.size()), Indices);
    if (Views.empty() || NumPrimitives <= 0)
        return;
    const INT Count = PrimitiveIndexCount(PrimitiveType, NumPrimitives);
    if (!Count)
        return;

    if (!Indices)
    {
        BuildVertices(FirstIndex + BaseVertex, Count);
        Submit(PrimitiveType, NumPrimitives, nullptr);
        return;
    }

    std::vector<uint32_t> Source(Count);
    INT Lowest = INT_MAX, Highest = -1;
    for (INT i = 0; i < Count; i++)
    {
        uint32_t Value = 0;
        memcpy(&Value, Indices + (FirstIndex + i) * IndexSize, IndexSize);
        Source[i] = Value;
        Lowest = Min(Lowest, static_cast<INT>(Value));
        Highest = Max(Highest, static_cast<INT>(Value));
    }
    for (uint32_t& Value : Source)
        Value -= Lowest;
    BuildVertices(Lowest + BaseVertex, Highest - Lowest + 1);
    Submit(PrimitiveType, NumPrimitives, Source.data());
}

UBOOL FMacRenderInterface::DrawPrimitiveUP(INT NumPrimitives, INT Stride, void* Data, EPrimitiveType PrimitiveType)
{
    DrawCalls++;
    if (Views.empty() || NumPrimitives <= 0)
        return 1;
    Views[0].Data = static_cast<const BYTE*>(Data);
    Views[0].Stride = Stride;
    const INT Count = PrimitiveIndexCount(PrimitiveType, NumPrimitives);
    BuildVertices(0, Count);
    Submit(PrimitiveType, NumPrimitives, nullptr);
    Views[0].Data = nullptr;
    return 1;
}

static_assert(!std::is_abstract_v<UMacRenderDevice> && !std::is_abstract_v<FMacRenderInterface>);
