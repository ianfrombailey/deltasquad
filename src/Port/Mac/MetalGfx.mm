#include <atomic>
#import <Cocoa/Cocoa.h>
#import <Metal/Metal.h>
#import <QuartzCore/CAMetalLayer.h>
#include <cstdio>
#include <cstdlib>
#include <map>
#include "PortGfx.h"
#include "HardwareShaderMsl.h"

using namespace port::gfx;

@interface PortWindowDelegate : NSObject <NSWindowDelegate>
@end

std::atomic<bool> GWindowFullscreen{false};

@implementation PortWindowDelegate
- (BOOL)windowShouldClose:(NSWindow*)sender
{
    // the app delegate turns this into a request the game thread acts on
    [NSApp terminate:nil];
    return NO;
}
- (void)windowDidEnterFullScreen:(NSNotification*)notification
{
    GWindowFullscreen = true;
}
- (void)windowDidExitFullScreen:(NSNotification*)notification
{
    GWindowFullscreen = false;
}
@end

extern bool GMetalDumpRequest;

namespace {

const char* const GShaderSource = R"(
#include <metal_stdlib>
using namespace metal;
struct VIn { float3 pos [[attribute(0)]]; float4 color [[attribute(1)]]; float2 uv [[attribute(2)]]; float2 uv2 [[attribute(3)]]; float3 refl [[attribute(4)]]; float3 proj [[attribute(5)]]; float2 grad [[attribute(6)]]; float atten [[attribute(7)]]; float3 env [[attribute(8)]]; float3 senv [[attribute(9)]]; };
struct VOut { float4 pos [[position]]; float4 color; float2 uv; float2 uv2; float2 uvB; float2 uvM; float2 uvE; float2 uvEM; float2 uvCM; float3 refl; float viewW; float3 proj; float2 grad; float atten; float2 uvD; float2 uvO; float3 env; float2 uvBump; float3 senv; float2 uvSM; };
struct VU { float4x4 m; float4 tint; float4 uvU; float4 uvV; float4 bU; float4 bV; float4 mU; float4 mV; float4 eU; float4 eV; float4 emU; float4 emV; float4 cmU; float4 cmV; float4 dU; float4 dV; float4 oU; float4 oV; float4 bmU; float4 bmV; float4 smU; float4 smV; };
struct FU { float alphaRef; int hasTex; int hasLightmap; int modulate2x; int combineOp; int alphaOp; int invertMask; int hasMask; float combineScale;
    float fogStart; float fogEnd; int useFog; float4 fogColor; int hasEmissive; int hasEmissiveMask; int hasCube; int hasCubeMask; int projFB; int projBase; int hasGradient; int hasBase; int hasEnv; int terrainWeight; int hasDetail; int hasOpacity; int ignoreTexAlpha; int maskSource; float maskConstant; int particleMode;
    int hasDEnv; int dEnvCube; int dEnvOp; int hasBump; float bumpScale; int bumpLuma; float lumaScale; float lumaOffset;
    int hasSEnv; int sEnvCube; int sOp; float sBumpScale; float sLumaScale; float sLumaOffset; int hasSMask; int sMaskFromBase; int hasEmissiveColor; float emissiveR; float emissiveG; float emissiveB; int maskEmission; };
vertex VOut vs(VIn i [[stage_in]], constant VU& u [[buffer(1)]])
{
    VOut o;
    o.pos = u.m * float4(i.pos, 1.0);
    o.color = i.color * u.tint;
    const float3 t = float3(i.uv, 1.0);
    o.uv = float2(dot(t, u.uvU.xyz), dot(t, u.uvV.xyz));
    o.uvB = float2(dot(t, u.bU.xyz), dot(t, u.bV.xyz));
    o.uvM = float2(dot(t, u.mU.xyz), dot(t, u.mV.xyz));
    o.uvE = float2(dot(t, u.eU.xyz), dot(t, u.eV.xyz));
    o.uvEM = float2(dot(t, u.emU.xyz), dot(t, u.emV.xyz));
    o.uvCM = float2(dot(t, u.cmU.xyz), dot(t, u.cmV.xyz));
    o.uvD = float2(dot(t, u.dU.xyz), dot(t, u.dV.xyz));
    o.uvO = float2(dot(t, u.oU.xyz), dot(t, u.oV.xyz));
    o.uvBump = float2(dot(t, u.bmU.xyz), dot(t, u.bmV.xyz));
    o.env = i.env;
    o.senv = i.senv;
    o.uvSM = float2(dot(t, u.smU.xyz), dot(t, u.smV.xyz));
    o.refl = i.refl;
    o.viewW = o.pos.w;
    o.uv2 = i.uv2;
    // modifiers apply before the per pixel divide, so they scale the homogeneous coordinate
    o.proj = float3(dot(i.proj, u.uvU.xyz), dot(i.proj, u.uvV.xyz), i.proj.z);
    o.grad = i.grad;
    o.atten = i.atten;
    return o;
}
fragment float4 fs(VOut i [[stage_in]], constant FU& u [[buffer(0)]], texture2d<float> t [[texture(0)]], sampler s [[sampler(0)]],
    texture2d<float> lm [[texture(1)]], sampler ls [[sampler(1)]],
    texture2d<float> t2 [[texture(2)]], sampler s2 [[sampler(2)]],
    texture2d<float> mt [[texture(3)]], sampler ms [[sampler(3)]],
    texture2d<float> et [[texture(4)]], sampler es [[sampler(4)]],
    texture2d<float> emt [[texture(5)]], sampler ems [[sampler(5)]],
    texturecube<float> ct [[texture(6)]], sampler cs [[sampler(6)]],
    texture2d<float> cmt [[texture(7)]], sampler cms [[sampler(7)]],
    texture2d<float> gt [[texture(8)]], sampler gs [[sampler(8)]],
    texture2d<float> st [[texture(9)]], sampler ss [[sampler(9)]],
    texture2d<float> dt [[texture(10)]], sampler ds [[sampler(10)]],
    texture2d<float> ot [[texture(11)]], sampler os [[sampler(11)]],
    texture2d<float> det [[texture(12)]], sampler des [[sampler(12)]],
    texturecube<float> dct [[texture(13)]], sampler dcs [[sampler(13)]],
    texture2d<float> bt [[texture(14)]], sampler bs [[sampler(14)]],
    texture2d<float> sst [[texture(15)]], texturecube<float> sct [[texture(16)]], texture2d<float> smt [[texture(17)]])
{
    if (u.projFB >= 0)
    {
        const float4 p = t.sample(s, i.proj.xy / i.proj.z);
        float3 rgb = p.rgb;
        float alpha = p.a;
        if (u.hasBase)
        {
            const float4 b = t2.sample(s2, i.uvB);
            switch (u.projBase)
            {
            case 1: rgb = p.rgb * b.rgb * 2.0; break;
            case 2: rgb = mix(b.rgb, p.rgb, p.a); break;
            case 4: rgb = p.rgb * b.rgb * 4.0; break;
            default: break;
            }
        }
        float3 fade = float3(i.atten) * i.color.rgb;
        float fadeAlpha = i.atten * i.color.a;
        int stages = 1;
        if (u.hasGradient)
        {
            const float4 g = gt.sample(gs, i.grad);
            fade *= g.rgb;
            fadeAlpha *= g.a;
            stages = 2;
        }
        switch (u.projFB)
        {
        case 2: alpha *= fadeAlpha; break;
        case 3: rgb *= fade; break;
        case 4: rgb *= fade * float(stages) * 2.0; alpha *= fadeAlpha; break;
        default: rgb = mix(float3(0.5), rgb, fade); break;
        }
        float4 out = float4(rgb, alpha);
        if (u.useFog)
            out.rgb = mix(u.fogColor.rgb, out.rgb, clamp((u.fogEnd - i.viewW) / max(u.fogEnd - u.fogStart, 0.001), 0.0, 1.0));
        if (u.alphaRef >= 0.0 && out.a < u.alphaRef)
            discard_fragment();
        return out;
    }
    float4 c = i.color;
    float baseAlpha = 1.0;
    float emission = 0.0;
    float3 unlit = float3(0.0);
    if (u.hasTex)
    {
        float4 a = t.sample(s, i.uv);
        baseAlpha = a.a;
        if (u.combineOp >= 0)
        {
            const float4 b = t2.sample(s2, i.uvB);
            float4 m = i.color;
            if (u.maskSource == 2)
                m = float4(u.maskConstant);
            else if (u.maskSource == 3)
                m = a;
            else if (u.maskSource == 0)
            {
                m = u.hasMask ? mt.sample(ms, i.uvM) : float4(1.0);
                if (u.invertMask)
                    m = 1.0 - m;
            }
            float3 rgb = a.rgb;
            switch (u.combineOp)
            {
            case 1: rgb = b.rgb; break;
            case 2: rgb = a.rgb * b.rgb; break;
            case 3: rgb = a.rgb + b.rgb; break;
            case 4: rgb = a.rgb - b.rgb; break;
            case 5: rgb = mix(a.rgb, b.rgb, m.a); break;
            case 6: rgb = a.rgb + b.rgb * m.a; break;
            case 7: rgb = m.rgb; break;
            default: break;
            }
            float alpha = m.a;
            switch (u.alphaOp)
            {
            case 1: alpha = a.a * b.a; break;
            case 2: alpha = a.a + b.a; break;
            case 3: alpha = a.a; break;
            case 4: alpha = b.a; break;
            case 5: alpha = mix(a.a, b.a, m.a); break;
            default: break;
            }
            a = float4(rgb * u.combineScale, alpha);
            emission = m.a;
            unlit = a.rgb;
        }
        if (u.particleMode == 2)
        {
            a = mix(a, t.sample(s, i.uv2), i.color.a);
            c.a = 1.0;
        }
        else if (u.particleMode == 1)
        {
            a.rgb = mix(i.color.rgb, a.rgb, i.color.a);
            c.rgb = float3(1.0);
        }
        if (u.hasOpacity)
            a.a = ot.sample(os, i.uvO).a;
        else if (u.ignoreTexAlpha)
            a.a = 1.0;
        c *= a;
    }
    if (u.terrainWeight != 0 && u.hasMask)
    {
        const float w = mt.sample(ms, i.uv2).a;
        if (u.terrainWeight == 1)
            c.rgb *= w;
        else
            c.a *= w;
    }
    if (u.hasLightmap)
        c.rgb *= lm.sample(ls, i.uv2).rgb;
    if (u.modulate2x)
        c.rgb *= 2.0;
    if (u.maskEmission)
        c.rgb = mix(c.rgb, unlit, emission);
    if (u.hasDEnv)
    {
        // a bump map moves the env map's coordinates by its signed (du, dv) and scales it by its luminance
        const float4 b = u.hasBump ? bt.sample(bs, i.uvBump) : float4(0.0, 0.0, 0.0, 1.0);
        float3 e = u.dEnvCube ? dct.sample(dcs, i.env).rgb : det.sample(des, i.env.xy + b.rg * u.bumpScale).rgb;
        if (u.bumpLuma)
            e *= saturate(b.a * u.lumaScale + u.lumaOffset);
        c.rgb = u.dEnvOp == 1 ? c.rgb + e : c.rgb * e * 2.0;
    }
    if (u.hasSEnv)
    {
        const float4 b = u.hasBump ? bt.sample(bs, i.uvBump) : float4(0.0, 0.0, 0.0, 1.0);
        float3 e = u.sEnvCube ? sct.sample(dcs, i.senv).rgb : sst.sample(des, i.senv.xy + b.rg * u.sBumpScale).rgb;
        if (u.hasBump)
            e *= saturate(b.a * u.sLumaScale + u.sLumaOffset);
        if (u.sOp == 0)
            c.rgb += e * i.color.rgb;
        else if (u.sOp == 1)
            c.rgb += e;
        else
            c.rgb += e * (u.sMaskFromBase ? baseAlpha : u.hasSMask ? smt.sample(bs, i.uvSM).a : 1.0);
    }
    if (u.hasDetail)
        c.rgb = saturate(c.rgb * dt.sample(ds, i.uvD).rgb * 2.0);
    if (u.hasEmissive)
    {
        const float amount = u.hasEmissiveMask ? emt.sample(ems, i.uvEM).a : 1.0;
        c.rgb = mix(c.rgb, et.sample(es, i.uvE).rgb, amount);
    }
    if (u.hasEmissiveColor)
        c.rgb = float3(u.emissiveR, u.emissiveG, u.emissiveB);
    if (u.hasCube)
        c.rgb += ct.sample(cs, i.refl).rgb * (u.hasCubeMask ? cmt.sample(cms, i.uvCM).a : 1.0);
    if (u.hasEnv)
        c.rgb += st.sample(ss, i.refl.xy).rgb * (u.hasCubeMask ? cmt.sample(cms, i.uvCM).a : 1.0);
    if (u.useFog)
        c.rgb = mix(u.fogColor.rgb, c.rgb, clamp((u.fogEnd - i.viewW) / max(u.fogEnd - u.fogStart, 0.001), 0.0, 1.0));
    if (u.alphaRef >= 0.0 && c.a < u.alphaRef)
        discard_fragment();
    return c;
}
)";

