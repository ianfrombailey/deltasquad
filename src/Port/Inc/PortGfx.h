// the graphics backend as the port's render device sees it. every port implements this.
#pragma once

#include <cstddef>
#include <cstdint>

namespace port::gfx {

// Darken is zero and inverse source colour, Screen one and inverse source colour, AlphaAdd source alpha and one
enum class Blend { Opaque, Alpha, Add, Modulate, Modulate2X, Invisible, Premultiplied, Darken, Screen, AlphaAdd, Count };
enum class Prim { Points, Lines, LineStrip, Triangles, TriangleStrip };
enum class Format { BGRA8, DXT1, DXT3, DXT5, V8U8, RGBA8Snorm, BC6H, BC7 }; // V8U8 is two signed bytes, the bump offset format; RGBA8Snorm four; BC6H is unsigned half float rgb and BC7 8 bit rgba, both in 16 byte blocks (windows backends only)


// port: one of the engine's block compressed texture format ids (3 DXT1, 7 DXT3, 8 DXT5, 0x20 BC7, 0x21 BC6H, see UnFont.h) as the
// backend's format and the bytes in one 4x4 block. false for any other id.
inline bool BlockFormat(unsigned char TexFormat, Format& Kind, int& BlockBytes)
{
    switch (TexFormat)
    {
    case 3: Kind = Format::DXT1; BlockBytes = 8; return true;
    case 7: Kind = Format::DXT3; BlockBytes = 16; return true;
    case 8: Kind = Format::DXT5; BlockBytes = 16; return true;
    case 0x20: Kind = Format::BC7; BlockBytes = 16; return true;
    case 0x21: Kind = Format::BC6H; BlockBytes = 16; return true;
    default: return false;
    }
}
// a skinned mesh the graphics card poses (SupportsGpuSkin). Words holds the mesh's points (6 words each: position, packed normal, the bones
// and the weights, four bytes each) and then its output vertices (3 words each: the point, u and v); Key names them, and Generation moves when
// they were made again. Bones are NumBones matrices of 16 floats (the 3x4 pose with its rows padded to four); PrevBones are last frame's, or null.
// the same Serial is the same pose. The output is what the cpu would have made: 8 floats a vertex (position, normal, u, v).
struct SkinJob
{
    const void* Key = nullptr;
    unsigned Generation = 0;
    const uint32_t* Words = nullptr;
    int PointWords = 0, VertWords = 0;
    int NumVerts = 0;
    int NumBones = 0;
    const float* Bones = nullptr;
    const float* PrevBones = nullptr;
    unsigned Serial = 0;
};

// a source of vertices: a buffer the backend keeps, or bytes it copies for one draw
struct Stream
{
    void* Buffer = nullptr; // from CreateBuffer
    const void* Data = nullptr;
    int Bytes = 0;          // the size of Data
    int Stride = 0;
    bool FrameData = false; // Data came from FrameAlloc and is drawn where it is
    // not 0: Data of a stream that is drawn again and again as it is (a skinned mesh's pose). the same Version and Bytes are the
    // same bytes, so a backend may keep what it uploaded for one draw of the frame and use it for the next
    unsigned Version = 0;
    // not null: the vertices are not in Data but are made by the graphics card from this job (a backend that says SupportsGpuSkin). Bytes and Stride
    // are as if they were (32 a vertex). SkinPrev: the stream is the job's last frame positions instead, three floats a vertex.
    const SkinJob* Skin = nullptr;
    bool SkinPrev = false;
};

enum class AttribType : uint8_t { None, Float2, Float3, Color }; // Color is d3d's bgra bytes
// the fixed function vertex program's inputs
// AttribPrevPosition is last frame's position of each vertex of a mesh that moves its own vertices (a skinned one), as Float3 in a stream
// of its own; it is only read by backends that write motion vectors, and only set when the common side has a pose from the frame before
enum Attrib { AttribPosition, AttribNormal, AttribDiffuse, AttribSpecular, AttribUV, AttribUV2, AttribProjector, AttribPrevPosition, AttribCount };
struct AttribSource
{
    AttribType Type = AttribType::None;
    int Stream = 0;
    int Offset = 0;
};

constexpr int MaxStreams = 8;
struct Geometry
{
    Prim Primitive = Prim::Triangles;
    Stream Streams[MaxStreams];
    int NumStreams = 0;
    AttribSource Attribs[AttribCount];
    // indexed when IndexData is set: IndexCount indices from its start. IndexBuffer, when set, is a kept copy that
    // holds the same indices from FirstIndex on. vertex numbers count from BaseVertex.
    const void* IndexData = nullptr;
    void* IndexBuffer = nullptr;
    int IndexSize = 2;
    int FirstIndex = 0, IndexCount = 0, BaseVertex = 0;
    int FirstVertex = 0, VertexCount = 0; // a draw without indices
};

// how an env vector is generated, from the texture coordinate sources 0x0026d61c sets up
struct EnvGen
{
    bool On = false;
    bool Normal = false;    // the camera space normal, otherwise the view ray reflected in it
    bool World = false;     // turned back to world space
    bool Sphere = false;    // then (0.5x + 0.5, 0.5 - 0.5y, 0)
    bool HasMatrix = false;
    float Matrix[9] = {};   // three rows, applied as a row vector before the sphere map
};

struct Light
{
    int Type = 0;           // 0 none, 1 point, 2 directional, 4 spot
    float Position[3] = {};
    float Direction[3] = {};      // a directional light's, as given
    float SpotDirection[3] = {};  // normalised
    float Color[3] = {};          // already scaled by the light's fade
    float A0 = 1.f, A1 = 0.f, A2 = 0.f, Range = 0.f, CosTheta = 1.f, CosPhi = 1.f;
};
constexpr int MaxLights = 16;

// the xbox's fixed function work per vertex, which each backend's vertex program does. every normal driven part is
// off when the vertices carry no normal.
struct VertexWork
{
    float LocalToWorld[16];  // row vectors
    float LocalToCamera[16];
    float CameraToWorld[16];
    float Eye[3];            // the camera in world space
    int ColorSource;         // 0 white, 1 diffuse, 2 specular with full alpha, 3 GlobalColor, 4 specular with its alpha
    float GlobalColor[4];    // rgba
    bool Lit;                // dynamic lighting replaces the colour's rgb
    bool StaticAdd;          // the colour's rgb adds to the ambient first
    float Ambient[3];
    bool Terrain;            // the first coordinates move to the second and come from the position
    float TerrainU[4], TerrainV[4]; // dotted with the local (x, y, z, 1)
    int Projector;           // 0 none, 1 coordinates from AttribProjector with the base at the second, 2 generated
    float ProjS[4], ProjT[4], ProjQ[4], GradS[4], GradT[4]; // dotted with the local (x, y, z, 1)
    bool ProjectorAtten;     // generated projector coordinates fade by the world normal against ProjectorAxis
    float ProjectorAxis[3];
    bool CubeReflect;        // the world view ray reflected, or CubeGen's vector when that is on
    EnvGen CubeGen;
    EnvGen DiffuseGen, SpecGen;
    EnvGen CoordsGen;        // its first two components replace the first coordinates, or with CoordsToRefl go
    bool CoordsToRefl;       // through EnvUV into the reflection
    // a combiner whose inputs read different coordinate sets: 1 the base reads the second set (AttribUV then holds the
    // set the second texture reads), 2 the second texture reads the second set
    int UVSplit;
    float EnvUV[6];
    // last, so a draw's copy can stop after the lights in use (DrawStateBytes)
    int NumLights;
    Light Lights[MaxLights];
};

struct DrawState
{
    float Matrix[16]; // row vectors, local to clip
    // the same transform as it was in the frame before: this object's local to world then, with the camera's world to clip then. the
    // backend's motion vectors (see SetMotionVectors) are the screen movement from this matrix to Matrix, on the vertex's last position
    // (AttribPrevPosition) where the geometry has one. it equals Matrix for a draw that did not move (and for any draw in the first frame).
    float PrevMatrix[16];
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
    VertexWork Work;   // last: see DrawStateBytes
};

// the bytes of a state up to its last light in use; the backends read no further
inline size_t DrawStateBytes(const DrawState& state)
{
    const int Used = state.Work.NumLights < 0 ? 0 : (state.Work.NumLights > MaxLights ? MaxLights : state.Work.NumLights);
    return offsetof(DrawState, Work) + offsetof(VertexWork, Lights) + static_cast<size_t>(Used) * sizeof(Light);
}

// windows: picks the backend every call below goes to, "VULKAN" or "DIRECTX 11". call it once before Open; a later call
// does nothing. the other ports have one backend and no such function.
void SelectBackend(const char* name);
// the name of the backend in use
const char* BackendName();
// makes the window and its drawing surface
void Open(int width, int height);
// changes the size the game draws at. the window shows the image scaled to fit.
void Resize(int width, int height);
void SetFullscreen(bool fullscreen);
bool IsFullscreen();
// waits for the display's refresh before showing each frame
void SetVSync(bool vsync);
// hdr output (windows only). enable asks for it, and it shows once the display has windows hdr on. paperWhiteNits is the
// brightness diffuse white is shown at; peakNits the brightest highlights, 0 for what the display reports.
// with hdr on the game draws into 16 bit float images, so bright lighting and effects keep light above white.
void SetHDR(bool enable, float paperWhiteNits, float peakNits);
bool IsHDRActive();
// anti-aliasing and upscaling (windows only). mode: 0 off, 1 FXAA, 2 SMAA, 3 temporal (TAA). upscaler: 0 the plain bilinear scale
// into the window, 1 FSR 1.0 (the game's image is the render resolution, EASU takes it up to the window and RCAS sharpens it).
// fsrSharpness is RCAS's, in stops: 0 the sharpest, 2 the softest.
void SetPostAntiAliasing(int mode, int upscaler, float fsrSharpness);
// upscaler values above 1 are the temporal upscalers of AMD's FidelityFX (the Vulkan backend, with its DLLs next to the game): 2 to 6 FSR 3.1
// and 7 to 11 FSR 4, each as native AA, quality (1.5x), balanced (1.7x), performance (2x), ultra performance (3x). the world is drawn at the
// smaller size and the picture they make is the game's size. whether one runs on this card; the options only list those that do.
bool UpscalerAvailable(int upscaler);
void SetSupersampling(float scale);
// anisotropic filtering of the scene's textures (windows only): 1 for off, or 2, 4, 8 or 16 (kept to what the card allows). takes effect from the next draw
void SetAnisotropy(int level);
// motion vectors (windows only). the backend keeps a velocity image next to the game's image whenever temporal AA is on, and with this
// set while it is off (for an upscaler that needs them). opaque, depth writing 3D draws into the game's image write it: for each pixel,
// where that surface point was in the last frame minus where it is now, as a fraction of the image (UV, y down; the previous uv is
// uv + velocity), both without the temporal jitter. R16G16 float, the size of the game's image (supersampled with it), cleared to zero
// with the colour at the start of each world. it is valid from the moment the world is drawn (SceneDone) until the next frame's clear.
void SetMotionVectors(bool enable);
// drops what the temporal passes keep from the frame before (anti-aliasing history, the camera the vectors are measured against), for a
// new level or a camera cut. A frame after it has no history, which is what an upscaler's "reset" flag is for. windows only.
void ResetTemporalHistory();
// the size of the window's picture area in pixels, and whether the window keeps the size it has when the game's resolution changes
// (the FSR quality modes set the resolution from the window, so the window must not follow it back)
void GetOutputSize(int* width, int* height);
void SetKeepWindowSize(bool keep);
void SleepPrecise(float seconds);
void SetGamma(float gamma);
// split screen views share one image, so the temporal mode and the early resolve below wait until one view is left
void SetSplitScreen(bool split);
// the camera the world is drawn with, as world to clip row vectors (16 floats), given as the player's view starts to draw. temporal
// AA reprojects its history with it. the backend keeps the first of each frame.
void SetSceneCamera(const float* worldToClip);
// the world is drawn and what follows is the 2D hud: the anti-aliasing runs here, so the hud's text stays sharp. without the call
// it runs when the frame is shown.
void SceneDone();
// how many frames the game may be ahead of the screen, where the backend lets it choose: 1 for the least input lag,
// 2 so the game builds the next frame while the gpu draws the last (more frames a second, one frame more lag)
bool FramesAheadAvailable();
void SetFramesAhead(int frames);
// at a level change: memory the backend keeps for deferred deletion is freed now
void ReleaseFreed();
void BeginFrame();
void SetViewport(int x, int y, int width, int height);
void Clear(bool color, float r, float g, float b, float a, bool depth, float z, bool stencil, unsigned stencilValue);
void* CreateTexture(Format format, int width, int height, int mips);
void UploadTexture(void* texture, int mip, int width, int height, const void* data, int bytesPerRow);
void DestroyTexture(void* texture);
// a buffer of vertices or indices kept for many draws
void* CreateBuffer(const void* data, int bytes);
void DestroyBuffer(void* buffer);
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
    // motion vectors: the vertex constants again as the frame before had them (every matrix constant from last frame's transforms, the
    // rest the same), and for a mesh that moves its own vertices the previous position of each input row, which stands in for input
    // register PrevPositionRegister (xyz from PrevPositions, four floats a row, the same rows as the inputs) when the program runs on
    // last frame's constants. HasPrev is false when none of that was worked out.
    bool HasPrev;
    float PrevVertexConstants[96 * 4];
    const float* PrevPositions;
    int PrevPositionRegister;
    // not 0: the inputs (and previous positions) are the same bytes as the last draw with this number; a backend may reuse its copy
    unsigned InputsStamp = 0;
    // DrawHwStreams only: the previous positions of PrevCount3 vertices as three floats each (instead of PrevPositions' four), and a number
    // that says they are the same bytes as an earlier draw's when it is not 0. PrevPositionRegister names the register they stand in for.
    const float* PrevPositions3 = nullptr;
    int PrevCount3 = 0;
    unsigned PrevSerial3 = 0;
    // DrawHwStreams only: the previous positions are the ones of this job (made by the card, three floats a vertex), when it is not null
    const SkinJob* PrevSkin = nullptr;
    // DrawHwStreams only: the draw's indices (32 bit, counting from the mesh's first vertex) are in this kept index buffer, KeptIndexFirst of
    // them in, and are not copied. the indices pointer still holds the same values.
    void* KeptIndices32 = nullptr;
    int KeptIndexFirst = 0;
};

