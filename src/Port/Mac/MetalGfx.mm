#import <Cocoa/Cocoa.h>
#import <Metal/Metal.h>
#import <QuartzCore/CAMetalLayer.h>
#include <cstdio>
#include <cstdlib>
#include <map>
#include "PortGfx.h"

using namespace port::gfx;

@interface PortWindowDelegate : NSObject <NSWindowDelegate>
@end

@implementation PortWindowDelegate
- (BOOL)windowShouldClose:(NSWindow*)sender
{
    exit(0);
    return YES;
}
@end

namespace {

const char* const GShaderSource = R"(
#include <metal_stdlib>
using namespace metal;
struct VIn { float3 pos [[attribute(0)]]; float4 color [[attribute(1)]]; float2 uv [[attribute(2)]]; float2 uv2 [[attribute(3)]]; };
struct VOut { float4 pos [[position]]; float4 color; float2 uv; float2 uv2; };
struct VU { float4x4 m; float4 tint; };
struct FU { float alphaRef; int hasTex; int hasLightmap; int modulate2x; };
vertex VOut vs(VIn i [[stage_in]], constant VU& u [[buffer(1)]])
{
    VOut o;
    o.pos = u.m * float4(i.pos, 1.0);
    o.color = i.color * u.tint;
    o.uv = i.uv;
    o.uv2 = i.uv2;
    return o;
}
fragment float4 fs(VOut i [[stage_in]], constant FU& u [[buffer(0)]], texture2d<float> t [[texture(0)]], sampler s [[sampler(0)]],
    texture2d<float> lm [[texture(1)]], sampler ls [[sampler(1)]])
{
    float4 c = i.color;
    if (u.hasTex)
        c *= t.sample(s, i.uv);
    if (u.hasLightmap)
        c.rgb *= lm.sample(ls, i.uv2).rgb;
    if (u.modulate2x)
        c.rgb *= 2.0;
    if (u.alphaRef >= 0.0 && c.a < u.alphaRef)
        discard_fragment();
    return c;
}
)";

struct VertexUniforms { float Matrix[16]; float Tint[4]; };
struct FragmentUniforms { float AlphaRef; int HasTexture; int HasLightmap; int Modulate2X; };

id<MTLDevice> GMetalDevice;
id<MTLCommandQueue> GQueue;
CAMetalLayer* GLayer;
NSWindow* GWindow;
PortWindowDelegate* GDelegate;

id<MTLRenderPipelineState> GPipelines[6];
std::map<int, id<MTLDepthStencilState>> GDepthStates;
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
bool GClearColor, GClearDepth;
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
    Vertices.layouts[0].stride = sizeof(Vertex);

    MTLRenderPipelineDescriptor* Desc = [MTLRenderPipelineDescriptor new];
    Desc.vertexFunction = [Library newFunctionWithName:@"vs"];
    Desc.fragmentFunction = [Library newFunctionWithName:@"fs"];
    Desc.vertexDescriptor = Vertices;
    Desc.depthAttachmentPixelFormat = MTLPixelFormatDepth32Float;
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
    case Blend::Invisible:
        Color.sourceRGBBlendFactor = Color.sourceAlphaBlendFactor = MTLBlendFactorZero;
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

id<MTLDepthStencilState> DepthState(bool Test, bool Write)
{
    const int Key = (Test ? 1 : 0) | (Write ? 2 : 0);
    auto Found = GDepthStates.find(Key);
    if (Found != GDepthStates.end())
        return Found->second;
    MTLDepthStencilDescriptor* Desc = [MTLDepthStencilDescriptor new];
    Desc.depthCompareFunction = Test ? MTLCompareFunctionLessEqual : MTLCompareFunctionAlways;
    Desc.depthWriteEnabled = Write;
    id<MTLDepthStencilState> State = [GMetalDevice newDepthStencilStateWithDescriptor:Desc];
    GDepthStates[Key] = State;
    return State;
}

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
    GClearColor = GClearDepth = false;
    GEncoder = [GCommands renderCommandEncoderWithDescriptor:Pass];
}