struct VertexUniforms { float Matrix[16]; float Tint[4]; float UVU[4]; float UVV[4]; float BU[4]; float BV[4]; float MU[4]; float MV[4]; float EU[4]; float EV[4]; float EMU[4]; float EMV[4]; float CMU[4]; float CMV[4]; float DU[4]; float DV[4]; float OU[4]; float OV[4]; float BMU[4]; float BMV[4]; float SMU[4]; float SMV[4]; };
struct FragmentUniforms { float AlphaRef; int HasTexture; int HasLightmap; int Modulate2X; int CombineOp; int AlphaOp; int InvertMask; int HasMask; float CombineScale;
    float FogStart; float FogEnd; int UseFog; float FogColor[4]; int HasEmissive; int HasEmissiveMask; int HasCube; int HasCubeMask; int ProjFB; int ProjBase; int HasGradient; int HasBase; int HasEnv; int TerrainWeight; int HasDetail; int HasOpacity; int IgnoreTexAlpha; int MaskSource; float MaskConstant; int ParticleMode;
    int HasDEnv; int DEnvCube; int DEnvOp; int HasBump; float BumpScale; int BumpLuma; float LumaScale; float LumaOffset;
    int HasSEnv; int SEnvCube; int SOp; float SBumpScale; float SLumaScale; float SLumaOffset; int HasSMask; int SMaskFromBase; int HasEmissiveColor; float EmissiveR; float EmissiveG; float EmissiveB; int MaskEmission; };

// the shader wants a coordinate's u and v rows of the three by two matrix
void SplitUV(const float UV[6], float U[4], float V[4])
{
    U[0] = UV[0]; U[1] = UV[2]; U[2] = UV[4]; U[3] = 0.f;
    V[0] = UV[1]; V[1] = UV[3]; V[2] = UV[5]; V[3] = 0.f;
}

id<MTLDevice> GMetalDevice;
id<MTLCommandQueue> GQueue;
CAMetalLayer* GLayer;
NSWindow* GWindow;
PortWindowDelegate* GDelegate;

id<MTLRenderPipelineState> GPipelines[static_cast<int>(Blend::Count)];
std::map<uint64_t, id<MTLDepthStencilState>> GDepthStates;
id<MTLSamplerState> GSamplers[4];
id<MTLTexture> GDepthTexture;
id<MTLTexture> GOffscreen;

struct FTarget
{
    id<MTLTexture> Color;
    id<MTLTexture> Depth;
    int Width, Height;
};
FTarget* GCurrentTarget;

id<MTLCommandBuffer> GCommands;
id<CAMetalDrawable> GDrawable;
id<MTLTexture> GTarget;
id<MTLTexture> GBackBuffer;
id<MTLTexture> GCurrentDepth;
id<MTLRenderCommandEncoder> GEncoder;