// macros holds the {NAME} blocks the vertex text pulls in; bit n of cubeStages marks stage n as a cubemap; bit n of
// colorInputs marks input register n as a vertex colour. null means a program uses something the backend does not
// handle.
void* CreateHwProgram(const char* vertexText, const char* pixelText, const char* macros, unsigned cubeStages, unsigned colorInputs);
// keptInputs (a CreateBuffer of the same inputs) and keptIndices16 (a CreateBuffer of the indices as 16 bit) let a
// backend skip copying them; inputs and indices stay valid for a backend that ignores them
void DrawHw(const HwDrawState& state, Prim prim, const float* inputs, int vertexCount, int inputsPerVertex, const uint32_t* indices, int indexCount,
    void* keptInputs = nullptr, void* keptIndices16 = nullptr);
// the input registers a vertex row should hold for this program; rows built this wide need no padding. 0 when any
// width will do.
int HwProgramInputCount(void* program);

// one input register of a hardware shader draw read straight from a stream: Components floats at Offset of each
// vertex, the rest filled as gl does (0, 0, 1). Components 0 makes the register Constant.
struct HwInput
{
    int Stream = 0;
    int Offset = 0;
    int Components = 0;
    bool Bytes = false; // four normalized bytes in d3d's order (b, g, r, a) instead of floats
    float Constant[4] = {0.f, 0.f, 0.f, 0.f};
};
// a backend that can draw a hardware shader from the streams themselves, skipping the built input rows
bool SupportsHwStreams();
// a backend that can pose skinned meshes itself from a SkinJob in a Stream (see Stream::Skin); the common side then sends them without
// their vertices
bool SupportsGpuSkin();
// vertices firstVertex to firstVertex + vertexCount of the streams; indices count from firstVertex
void DrawHwStreams(const HwDrawState& state, Prim prim, const Stream* streams, int numStreams, const HwInput* inputs, int numInputs,
    int firstVertex, int vertexCount, const uint32_t* indices, int indexCount, void* keptIndices16);

void* CreateCubeTexture(Format format, int size);
void UploadCubeFace(void* texture, int face, int size, const void* data, int bytesPerRow);
// a render target owns a colour texture and a depth buffer. null names the window.
void* CreateRenderTarget(int width, int height);
// new contents at a new size, under the same handle
void ResizeRenderTarget(void* target, int width, int height);
void DestroyRenderTarget(void* target);
void SetRenderTarget(void* target);
void* RenderTargetColor(void* target);
void Draw(const DrawState& state, const Geometry& geometry);
// counts the samples drawn between begin and end. slots run below MaxQueries; a result is readable once its frame is done.
constexpr int MaxQueries = 0x1000;
void BeginQuery(int slot);
void EndQuery();
bool QueryResult(int slot, unsigned& samples);
// shows the frame, or with show false finishes its work and keeps the last image up
void EndFrame(bool show = true);

// memory that stays valid until this frame's calls are drawn, for vertices the backend then draws without copying.
// null from a backend that has none.
void* FrameAlloc(int bytes);
// work the backend may run on another core; all of it is done before anything recorded after it is drawn. a backend
// without workers runs it at once.
void RunJob(void (*fn)(void*), void* arg);
// waits for every job run so far, before the cpu reads what they write
void WaitJobs();

}