// dev aid: DELTASQUAD_DUMP_DIR writes every 30th frame as a ppm
void DumpFrame()
{
    static const char* Dir = getenv("DELTASQUAD_DUMP_DIR");
    static int Frame = 0;
    int Index = Frame++;
    if (!Dir || !GBackBuffer || Index % 30)
        return;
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

void port::gfx::Open(int width, int height)
{
    GTargetWidth = width;
    GTargetHeight = height;
    dispatch_sync(dispatch_get_main_queue(), ^{
        GMetalDevice = MTLCreateSystemDefaultDevice();
        GQueue = [GMetalDevice newCommandQueue];

        NSError* Error = nil;
        id<MTLLibrary> Library = [GMetalDevice newLibraryWithSource:[NSString stringWithUTF8String:GShaderSource] options:nil error:&Error];
        if (!Library)
            NSLog(@"shaders: %@", Error);
        for (int i = 0; i < 6; i++)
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

        MTLTextureDescriptor* Depth = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatDepth32Float width:width height:height mipmapped:NO];
        Depth.usage = MTLTextureUsageRenderTarget;
        Depth.storageMode = MTLStorageModePrivate;
        GDepthTexture = [GMetalDevice newTextureWithDescriptor:Depth];

        if (NoPresent())
        {
            MTLTextureDescriptor* Color = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatBGRA8Unorm width:width height:height mipmapped:NO];
            Color.usage = MTLTextureUsageRenderTarget;
            GOffscreen = [GMetalDevice newTextureWithDescriptor:Color];
            return;
        }

        NSRect Rect = NSMakeRect(0, 0, width * 2, height * 2);
        GWindow = [[NSWindow alloc] initWithContentRect:Rect
                                              styleMask:NSWindowStyleMaskTitled | NSWindowStyleMaskClosable | NSWindowStyleMaskMiniaturizable
                                                backing:NSBackingStoreBuffered
                                                  defer:NO];
        GDelegate = [PortWindowDelegate new];
        GWindow.delegate = GDelegate;
        GWindow.title = @"Republic Commando";

        GLayer = [CAMetalLayer layer];
        GLayer.device = GMetalDevice;
        GLayer.pixelFormat = MTLPixelFormatBGRA8Unorm;
        GLayer.drawableSize = CGSizeMake(width, height);
        GLayer.framebufferOnly = NO;

        NSView* View = GWindow.contentView;
        View.wantsLayer = YES;
        View.layer = GLayer;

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

void* port::gfx::CreateRenderTarget(int width, int height)
{
    FTarget* Target = new FTarget;
    Target->Width = width;
    Target->Height = height;
    MTLTextureDescriptor* Color = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatBGRA8Unorm width:width height:height mipmapped:NO];
    Color.usage = MTLTextureUsageRenderTarget | MTLTextureUsageShaderRead;
    Target->Color = [GMetalDevice newTextureWithDescriptor:Color];
    MTLTextureDescriptor* Depth = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatDepth32Float width:width height:height mipmapped:NO];
    Depth.usage = MTLTextureUsageRenderTarget;
    Depth.storageMode = MTLStorageModePrivate;
    Target->Depth = [GMetalDevice newTextureWithDescriptor:Depth];
    return Target;
}

void port::gfx::SetRenderTarget(void* target)
{
    FTarget* Target = static_cast<FTarget*>(target);
    if (Target == GCurrentTarget)
        return;
    // a clear still pending belongs to the target being left
    if (GClearColor || GClearDepth)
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

void port::gfx::Clear(bool color, float r, float g, float b, float a, bool depth, float z)
{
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
    [GEncoder setDepthStencilState:DepthState(state.DepthTest, state.DepthWrite)];
    [GEncoder setCullMode:state.Cull == 0 ? MTLCullModeNone : MTLCullModeBack];
    [GEncoder setFrontFacingWinding:state.Cull == 2 ? MTLWindingClockwise : MTLWindingCounterClockwise];

    VertexUniforms VU;
    memcpy(VU.Matrix, state.Matrix, sizeof(VU.Matrix));
    memcpy(VU.Tint, state.Tint, sizeof(VU.Tint));
    [GEncoder setVertexBytes:&VU length:sizeof(VU) atIndex:1];
    FragmentUniforms FU = {state.AlphaRef, state.Texture != nullptr, state.Lightmap != nullptr, state.Modulate2X};
    [GEncoder setFragmentBytes:&FU length:sizeof(FU) atIndex:0];
    if (state.Texture)
    {
        [GEncoder setFragmentTexture:(__bridge id<MTLTexture>)state.Texture atIndex:0];
        [GEncoder setFragmentSamplerState:GSamplers[(state.ClampU ? 1 : 0) | (state.ClampV ? 2 : 0)] atIndex:0];
    }
    if (state.Lightmap)
    {
        [GEncoder setFragmentTexture:(__bridge id<MTLTexture>)state.Lightmap atIndex:1];
        [GEncoder setFragmentSamplerState:GSamplers[3] atIndex:1];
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

void port::gfx::EndFrame()
{
    if (!GCommands)
        return;
    // a clear with nothing drawn after it still has to happen
    if (GClearColor || GClearDepth)
        EnsureEncoder();
    EndEncoder();
    DumpFrame();
    if (GDrawable)
        [GCommands presentDrawable:GDrawable];
    [GCommands commit];
    if (NoPresent())
        [GCommands waitUntilCompleted];
    GCommands = nil;
    GDrawable = nil;
    GTarget = nil;
    GBackBuffer = nil;
    GCurrentTarget = nullptr;
}