int GTargetWidth, GTargetHeight;
int GViewportX, GViewportY, GViewportW, GViewportH;
bool GClearColor, GClearDepth, GClearStencil;
unsigned GClearStencilValue;
MTLClearColor GClearColorValue;
double GClearDepthValue;

bool NoPresent()
{
    static const bool Value = getenv("DELTASQUAD_NOPRESENT") != nullptr;
    return Value;
}

id<MTLRenderPipelineState> MakePipeline(id<MTLLibrary> Library, Blend Mode)
{
    MTLVertexDescriptor* Vertices = [MTLVertexDescriptor vertexDescriptor];
    Vertices.attributes[0].format = MTLVertexFormatFloat3;
    Vertices.attributes[0].offset = offsetof(Vertex, X);
    Vertices.attributes[1].format = MTLVertexFormatUChar4Normalized_BGRA;
    Vertices.attributes[1].offset = offsetof(Vertex, Color);
    Vertices.attributes[2].format = MTLVertexFormatFloat2;
    Vertices.attributes[2].offset = offsetof(Vertex, U);
    Vertices.attributes[3].format = MTLVertexFormatFloat2;
    Vertices.attributes[3].offset = offsetof(Vertex, U2);
    Vertices.attributes[4].format = MTLVertexFormatFloat3;
    Vertices.attributes[4].offset = offsetof(Vertex, RX);
    Vertices.attributes[5].format = MTLVertexFormatFloat3;
    Vertices.attributes[5].offset = offsetof(Vertex, PS);
    Vertices.attributes[6].format = MTLVertexFormatFloat2;
    Vertices.attributes[6].offset = offsetof(Vertex, GS);
    Vertices.attributes[7].format = MTLVertexFormatFloat;
    Vertices.attributes[7].offset = offsetof(Vertex, Atten);
    Vertices.attributes[8].format = MTLVertexFormatFloat3;
    Vertices.attributes[8].offset = offsetof(Vertex, EX);
    Vertices.attributes[9].format = MTLVertexFormatFloat3;
    Vertices.attributes[9].offset = offsetof(Vertex, SX);
    Vertices.layouts[0].stride = sizeof(Vertex);

    MTLRenderPipelineDescriptor* Desc = [MTLRenderPipelineDescriptor new];
    Desc.vertexFunction = [Library newFunctionWithName:@"vs"];
    Desc.fragmentFunction = [Library newFunctionWithName:@"fs"];
    Desc.vertexDescriptor = Vertices;
    Desc.depthAttachmentPixelFormat = MTLPixelFormatDepth32Float_Stencil8;
    Desc.stencilAttachmentPixelFormat = MTLPixelFormatDepth32Float_Stencil8;
    MTLRenderPipelineColorAttachmentDescriptor* Color = Desc.colorAttachments[0];
    Color.pixelFormat = MTLPixelFormatBGRA8Unorm;
    Color.blendingEnabled = Mode != Blend::Opaque;
    switch (Mode)
    {
    case Blend::Alpha:
        Color.sourceRGBBlendFactor = Color.sourceAlphaBlendFactor = MTLBlendFactorSourceAlpha;
        Color.destinationRGBBlendFactor = Color.destinationAlphaBlendFactor = MTLBlendFactorOneMinusSourceAlpha;
        break;
    case Blend::Add:
        Color.sourceRGBBlendFactor = Color.sourceAlphaBlendFactor = MTLBlendFactorOne;
        Color.destinationRGBBlendFactor = Color.destinationAlphaBlendFactor = MTLBlendFactorOne;
        break;
    case Blend::Modulate:
        Color.sourceRGBBlendFactor = Color.sourceAlphaBlendFactor = MTLBlendFactorDestinationColor;
        Color.destinationRGBBlendFactor = Color.destinationAlphaBlendFactor = MTLBlendFactorZero;
        break;
    case Blend::Modulate2X:
        Color.sourceRGBBlendFactor = Color.sourceAlphaBlendFactor = MTLBlendFactorDestinationColor;
        Color.destinationRGBBlendFactor = Color.destinationAlphaBlendFactor = MTLBlendFactorSourceColor;
        break;
    case Blend::Premultiplied:
        Color.sourceRGBBlendFactor = Color.sourceAlphaBlendFactor = MTLBlendFactorOne;
        Color.destinationRGBBlendFactor = Color.destinationAlphaBlendFactor = MTLBlendFactorOneMinusSourceAlpha;
        break;
    case Blend::Invisible:
        Color.sourceRGBBlendFactor = Color.sourceAlphaBlendFactor = MTLBlendFactorZero;
        Color.destinationRGBBlendFactor = Color.destinationAlphaBlendFactor = MTLBlendFactorOne;
        break;
    case Blend::Darken:
        Color.sourceRGBBlendFactor = Color.sourceAlphaBlendFactor = MTLBlendFactorZero;
        Color.destinationRGBBlendFactor = Color.destinationAlphaBlendFactor = MTLBlendFactorOneMinusSourceColor;
        break;
    case Blend::Screen:
        Color.sourceRGBBlendFactor = Color.sourceAlphaBlendFactor = MTLBlendFactorOne;
        Color.destinationRGBBlendFactor = Color.destinationAlphaBlendFactor = MTLBlendFactorOneMinusSourceColor;
        break;
    case Blend::AlphaAdd:
        Color.sourceRGBBlendFactor = Color.sourceAlphaBlendFactor = MTLBlendFactorSourceAlpha;
        Color.destinationRGBBlendFactor = Color.destinationAlphaBlendFactor = MTLBlendFactorOne;
        break;
    default:
        break;
    }
    NSError* Error = nil;
    id<MTLRenderPipelineState> Result = [GMetalDevice newRenderPipelineStateWithDescriptor:Desc error:&Error];
    if (!Result)
        NSLog(@"pipeline: %@", Error);
    return Result;
}

MTLCompareFunction StencilCompare(int Value)
{
    switch (Value)
    {
    case 1: return MTLCompareFunctionNever;
    case 2: return MTLCompareFunctionLess;
    case 3: return MTLCompareFunctionEqual;
    case 4: return MTLCompareFunctionLessEqual;
    case 5: return MTLCompareFunctionGreater;
    case 6: return MTLCompareFunctionNotEqual;
    case 7: return MTLCompareFunctionGreaterEqual;
    default: return MTLCompareFunctionAlways;
    }
}

MTLStencilOperation StencilOperation(int Value)
{
    switch (Value)
    {
    case 2: return MTLStencilOperationZero;
    case 3: return MTLStencilOperationReplace;
    case 4: return MTLStencilOperationIncrementClamp;
    case 5: return MTLStencilOperationDecrementClamp;
    case 6: return MTLStencilOperationInvert;
    case 7: return MTLStencilOperationIncrementWrap;
    case 8: return MTLStencilOperationDecrementWrap;
    default: return MTLStencilOperationKeep;
    }
}

id<MTLDepthStencilState> DepthState(const port::gfx::DrawState& S)
{
    const uint64_t Key = (S.DepthTest ? 1ull : 0ull) | (S.DepthWrite ? 2ull : 0ull)
        | (static_cast<uint64_t>(S.StencilTest & 15) << 2) | (static_cast<uint64_t>(S.StencilFail & 15) << 6)
        | (static_cast<uint64_t>(S.StencilZFail & 15) << 10) | (static_cast<uint64_t>(S.StencilPass & 15) << 14)
        | (static_cast<uint64_t>(S.StencilMask & 0xff) << 18) | (static_cast<uint64_t>(S.StencilWriteMask & 0xff) << 26);
    auto Found = GDepthStates.find(Key);
    if (Found != GDepthStates.end())
        return Found->second;
    MTLDepthStencilDescriptor* Desc = [MTLDepthStencilDescriptor new];
    Desc.depthCompareFunction = S.DepthTest ? MTLCompareFunctionLessEqual : MTLCompareFunctionAlways;
    Desc.depthWriteEnabled = S.DepthWrite;
    MTLStencilDescriptor* Stencil = [MTLStencilDescriptor new];
    Stencil.stencilCompareFunction = StencilCompare(S.StencilTest);
    Stencil.stencilFailureOperation = StencilOperation(S.StencilFail);
    Stencil.depthFailureOperation = StencilOperation(S.StencilZFail);
    Stencil.depthStencilPassOperation = StencilOperation(S.StencilPass);
    Stencil.readMask = S.StencilMask & 0xff;
    Stencil.writeMask = S.StencilWriteMask & 0xff;
    Desc.frontFaceStencil = Stencil;
    Desc.backFaceStencil = Stencil;
    id<MTLDepthStencilState> State = [GMetalDevice newDepthStencilStateWithDescriptor:Desc];
    GDepthStates[Key] = State;
    return State;
}

