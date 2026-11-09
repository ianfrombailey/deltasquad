// the graphics backend as the port's render device sees it. every port implements this.
#pragma once

#include <cstdint>

namespace port::gfx {

enum class Blend { Opaque, Alpha, Add, Modulate, Modulate2X, Invisible };
enum class Prim { Points, Lines, LineStrip, Triangles, TriangleStrip };
enum class Format { BGRA8, DXT1, DXT3, DXT5 };

struct Vertex
{
    float X, Y, Z;
    uint32_t Color; // BGRA
    float U, V;
    float U2, V2;
};

struct DrawState
{
    float Matrix[16]; // row vectors, local to clip
    float Tint[4];
    void* Texture;    // null for vertex colour alone
    void* Lightmap;   // sampled with the second coordinates
    bool Modulate2X;
    bool ClampU, ClampV;
    Blend BlendMode;
    bool DepthTest, DepthWrite;
    int Cull;         // 0 none, 1 clockwise, 2 counter clockwise
    float AlphaRef;   // negative for no alpha test
};

// makes the window and its drawing surface
void Open(int width, int height);
void BeginFrame();
void SetViewport(int x, int y, int width, int height);
void Clear(bool color, float r, float g, float b, float a, bool depth, float z);
void* CreateTexture(Format format, int width, int height, int mips);
void UploadTexture(void* texture, int mip, int width, int height, const void* data, int bytesPerRow);
void DestroyTexture(void* texture);
// a render target owns a colour texture and a depth buffer. null names the window.
void* CreateRenderTarget(int width, int height);
void SetRenderTarget(void* target);
void* RenderTargetColor(void* target);
// indices may be null
void Draw(const DrawState& state, Prim prim, const Vertex* vertices, int vertexCount, const uint32_t* indices, int indexCount);
// shows the frame
void EndFrame();

}
