// the graphics backend as the port's render device sees it. every port implements this.
#pragma once

#include <cstdint>

namespace port::gfx {

// Darken is zero and inverse source colour, Screen one and inverse source colour, AlphaAdd source alpha and one
enum class Blend { Opaque, Alpha, Add, Modulate, Modulate2X, Invisible, Premultiplied, Darken, Screen, AlphaAdd, Count };
enum class Prim { Points, Lines, LineStrip, Triangles, TriangleStrip };
enum class Format { BGRA8, DXT1, DXT3, DXT5, V8U8, RGBA8Snorm }; // V8U8 is two signed bytes, the bump offset format; RGBA8Snorm four

struct Vertex
{
    float X, Y, Z;
    uint32_t Color; // BGRA
    float U, V;
    float U2, V2;
    float RX, RY, RZ; // world space reflection, read only when a cubemap is bound
    float PS, PT, PQ; // projector coordinates, divided by PQ per pixel
    float GS, GT;     // projector gradient coordinates
    float Atten;      // projector directional attenuation
    float EX, EY, EZ; // diffuse env map coordinates: a direction for a cube, else the first two
    float SX, SY, SZ; // specular env map coordinates, the same way
};

struct DrawState
{
    float Matrix[16]; // row vectors, local to clip
    float Tint[4];
    float UV[6];      // three rows of two: [u v 1] times these gives the first coordinates
    void* Texture;    // null for vertex colour alone
    void* Lightmap;   // sampled with the second coordinates
    void* Texture2;   // combined with Texture when CombineOp is not negative
    void* MaskTexture;
    float UV2[6];
    float MaskUV[6];
    int CombineOp;    // negative for Texture alone, otherwise the combiner's colour operation
    int AlphaOp;
    bool InvertMask;
    float CombineScale;
    void* Emissive;   // replaces the lit colour by the mask's alpha, or wholly with no mask
    void* EmissiveMask;
    float EmissiveUV[6];
    float EmissiveMaskUV[6];
    void* Cube;       // added by reflection, scaled by the mask's alpha
    void* CubeMask;
    float CubeMaskUV[6];
    void* EnvTexture; // a 2d specular added like Cube, at generated coordinates carried in the reflection
    // compare and op values use the engine's numbering, which is D3D's
    int StencilTest, StencilFail, StencilZFail, StencilPass;
    unsigned StencilRef, StencilMask, StencilWriteMask;
    bool Fog;
    float FogStart, FogEnd;
    float FogColor[3];
    bool Modulate2X;
    bool ClampU, ClampV;
    Blend BlendMode;
    bool DepthTest, DepthWrite;
    int Cull;         // 0 none, 1 clockwise, 2 counter clockwise
    float AlphaRef;   // negative for no alpha test
    int ZBias;
    int ProjectorFB;  // negative when this is not a projector, otherwise the engine's projector blending
    int ProjectorBase; // the engine's blending of the projected texture over Texture2
    void* Gradient;
    int ParticleMode;  // 1 fades the texture into the vertex colour by vertex alpha, 2 crossfades Texture at both coordinates by it
    int MaskSource;    // 0 MaskTexture, 1 vertex alpha, 2 MaskConstant, 3 the first input's alpha
    float MaskConstant;
    void* Detail;      // multiplied in 2X after the lighting
    float DetailUV[6];
    void* Opacity;     // its alpha replaces the base texture's
    float OpacityUV[6];
    bool IgnoreTextureAlpha; // alpha comes from the vertex colour and tint alone
    int TerrainWeight; // 1 scales the colour, 2 the alpha, by MaskTexture's alpha at the second coordinates
    // a shader's diffuse env map: the lit colour times it 2X, or plus it, after the lighting
    void* DiffuseEnv;
    bool DiffuseEnvCube;
    int DiffuseEnvOp;  // 0 modulate 2x, 1 add
    void* Bump;        // signed (du, dv) and luminance, moving the env map's coordinates
    float BumpUV[6];
    float BumpScale;   // the diagonal of the bump matrix
    bool BumpLuma;     // the env map is scaled by saturate(luminance * LumaScale + LumaOffset)
    float LumaScale, LumaOffset;
    // a shader's specular env map, added after the diffuse one and moved by the same bump map
    void* SpecEnv;
    bool SpecEnvCube;
    int SpecOp;        // 0 adds it times the vertex lighting, 1 adds it, 2 adds it times the mask's alpha
    float SpecBumpScale;
    float SpecLumaScale, SpecLumaOffset;
    void* SpecMask;    // the mask's alpha, or the base texture's when SpecMaskFromBase
    float SpecMaskUV[6];
    bool SpecMaskFromBase;
    bool MaskEmission;  // lit: the combiner mask's alpha keeps that much of the texture unlit
    bool EmissiveColorEnable; // a constant self illumination with no mask replaces the colour, unlit
    float EmissiveColor[3];
};

// makes the window and its drawing surface
void Open(int width, int height);
// changes the size the game draws at. the window shows the image scaled to fit.
void Resize(int width, int height);
void SetFullscreen(bool fullscreen);
bool IsFullscreen();
// waits for the display's refresh before showing each frame
void SetVSync(bool vsync);
void BeginFrame();
void SetViewport(int x, int y, int width, int height);
void Clear(bool color, float r, float g, float b, float a, bool depth, float z, bool stencil, unsigned stencilValue);
void* CreateTexture(Format format, int width, int height, int mips);
void UploadTexture(void* texture, int mip, int width, int height, const void* data, int bytesPerRow);
void DestroyTexture(void* texture);
// a program built from a material's own vs.1.x and ps.1.x text, which each backend translates to its own language
struct HwDrawState
{
    DrawState Base;   // depth, stencil and cull
    void* Program;
    float VertexConstants[96 * 4];
    float PixelConstants[8 * 4];
    void* Textures[4];
    bool ClampU[4], ClampV[4];
    int Linear[4];    // set for render targets, whose coordinates are in texels
    float BumpScale[4]; // the diagonal of a texbem stage's bump matrix, in that stage's coordinates
    unsigned CubeStages; // the stages the program samples as cubes
    bool BlendEnable;
    int SrcBlend, DestBlend; // the engine's numbering, which is D3D's
};

// macros holds the {NAME} blocks the vertex text pulls in; bit n of cubeStages marks stage n as a cubemap. null means
// a program uses something the backend does not handle.
void* CreateHwProgram(const char* vertexText, const char* pixelText, const char* macros, unsigned cubeStages);
void DrawHw(const HwDrawState& state, Prim prim, const float* inputs, int vertexCount, int inputsPerVertex, const uint32_t* indices, int indexCount);

void* CreateCubeTexture(Format format, int size);
void UploadCubeFace(void* texture, int face, int size, const void* data, int bytesPerRow);
// a render target owns a colour texture and a depth buffer. null names the window.
void* CreateRenderTarget(int width, int height);
// new contents at a new size, under the same handle
void ResizeRenderTarget(void* target, int width, int height);
void SetRenderTarget(void* target);
void* RenderTargetColor(void* target);
// indices may be null
void Draw(const DrawState& state, Prim prim, const Vertex* vertices, int vertexCount, const uint32_t* indices, int indexCount);
// counts the samples drawn between begin and end. slots run below MaxQueries; a result is readable once its frame is done.
constexpr int MaxQueries = 0x1000;
void BeginQuery(int slot);
void EndQuery();
bool QueryResult(int slot, unsigned& samples);
// shows the frame, or with show false finishes its work and keeps the last image up
void EndFrame(bool show = true);

}