id<MTLBuffer> GQueries;
uint64_t GQueryFrame[port::gfx::MaxQueries];
uint64_t GFrameNumber = 1;
std::atomic<uint64_t> GCompletedFrame{0};

void EndEncoder()
{
    if (GEncoder)
    {
        [GEncoder endEncoding];
        GEncoder = nil;
    }
}

void EnsureEncoder()
{
    if (GEncoder || !GTarget)
        return;
    MTLRenderPassDescriptor* Pass = [MTLRenderPassDescriptor renderPassDescriptor];
    Pass.colorAttachments[0].texture = GTarget;
    Pass.colorAttachments[0].loadAction = GClearColor ? MTLLoadActionClear : MTLLoadActionLoad;
    Pass.colorAttachments[0].storeAction = MTLStoreActionStore;
    Pass.colorAttachments[0].clearColor = GClearColorValue;
    Pass.depthAttachment.texture = GCurrentDepth;
    Pass.depthAttachment.loadAction = GClearDepth ? MTLLoadActionClear : MTLLoadActionLoad;
    Pass.depthAttachment.storeAction = MTLStoreActionStore;
    Pass.depthAttachment.clearDepth = GClearDepthValue;
    Pass.stencilAttachment.texture = GCurrentDepth;
    Pass.stencilAttachment.loadAction = GClearStencil ? MTLLoadActionClear : MTLLoadActionLoad;
    Pass.stencilAttachment.storeAction = MTLStoreActionStore;
    Pass.stencilAttachment.clearStencil = GClearStencilValue & 0xff;
    Pass.visibilityResultBuffer = GQueries;
    GClearColor = GClearDepth = GClearStencil = false;
    GEncoder = [GCommands renderCommandEncoderWithDescriptor:Pass];
}

// dev aid: DELTASQUAD_DUMP_DIR writes every 30th frame as a ppm, or every DELTASQUAD_DUMP_EVERY, or on request
void DumpFrame()
{
    static const char* Dir = getenv("DELTASQUAD_DUMP_DIR");
    static int Frame = 0;
    static const int Every = getenv("DELTASQUAD_DUMP_EVERY") ? atoi(getenv("DELTASQUAD_DUMP_EVERY")) : 30;
    int Index = Frame++;
    if (!Dir || !GBackBuffer || (Index % Every && !GMetalDumpRequest))
        return;
    GMetalDumpRequest = false;
    id<MTLTexture> Texture = GBackBuffer;
    NSUInteger Width = Texture.width, Height = Texture.height;
    id<MTLBuffer> Buffer = [GMetalDevice newBufferWithLength:Width * Height * 4 options:MTLResourceStorageModeShared];
    id<MTLBlitCommandEncoder> Blit = [GCommands blitCommandEncoder];
    [Blit copyFromTexture:Texture sourceSlice:0 sourceLevel:0 sourceOrigin:MTLOriginMake(0, 0, 0) sourceSize:MTLSizeMake(Width, Height, 1)
                 toBuffer:Buffer destinationOffset:0 destinationBytesPerRow:Width * 4 destinationBytesPerImage:Width * Height * 4];
    [Blit endEncoding];
    [GCommands addCompletedHandler:^(id<MTLCommandBuffer>) {
        char Path[1024];
        snprintf(Path, sizeof(Path), "%s/frame%05d.ppm", Dir, Index);
        FILE* File = fopen(Path, "wb");
        if (!File)
            return;
        fprintf(File, "P6\n%lu %lu\n255\n", (unsigned long)Width, (unsigned long)Height);
        const unsigned char* Pixels = (const unsigned char*)Buffer.contents;
        for (NSUInteger i = 0; i < Width * Height; i++)
        {
            fputc(Pixels[i * 4 + 2], File);
            fputc(Pixels[i * 4 + 1], File);
            fputc(Pixels[i * 4], File);
        }
        fclose(File);
    }];
}

}

namespace {

// the window's content becomes the largest whole multiple of the image in points that fits most of the screen, or
// smaller than one when even that does not fit. main thread only.
void FitWindow(int Width, int Height)
{
    if (!GWindow || (GWindow.styleMask & NSWindowStyleMaskFullScreen))
        return;
    const NSRect Screen = (GWindow.screen ?: NSScreen.mainScreen).visibleFrame;
    const CGFloat Room = fmin(Screen.size.width * 0.8 / Width, Screen.size.height * 0.8 / Height);
    const CGFloat Scale = Room >= 1.0 ? floor(Room) : Room;
    NSRect Frame = [GWindow frameRectForContentRect:NSMakeRect(0, 0, Width * Scale, Height * Scale)];
    const NSRect Old = GWindow.frame;
    // grow or shrink about the old centre, kept on screen
    Frame.origin.x = fmax(Screen.origin.x, NSMidX(Old) - Frame.size.width * 0.5);
    Frame.origin.y = fmax(Screen.origin.y, NSMidY(Old) - Frame.size.height * 0.5);
    [GWindow setFrame:Frame display:YES];
}

id<MTLTexture> MakeDepthTexture(int Width, int Height)
{
    MTLTextureDescriptor* Depth = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatDepth32Float_Stencil8 width:Width height:Height mipmapped:NO];
    Depth.usage = MTLTextureUsageRenderTarget;
    Depth.storageMode = MTLStorageModePrivate;
    return [GMetalDevice newTextureWithDescriptor:Depth];
}

}

void port::gfx::Resize(int width, int height)
{
    if (width == GTargetWidth && height == GTargetHeight)
        return;
    GTargetWidth = width;
    GTargetHeight = height;
    GDepthTexture = MakeDepthTexture(width, height);
    if (NoPresent())
    {
        MTLTextureDescriptor* Color = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatBGRA8Unorm width:width height:height mipmapped:NO];
        Color.usage = MTLTextureUsageRenderTarget;
        GOffscreen = [GMetalDevice newTextureWithDescriptor:Color];
        return;
    }
    dispatch_sync(dispatch_get_main_queue(), ^{
        GLayer.drawableSize = CGSizeMake(width, height);
        FitWindow(width, height);
    });
}

void port::gfx::SetFullscreen(bool fullscreen)
{
    if (NoPresent())
        return;
    dispatch_async(dispatch_get_main_queue(), ^{
        if (((GWindow.styleMask & NSWindowStyleMaskFullScreen) != 0) != fullscreen)
            [GWindow toggleFullScreen:nil];
    });
}

bool port::gfx::IsFullscreen()
{
    return GWindowFullscreen;
}

void port::gfx::SetVSync(bool vsync)
{
    if (NoPresent())
        return;
    dispatch_async(dispatch_get_main_queue(), ^{
        GLayer.displaySyncEnabled = vsync;
    });
}

void port::gfx::Open(int width, int height)
{
    GTargetWidth = width;
    GTargetHeight = height;
    dispatch_sync(dispatch_get_main_queue(), ^{
        GMetalDevice = MTLCreateSystemDefaultDevice();
        GQueries = [GMetalDevice newBufferWithLength:MaxQueries * sizeof(uint64_t) options:MTLResourceStorageModeShared];
        GQueue = [GMetalDevice newCommandQueue];

        NSError* Error = nil;
        id<MTLLibrary> Library = [GMetalDevice newLibraryWithSource:[NSString stringWithUTF8String:GShaderSource] options:nil error:&Error];
        if (!Library)
            NSLog(@"shaders: %@", Error);
        for (int i = 0; i < static_cast<int>(Blend::Count); i++)
            GPipelines[i] = MakePipeline(Library, static_cast<Blend>(i));

        for (int i = 0; i < 4; i++)
        {
            MTLSamplerDescriptor* Desc = [MTLSamplerDescriptor new];
            Desc.minFilter = Desc.magFilter = MTLSamplerMinMagFilterLinear;
            Desc.mipFilter = MTLSamplerMipFilterLinear;
            Desc.sAddressMode = (i & 1) ? MTLSamplerAddressModeClampToEdge : MTLSamplerAddressModeRepeat;
            Desc.tAddressMode = (i & 2) ? MTLSamplerAddressModeClampToEdge : MTLSamplerAddressModeRepeat;
            GSamplers[i] = [GMetalDevice newSamplerStateWithDescriptor:Desc];
        }

        GDepthTexture = MakeDepthTexture(width, height);

        if (NoPresent())
        {
            MTLTextureDescriptor* Color = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatBGRA8Unorm width:width height:height mipmapped:NO];
            Color.usage = MTLTextureUsageRenderTarget;
            GOffscreen = [GMetalDevice newTextureWithDescriptor:Color];
            return;
        }

        GWindow = [[NSWindow alloc] initWithContentRect:NSMakeRect(0, 0, width, height)
                                              styleMask:NSWindowStyleMaskTitled | NSWindowStyleMaskClosable | NSWindowStyleMaskMiniaturizable
                                                        | NSWindowStyleMaskResizable
                                                backing:NSBackingStoreBuffered
                                                  defer:NO];
        GDelegate = [PortWindowDelegate new];
        GWindow.delegate = GDelegate;
        GWindow.title = @"Delta Squad";
        GWindow.acceptsMouseMovedEvents = YES;
        GWindow.collectionBehavior = NSWindowCollectionBehaviorFullScreenPrimary;
        GWindow.contentMinSize = NSMakeSize(320, 240);
        GWindow.backgroundColor = NSColor.blackColor;

        GLayer = [CAMetalLayer layer];
        GLayer.device = GMetalDevice;
        GLayer.pixelFormat = MTLPixelFormatBGRA8Unorm;
        GLayer.drawableSize = CGSizeMake(width, height);
        GLayer.framebufferOnly = NO;
        // the image keeps its shape in any window, with black bars around it
        GLayer.contentsGravity = kCAGravityResizeAspect;
        GLayer.backgroundColor = CGColorGetConstantColor(kCGColorBlack);

        NSView* View = GWindow.contentView;
        View.wantsLayer = YES;
        View.layer = GLayer;

        FitWindow(width, height);
        [GWindow center];
        [GWindow makeKeyAndOrderFront:nil];
        [NSApp activateIgnoringOtherApps:YES];
    });
    SetViewport(0, 0, width, height);
}

void port::gfx::BeginFrame()
{
    GCommands = [GQueue commandBuffer];
    if (NoPresent())
    {
        GBackBuffer = GOffscreen;
    }
    else
    {
        GDrawable = [GLayer nextDrawable];
        GBackBuffer = GDrawable.texture;
    }
    GTarget = GBackBuffer;
    GCurrentDepth = GDepthTexture;
    GCurrentTarget = nullptr;
}

namespace {

void MakeTargetTextures(FTarget* Target, int Width, int Height)
{
    Target->Width = Width;
    Target->Height = Height;
    MTLTextureDescriptor* Color = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatBGRA8Unorm width:Width height:Height mipmapped:NO];
    Color.usage = MTLTextureUsageRenderTarget | MTLTextureUsageShaderRead;
    Target->Color = [GMetalDevice newTextureWithDescriptor:Color];
    // d3d keeps one depth stencil surface for every target its size, so the frame start stencil clear covers the FrameFX scene
    Target->Depth = Width == GTargetWidth && Height == GTargetHeight && GDepthTexture ? GDepthTexture : MakeDepthTexture(Width, Height);
}

}

void* port::gfx::CreateRenderTarget(int width, int height)
{
    FTarget* Target = new FTarget;
    MakeTargetTextures(Target, width, height);
    return Target;
}

void port::gfx::ResizeRenderTarget(void* target, int width, int height)
{
    FTarget* Target = static_cast<FTarget*>(target);
    if (Target == GCurrentTarget)
    {
        // finish with the old textures; the next SetRenderTarget binds the new ones
        if (GClearColor || GClearDepth || GClearStencil)
            EnsureEncoder();
        EndEncoder();
        GCurrentTarget = nullptr;
        GTarget = GBackBuffer;
        GCurrentDepth = GDepthTexture;
    }
    MakeTargetTextures(Target, width, height);
}

void port::gfx::SetRenderTarget(void* target)
{
    FTarget* Target = static_cast<FTarget*>(target);
    if (Target == GCurrentTarget)
        return;
    // a clear still pending belongs to the target being left
    if (GClearColor || GClearDepth || GClearStencil)
        EnsureEncoder();
    EndEncoder();
    GCurrentTarget = Target;
    GTarget = Target ? Target->Color : GBackBuffer;
    GCurrentDepth = Target ? Target->Depth : GDepthTexture;
    SetViewport(0, 0, Target ? Target->Width : GTargetWidth, Target ? Target->Height : GTargetHeight);
}

void* port::gfx::RenderTargetColor(void* target)
{
    return (__bridge void*)static_cast<FTarget*>(target)->Color;
}

void port::gfx::SetViewport(int x, int y, int width, int height)
{
    GViewportX = x;
    GViewportY = y;
    GViewportW = width;
    GViewportH = height;
}

void port::gfx::Clear(bool color, float r, float g, float b, float a, bool depth, float z, bool stencil, unsigned stencilValue)
{
    // a d3d clear stays inside the viewport. a split screen view covers part of the target, so it clears with a quad.
    const int TargetW = GCurrentTarget ? GCurrentTarget->Width : GTargetWidth;
    const int TargetH = GCurrentTarget ? GCurrentTarget->Height : GTargetHeight;
    if (GViewportX != 0 || GViewportY != 0 || GViewportW != TargetW || GViewportH != TargetH)
    {
        if (!color && !depth && !stencil)
            return;
        DrawState State = {};
        // an oversized quad in clip space, so the half pixel shift still leaves the whole viewport covered
        State.Matrix[0] = State.Matrix[5] = State.Matrix[10] = State.Matrix[15] = 1.f;
        State.Tint[0] = r;
        State.Tint[1] = g;
        State.Tint[2] = b;
        State.Tint[3] = a;
        const float Identity[6] = { 1.f, 0.f, 0.f, 1.f, 0.f, 0.f };
        memcpy(State.UV, Identity, sizeof(Identity));
        memcpy(State.UV2, Identity, sizeof(Identity));
        memcpy(State.MaskUV, Identity, sizeof(Identity));
        State.CombineOp = -1;
        State.CombineScale = 1.f;
        State.BlendMode = color ? Blend::Opaque : Blend::Invisible;
        State.DepthTest = false;
        State.DepthWrite = depth;
        State.AlphaRef = -1.f;
        State.ProjectorFB = -1;
        State.StencilTest = 8;
        State.StencilFail = State.StencilZFail = 1;
        State.StencilPass = stencil ? 3 : 1;
        State.StencilRef = stencilValue & 0xff;
        State.StencilMask = 0xff;
        State.StencilWriteMask = stencil ? 0xff : 0;
        Vertex Quad[4] = {};
        const float Corners[4][2] = { { -2.f, 2.f }, { 2.f, 2.f }, { -2.f, -2.f }, { 2.f, -2.f } };
        for (int i = 0; i < 4; i++)
        {
            Quad[i].X = Corners[i][0];
            Quad[i].Y = Corners[i][1];
            Quad[i].Z = depth ? z : 0.f;
            Quad[i].Color = 0xffffffff;
        }
        Draw(State, Prim::TriangleStrip, Quad, 4, nullptr, 0);
        return;
    }
    if (stencil)
    {
        GClearStencil = true;
        GClearStencilValue = stencilValue;
    }
    EndEncoder();
    if (color)
    {
        GClearColor = true;
        GClearColorValue = MTLClearColorMake(r, g, b, a);
    }
    if (depth)
    {
        GClearDepth = true;
        GClearDepthValue = z;
    }
}

void* port::gfx::CreateTexture(Format format, int width, int height, int mips)
{
    MTLPixelFormat Pixel = MTLPixelFormatBGRA8Unorm;
    if (format == Format::DXT1)
        Pixel = MTLPixelFormatBC1_RGBA;
    else if (format == Format::DXT3)
        Pixel = MTLPixelFormatBC2_RGBA;
    else if (format == Format::DXT5)
        Pixel = MTLPixelFormatBC3_RGBA;
    else if (format == Format::V8U8)
        Pixel = MTLPixelFormatRG8Snorm;
    else if (format == Format::RGBA8Snorm)
        Pixel = MTLPixelFormatRGBA8Snorm;
    MTLTextureDescriptor* Desc = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:Pixel width:width height:height mipmapped:mips > 1];
    Desc.mipmapLevelCount = mips;
    Desc.usage = MTLTextureUsageShaderRead;
    id<MTLTexture> Texture = [GMetalDevice newTextureWithDescriptor:Desc];
    return (__bridge_retained void*)Texture;
}

void port::gfx::UploadTexture(void* texture, int mip, int width, int height, const void* data, int bytesPerRow)
{
    id<MTLTexture> Texture = (__bridge id<MTLTexture>)texture;
    [Texture replaceRegion:MTLRegionMake2D(0, 0, width, height) mipmapLevel:mip withBytes:data bytesPerRow:bytesPerRow];
}

namespace {

struct FHwProgram
{
    id<MTLFunction> Vertex;
    id<MTLFunction> Fragment;
    std::map<int, id<MTLRenderPipelineState>> Pipelines;
};

MTLBlendFactor HwBlendFactor(int Value)
{
    switch (Value)
    {
    case 1: return MTLBlendFactorZero;
    case 3: return MTLBlendFactorSourceColor;
    case 4: return MTLBlendFactorOneMinusSourceColor;
    case 5: return MTLBlendFactorSourceAlpha;
    case 6: return MTLBlendFactorOneMinusSourceAlpha;
    case 7: return MTLBlendFactorDestinationAlpha;
    case 8: return MTLBlendFactorOneMinusDestinationAlpha;
    case 9: return MTLBlendFactorDestinationColor;
    case 10: return MTLBlendFactorOneMinusDestinationColor;
    case 11: return MTLBlendFactorSourceAlphaSaturated;
    default: return MTLBlendFactorOne;
    }
}

id<MTLRenderPipelineState> HwPipeline(FHwProgram* Program, const port::gfx::HwDrawState& S)
{
    const int Key = (S.BlendEnable ? 1 : 0) | (S.SrcBlend << 1) | (S.DestBlend << 9);
    auto Found = Program->Pipelines.find(Key);
    if (Found != Program->Pipelines.end())
        return Found->second;
    MTLRenderPipelineDescriptor* Desc = [MTLRenderPipelineDescriptor new];
    Desc.vertexFunction = Program->Vertex;
    Desc.fragmentFunction = Program->Fragment;
    Desc.depthAttachmentPixelFormat = MTLPixelFormatDepth32Float_Stencil8;
    Desc.stencilAttachmentPixelFormat = MTLPixelFormatDepth32Float_Stencil8;
    MTLRenderPipelineColorAttachmentDescriptor* Color = Desc.colorAttachments[0];
    Color.pixelFormat = MTLPixelFormatBGRA8Unorm;
    Color.blendingEnabled = S.BlendEnable;
    Color.sourceRGBBlendFactor = Color.sourceAlphaBlendFactor = HwBlendFactor(S.SrcBlend);
    Color.destinationRGBBlendFactor = Color.destinationAlphaBlendFactor = HwBlendFactor(S.DestBlend);
    NSError* Error = nil;
    id<MTLRenderPipelineState> State = [GMetalDevice newRenderPipelineStateWithDescriptor:Desc error:&Error];
    if (!State)
        fprintf(stderr, "hardware shader pipeline failed: %s\n", Error.localizedDescription.UTF8String);
    Program->Pipelines[Key] = State;
    return State;
}

}

void* port::gfx::CreateHwProgram(const char* vertexText, const char* pixelText, const char* macros, unsigned cubeStages)
{
    std::string Source;
    if (!TranslateHardwareShader(vertexText, pixelText, macros, cubeStages, Source))
        return nullptr;
    NSError* Error = nil;
    id<MTLLibrary> Library = [GMetalDevice newLibraryWithSource:[NSString stringWithUTF8String:Source.c_str()] options:nil error:&Error];
    if (!Library)
    {
        fprintf(stderr, "hardware shader compile failed: %s\n", Error.localizedDescription.UTF8String);
        return nullptr;
    }
    FHwProgram* Program = new FHwProgram;
    Program->Vertex = [Library newFunctionWithName:@"vsmain"];
    Program->Fragment = [Library newFunctionWithName:@"fsmain"];
    return Program;
}

void port::gfx::DrawHw(const HwDrawState& state, Prim prim, const float* inputs, int vertexCount, int inputsPerVertex, const uint32_t* indices, int indexCount)
{
    if (!GCommands || !GTarget || vertexCount <= 0 || !state.Program)
        return;
    id<MTLRenderPipelineState> Pipeline = HwPipeline(static_cast<FHwProgram*>(state.Program), state);
    if (!Pipeline)
        return;
    EnsureEncoder();

    MTLPrimitiveType Type = MTLPrimitiveTypeTriangle;
    switch (prim)
    {
    case Prim::Points: Type = MTLPrimitiveTypePoint; break;
    case Prim::Lines: Type = MTLPrimitiveTypeLine; break;
    case Prim::LineStrip: Type = MTLPrimitiveTypeLineStrip; break;
    case Prim::TriangleStrip: Type = MTLPrimitiveTypeTriangleStrip; break;
    default: break;
    }

    MTLViewport Viewport = {(double)GViewportX, (double)GViewportY, (double)GViewportW, (double)GViewportH, 0.0, 1.0};
    [GEncoder setViewport:Viewport];
    [GEncoder setRenderPipelineState:Pipeline];
    [GEncoder setDepthStencilState:DepthState(state.Base)];
    [GEncoder setStencilReferenceValue:state.Base.StencilRef & 0xff];
    [GEncoder setCullMode:state.Base.Cull == 0 ? MTLCullModeNone : MTLCullModeBack];
    [GEncoder setFrontFacingWinding:state.Base.Cull == 2 ? MTLWindingClockwise : MTLWindingCounterClockwise];
    // the encoder keeps the last draw's bias, so a hardware shader sets its own
    [GEncoder setDepthBias:state.Base.ZBias ? -2.f * state.Base.ZBias : 0.f slopeScale:state.Base.ZBias ? -1.f : 0.f clamp:0.f];

    id<MTLBuffer> Inputs = [GMetalDevice newBufferWithBytes:inputs length:vertexCount * inputsPerVertex * 16 options:MTLResourceStorageModeShared];
    [GEncoder setVertexBuffer:Inputs offset:0 atIndex:0];
    [GEncoder setVertexBytes:state.VertexConstants length:sizeof(state.VertexConstants) atIndex:1];
    [GEncoder setVertexBytes:&inputsPerVertex length:sizeof(int) atIndex:2];
    const float HalfPixel[2] = {1.f / static_cast<float>(GViewportW), 1.f / static_cast<float>(GViewportH)};
    [GEncoder setVertexBytes:HalfPixel length:sizeof(HalfPixel) atIndex:3];
    [GEncoder setFragmentBytes:state.PixelConstants length:sizeof(state.PixelConstants) atIndex:0];
    const float AlphaRef = state.Base.AlphaRef;
    [GEncoder setFragmentBytes:&AlphaRef length:sizeof(float) atIndex:1];
    [GEncoder setFragmentBytes:state.Linear length:sizeof(state.Linear) atIndex:2];
    [GEncoder setFragmentBytes:state.BumpScale length:sizeof(state.BumpScale) atIndex:3];
    // an empty stage reads (0, 0, 0, 1) as on d3d, not the texture the last draw left bound
    static id<MTLTexture> Empty = nil, EmptyCube = nil;
    if (!Empty)
    {
        const uint32_t Black = 0xff000000;
        MTLTextureDescriptor* Desc = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatBGRA8Unorm width:1 height:1 mipmapped:NO];
        Desc.usage = MTLTextureUsageShaderRead;
        Empty = [GMetalDevice newTextureWithDescriptor:Desc];
        [Empty replaceRegion:MTLRegionMake2D(0, 0, 1, 1) mipmapLevel:0 withBytes:&Black bytesPerRow:4];
        MTLTextureDescriptor* CubeDesc = [MTLTextureDescriptor textureCubeDescriptorWithPixelFormat:MTLPixelFormatBGRA8Unorm size:1 mipmapped:NO];
        CubeDesc.usage = MTLTextureUsageShaderRead;
        EmptyCube = [GMetalDevice newTextureWithDescriptor:CubeDesc];
        for (int Face = 0; Face < 6; Face++)
            [EmptyCube replaceRegion:MTLRegionMake2D(0, 0, 1, 1) mipmapLevel:0 slice:Face withBytes:&Black bytesPerRow:4 bytesPerImage:4];
    }
    for (int i = 0; i < 4; i++)
    {
        id<MTLTexture> Texture = state.Textures[i] ? (__bridge id<MTLTexture>)state.Textures[i] : (state.CubeStages & (1u << i)) ? EmptyCube : Empty;
        [GEncoder setFragmentTexture:Texture atIndex:i];
        [GEncoder setFragmentSamplerState:GSamplers[(state.ClampU[i] ? 1 : 0) | (state.ClampV[i] ? 2 : 0)] atIndex:i];
    }

    if (indices)
    {
        id<MTLBuffer> IndexBuffer = [GMetalDevice newBufferWithBytes:indices length:indexCount * sizeof(uint32_t) options:MTLResourceStorageModeShared];
        [GEncoder drawIndexedPrimitives:Type indexCount:indexCount indexType:MTLIndexTypeUInt32 indexBuffer:IndexBuffer indexBufferOffset:0];
    }
    else
    {
        [GEncoder drawPrimitives:Type vertexStart:0 vertexCount:vertexCount];
    }
}

void* port::gfx::CreateCubeTexture(Format format, int size)
{
    MTLPixelFormat Pixel = MTLPixelFormatBGRA8Unorm;
    if (format == Format::DXT1)
        Pixel = MTLPixelFormatBC1_RGBA;
    else if (format == Format::DXT3)
        Pixel = MTLPixelFormatBC2_RGBA;
    else if (format == Format::DXT5)
        Pixel = MTLPixelFormatBC3_RGBA;
    MTLTextureDescriptor* Desc = [MTLTextureDescriptor textureCubeDescriptorWithPixelFormat:Pixel size:size mipmapped:NO];
    Desc.usage = MTLTextureUsageShaderRead;
    id<MTLTexture> Texture = [GMetalDevice newTextureWithDescriptor:Desc];
    return (__bridge_retained void*)Texture;
}

void port::gfx::UploadCubeFace(void* texture, int face, int size, const void* data, int bytesPerRow)
{
    id<MTLTexture> Texture = (__bridge id<MTLTexture>)texture;
    [Texture replaceRegion:MTLRegionMake2D(0, 0, size, size) mipmapLevel:0 slice:face withBytes:data bytesPerRow:bytesPerRow bytesPerImage:0];
}

void port::gfx::DestroyTexture(void* texture)
{
    id<MTLTexture> Texture = (__bridge_transfer id<MTLTexture>)texture;
    Texture = nil;
}

void port::gfx::Draw(const DrawState& state, Prim prim, const Vertex* vertices, int vertexCount, const uint32_t* indices, int indexCount)
{
    if (!GCommands || !GTarget || vertexCount <= 0)
        return;
    EnsureEncoder();

    MTLPrimitiveType Type = MTLPrimitiveTypeTriangle;
    switch (prim)
    {
    case Prim::Points: Type = MTLPrimitiveTypePoint; break;
    case Prim::Lines: Type = MTLPrimitiveTypeLine; break;
    case Prim::LineStrip: Type = MTLPrimitiveTypeLineStrip; break;
    case Prim::Triangles: Type = MTLPrimitiveTypeTriangle; break;
    case Prim::TriangleStrip: Type = MTLPrimitiveTypeTriangleStrip; break;
    }

    MTLViewport Viewport = {(double)GViewportX, (double)GViewportY, (double)GViewportW, (double)GViewportH, 0.0, 1.0};
    [GEncoder setViewport:Viewport];
    [GEncoder setRenderPipelineState:GPipelines[static_cast<int>(state.BlendMode)]];
    [GEncoder setDepthStencilState:DepthState(state)];
    [GEncoder setStencilReferenceValue:state.StencilRef & 0xff];
    [GEncoder setCullMode:state.Cull == 0 ? MTLCullModeNone : MTLCullModeBack];
    [GEncoder setFrontFacingWinding:state.Cull == 2 ? MTLWindingClockwise : MTLWindingCounterClockwise];
    // pulls decals and projectors toward the camera, as the xbox z bias does
    [GEncoder setDepthBias:state.ZBias ? -2.f * state.ZBias : 0.f slopeScale:state.ZBias ? -1.f : 0.f clamp:0.f];

    VertexUniforms VU;
    memcpy(VU.Matrix, state.Matrix, sizeof(VU.Matrix));
    // xbox pixel centres sit on whole coordinates and metal's on halves: move everything half a pixel right and down
    for (int Col = 0; Col < 4; Col++)
    {
        VU.Matrix[Col * 4 + 0] += VU.Matrix[Col * 4 + 3] / static_cast<float>(GViewportW);
        VU.Matrix[Col * 4 + 1] -= VU.Matrix[Col * 4 + 3] / static_cast<float>(GViewportH);
    }
    memcpy(VU.Tint, state.Tint, sizeof(VU.Tint));
    SplitUV(state.UV, VU.UVU, VU.UVV);
    SplitUV(state.UV2, VU.BU, VU.BV);
    SplitUV(state.MaskUV, VU.MU, VU.MV);
    SplitUV(state.EmissiveUV, VU.EU, VU.EV);
    SplitUV(state.EmissiveMaskUV, VU.EMU, VU.EMV);
    SplitUV(state.CubeMaskUV, VU.CMU, VU.CMV);
    SplitUV(state.DetailUV, VU.DU, VU.DV);
    SplitUV(state.OpacityUV, VU.OU, VU.OV);
    SplitUV(state.BumpUV, VU.BMU, VU.BMV);
    SplitUV(state.SpecMaskUV, VU.SMU, VU.SMV);
    [GEncoder setVertexBytes:&VU length:sizeof(VU) atIndex:1];
    // a combiner whose second input did not resolve falls back to its first
    const int CombineOp = state.Texture2 ? state.CombineOp : -1;
    FragmentUniforms FU = {state.AlphaRef, state.Texture != nullptr, state.Lightmap != nullptr, state.Modulate2X,
        CombineOp, state.AlphaOp, state.InvertMask, state.MaskTexture != nullptr, state.CombineScale,
        state.FogStart, state.FogEnd, state.Fog, {state.FogColor[0], state.FogColor[1], state.FogColor[2], 1.f},
        state.Emissive != nullptr, state.EmissiveMask != nullptr, state.Cube != nullptr, state.CubeMask != nullptr,
        state.ProjectorFB, state.ProjectorBase, state.Gradient != nullptr, state.Texture2 != nullptr, state.EnvTexture != nullptr, state.TerrainWeight, state.Detail != nullptr, state.Opacity != nullptr, state.IgnoreTextureAlpha, state.MaskSource, state.MaskConstant, state.ParticleMode,
        state.DiffuseEnv != nullptr, state.DiffuseEnvCube, state.DiffuseEnvOp, state.Bump != nullptr, state.BumpScale, state.BumpLuma, state.LumaScale, state.LumaOffset,
        state.SpecEnv != nullptr, state.SpecEnvCube, state.SpecOp, state.SpecBumpScale, state.SpecLumaScale, state.SpecLumaOffset, state.SpecMask != nullptr, state.SpecMaskFromBase,
        state.EmissiveColorEnable, state.EmissiveColor[0], state.EmissiveColor[1], state.EmissiveColor[2], state.MaskEmission};
    [GEncoder setFragmentBytes:&FU length:sizeof(FU) atIndex:0];
    if (state.Texture)
    {
        [GEncoder setFragmentTexture:(__bridge id<MTLTexture>)state.Texture atIndex:0];
        [GEncoder setFragmentSamplerState:GSamplers[(state.ClampU ? 1 : 0) | (state.ClampV ? 2 : 0)] atIndex:0];
    }
    if (state.Detail)
    {
        [GEncoder setFragmentTexture:(__bridge id<MTLTexture>)state.Detail atIndex:10];
        [GEncoder setFragmentSamplerState:GSamplers[0] atIndex:10];
    }
    if (state.Opacity)
    {
        [GEncoder setFragmentTexture:(__bridge id<MTLTexture>)state.Opacity atIndex:11];
        [GEncoder setFragmentSamplerState:GSamplers[0] atIndex:11];
    }
    if (state.DiffuseEnv)
    {
        [GEncoder setFragmentTexture:(__bridge id<MTLTexture>)state.DiffuseEnv atIndex:state.DiffuseEnvCube ? 13 : 12];
        [GEncoder setFragmentSamplerState:GSamplers[3] atIndex:state.DiffuseEnvCube ? 13 : 12];
    }
    if (state.Bump)
    {
        [GEncoder setFragmentTexture:(__bridge id<MTLTexture>)state.Bump atIndex:14];
        [GEncoder setFragmentSamplerState:GSamplers[0] atIndex:14];
    }
    if (state.SpecEnv)
    {
        // the specular stage shares the env samplers (clamped) and the bump one (wrapped) for its mask
        [GEncoder setFragmentTexture:(__bridge id<MTLTexture>)state.SpecEnv atIndex:state.SpecEnvCube ? 16 : 15];
        [GEncoder setFragmentSamplerState:GSamplers[3] atIndex:12];
        [GEncoder setFragmentSamplerState:GSamplers[3] atIndex:13];
        [GEncoder setFragmentSamplerState:GSamplers[0] atIndex:14];
    }
    if (state.SpecMask)
        [GEncoder setFragmentTexture:(__bridge id<MTLTexture>)state.SpecMask atIndex:17];
    if (state.Lightmap)
    {
        [GEncoder setFragmentTexture:(__bridge id<MTLTexture>)state.Lightmap atIndex:1];
        [GEncoder setFragmentSamplerState:GSamplers[3] atIndex:1];
    }
    if (state.Texture2)
    {
        [GEncoder setFragmentTexture:(__bridge id<MTLTexture>)state.Texture2 atIndex:2];
        [GEncoder setFragmentSamplerState:GSamplers[0] atIndex:2];
    }
    if (state.MaskTexture)
    {
        [GEncoder setFragmentTexture:(__bridge id<MTLTexture>)state.MaskTexture atIndex:3];
        [GEncoder setFragmentSamplerState:GSamplers[state.TerrainWeight ? 3 : 0] atIndex:3];
    }
    if (state.Emissive)
    {
        [GEncoder setFragmentTexture:(__bridge id<MTLTexture>)state.Emissive atIndex:4];
        [GEncoder setFragmentSamplerState:GSamplers[0] atIndex:4];
    }
    if (state.EmissiveMask)
    {
        [GEncoder setFragmentTexture:(__bridge id<MTLTexture>)state.EmissiveMask atIndex:5];
        [GEncoder setFragmentSamplerState:GSamplers[0] atIndex:5];
    }
    if (state.Cube)
    {
        [GEncoder setFragmentTexture:(__bridge id<MTLTexture>)state.Cube atIndex:6];
        [GEncoder setFragmentSamplerState:GSamplers[3] atIndex:6];
    }
    if (state.CubeMask)
    {
        [GEncoder setFragmentTexture:(__bridge id<MTLTexture>)state.CubeMask atIndex:7];
        [GEncoder setFragmentSamplerState:GSamplers[0] atIndex:7];
    }

    if (state.Gradient)
    {
        [GEncoder setFragmentTexture:(__bridge id<MTLTexture>)state.Gradient atIndex:8];
        [GEncoder setFragmentSamplerState:GSamplers[3] atIndex:8];
    }
    if (state.EnvTexture)
    {
        [GEncoder setFragmentTexture:(__bridge id<MTLTexture>)state.EnvTexture atIndex:9];
        [GEncoder setFragmentSamplerState:GSamplers[0] atIndex:9];
    }

    id<MTLBuffer> VertexBuffer = [GMetalDevice newBufferWithBytes:vertices length:vertexCount * sizeof(Vertex) options:MTLResourceStorageModeShared];
    [GEncoder setVertexBuffer:VertexBuffer offset:0 atIndex:0];
    if (indices)
    {
        id<MTLBuffer> IndexBuffer = [GMetalDevice newBufferWithBytes:indices length:indexCount * sizeof(uint32_t) options:MTLResourceStorageModeShared];
        [GEncoder drawIndexedPrimitives:Type indexCount:indexCount indexType:MTLIndexTypeUInt32 indexBuffer:IndexBuffer indexBufferOffset:0];
    }
    else
    {
        [GEncoder drawPrimitives:Type vertexStart:0 vertexCount:vertexCount];
    }
}

void port::gfx::BeginQuery(int slot)
{
    EnsureEncoder();
    if (!GEncoder)
        return;
    static_cast<uint64_t*>(GQueries.contents)[slot] = 0;
    GQueryFrame[slot] = GFrameNumber;
    [GEncoder setVisibilityResultMode:MTLVisibilityResultModeCounting offset:slot * sizeof(uint64_t)];
}

void port::gfx::EndQuery()
{
    if (GEncoder)
        [GEncoder setVisibilityResultMode:MTLVisibilityResultModeDisabled offset:0];
}

bool port::gfx::QueryResult(int slot, unsigned& samples)
{
    if (!GQueries || !GQueryFrame[slot] || GQueryFrame[slot] > GCompletedFrame.load())
        return false;
    samples = static_cast<unsigned>(static_cast<uint64_t*>(GQueries.contents)[slot]);
    return true;
}

void port::gfx::EndFrame(bool show)
{
    if (!GCommands)
        return;
    // a clear with nothing drawn after it still has to happen
    if (GClearColor || GClearDepth || GClearStencil)
        EnsureEncoder();
    EndEncoder();
    if (show)
        DumpFrame();
    if (GDrawable && show)
        [GCommands presentDrawable:GDrawable];
    const uint64_t Finished = GFrameNumber++;
    [GCommands addCompletedHandler:^(id<MTLCommandBuffer>) { GCompletedFrame.store(Finished); }];
    [GCommands commit];
    if (NoPresent())
        [GCommands waitUntilCompleted];
    GCommands = nil;
    GDrawable = nil;
    GTarget = nil;
    GBackBuffer = nil;
    GCurrentTarget = nullptr;
}
