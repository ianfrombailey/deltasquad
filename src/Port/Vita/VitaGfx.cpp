// the vita graphics backend, on vitaGL. a draw's state picks one of many small shader programs, each built the first
// time it is needed with only the features that draw uses, since the gpu pays for every branch and sampler.
#include <cstdint>
#include <cstring>
#include <string>
#include <unordered_map>
#include <vector>
#include <vitaGL.h>
#include <psp2/kernel/clib.h>
#include <psp2/kernel/cpu.h>
#include "PortGfx.h"
#include "HardwareShaderGlsl.h"

using namespace port::gfx;

namespace {

constexpr int ScreenWidth = 960;
constexpr int ScreenHeight = 544;

// the varyings a program passes, each only when its fragment program reads it
const char* const GVaryings = R"(
varying vec4 v_color;
#ifdef V_UV
varying vec2 v_uv;
#endif
#ifdef V_UV2
varying vec2 v_uv2;
#endif
#ifdef V_UVB
varying vec2 v_uvB;
#endif
#ifdef V_UVM
varying vec2 v_uvM;
#endif
#ifdef V_UVE
varying vec2 v_uvE;
#endif
#ifdef V_UVEM
varying vec2 v_uvEM;
#endif
#ifdef V_UVCM
varying vec2 v_uvCM;
#endif
#ifdef V_REFL
varying vec3 v_refl;
#endif
#ifdef V_VIEWW
varying float v_viewW;
#endif
#ifdef V_PROJ
varying vec3 v_proj;
varying float v_atten;
#endif
#ifdef V_GRAD
varying vec2 v_grad;
#endif
#ifdef V_UVD
varying vec2 v_uvD;
#endif
#ifdef V_UVO
varying vec2 v_uvO;
#endif
#ifdef V_ENV
varying vec3 v_env;
#endif
#ifdef V_UVBUMP
varying vec2 v_uvBump;
#endif
#ifdef V_SENV
varying vec3 v_senv;
#endif
#ifdef V_UVSM
varying vec2 v_uvSM;
#endif
)";

const char* const GVertexSource = R"(
#ifdef A_POS
attribute vec3 a_pos;
#endif
#ifdef A_NORMAL
attribute vec3 a_normal;
#endif
#ifdef A_DIFFUSE
attribute vec4 a_diffuse;
#endif
#ifdef A_SPECULAR
attribute vec4 a_specular;
#endif
#ifdef A_UV
attribute vec2 a_uv;
#endif
#ifdef A_UV2
attribute vec2 a_uv2;
#endif
#ifdef A_PROJ
attribute vec3 a_proj;
#endif
uniform mat4 u_m; uniform vec4 u_tint; uniform vec4 u_rows[20]; uniform vec4 u_flip;
// vitaGL looks every declared matrix up after compiling and fails on one the compiler stripped, so each is declared
// only where it is read
#ifdef WORLD
uniform mat4 u_l2w;
#endif
#ifdef CAMERA
uniform mat4 u_l2c; uniform mat4 u_c2w;
#endif
uniform vec4 u_eye; uniform vec4 u_gcolor; uniform vec4 u_amb;
#if N_LIGHTS > 0
uniform vec4 u_lights[N_LIGHTS * 5];
#endif
uniform vec4 u_terrain[2]; uniform vec4 u_proj[6]; uniform vec4 u_gen[16]; uniform vec4 u_envuv[2];
vec2 rows(vec3 t, int i) { return vec2(dot(t, u_rows[i].xyz), dot(t, u_rows[i + 1].xyz)); }
vec3 safeNormal(vec3 v) { float l = dot(v, v); return l < 1e-8 ? vec3(0.0) : v * inversesqrt(l); }
#ifdef CAMERA
// a generated env vector: flags (normal, world, sphere), then the matrix's columns
vec3 gen(vec4 f, vec4 c0, vec4 c1, vec4 c2, vec3 n, vec3 r)
{
    vec3 v = mix(r, n, f.x);
    v = mix(v, (u_c2w * vec4(v, 0.0)).xyz, f.y);
    v = vec3(dot(v, c0.xyz), dot(v, c1.xyz), dot(v, c2.xyz));
    return mix(v, vec3(0.5 * v.x + 0.5, 0.5 - 0.5 * v.y, 0.0), f.z);
}
#endif
void main()
{
#ifdef A_POS
    vec4 local = vec4(a_pos, 1.0);
#else
    vec4 local = vec4(0.0, 0.0, 0.0, 1.0);
#endif
#ifdef A_NORMAL
    vec4 normal = vec4(a_normal, 0.0);
#else
    vec4 normal = vec4(0.0, 0.0, 1.0, 0.0);
#endif
    vec4 p = u_m * local;
    // d3d depth runs from 0 to w, gl's from -w to w. a render target is drawn upside down so its rows read top first.
    gl_Position = vec4(p.x, p.y * u_flip.x, 2.0 * p.z - p.w, p.w);

#if COLOR_SOURCE == 1
    vec4 c = a_diffuse.bgra;
#elif COLOR_SOURCE == 2
    vec4 c = vec4(a_specular.bgr, 1.0);
#elif COLOR_SOURCE == 3
    vec4 c = u_gcolor;
#else
    vec4 c = vec4(1.0);
#endif
#ifdef LIT
    vec3 wpos = (u_l2w * local).xyz;
    vec3 wn = safeNormal((u_l2w * normal).xyz);
    vec3 sum = u_amb.rgb;
#ifdef STATIC_ADD
    sum += c.rgb;
#endif
#if N_LIGHTS > 0
    for (int i = 0; i < N_LIGHTS; i++)
    {
        vec4 lp = u_lights[i * 5];
        vec4 ld = u_lights[i * 5 + 1];
        vec4 ls = u_lights[i * 5 + 2];
        vec4 lc = u_lights[i * 5 + 3];
        vec4 la = u_lights[i * 5 + 4];
        float a = 0.0;
        if (lp.w == 2.0)
            a = max(0.0, -dot(ld.xyz, wn)) * 1.75;
        else if (lp.w != 0.0)
        {
            vec3 l = lp.xyz - wpos;
            float d = length(l);
            if (d < ld.w && d > 0.0)
                a = max(0.0, dot(l, wn) / d) / (la.x + la.y * d + la.z * d * d);
            // the d3d spot factor, with falloff 1
            if (lp.w == 4.0 && a > 0.0)
            {
                float rho = -dot(l, ls.xyz) / d;
                a *= rho <= lc.w ? 0.0 : (rho < ls.w ? (rho - lc.w) / (ls.w - lc.w) : 1.0);
            }
        }
        sum += lc.rgb * a;
    }
#endif
    c.rgb = min(sum, vec3(1.0));
#endif
    v_color = c * u_tint;

#ifdef A_UV
    vec2 uv = a_uv;
#else
    vec2 uv = vec2(0.0);
#endif
#ifdef A_UV2
    vec2 uv2 = a_uv2;
#else
    vec2 uv2 = vec2(0.0);
#endif
#ifdef TERRAIN
    uv2 = uv;
    uv = vec2(dot(local, u_terrain[0]), dot(local, u_terrain[1]));
#endif
    vec3 proj = vec3(0.0);
    vec2 grad = vec2(0.0);
    float atten = 1.0;
#if PROJ_MODE == 1
    proj = a_proj;
    uv = uv2;
#elif PROJ_MODE == 2
    proj = vec3(dot(local, u_proj[0]), dot(local, u_proj[1]), dot(local, u_proj[2]));
    grad = vec2(dot(local, u_proj[3]), dot(local, u_proj[4]));
#ifdef PROJ_ATTEN
    atten = max(0.0, -dot(safeNormal((u_l2w * normal).xyz), u_proj[5].xyz));
#endif
#endif
#ifdef CAMERA
    vec3 cpos = (u_l2c * local).xyz;
    vec3 cn = safeNormal((u_l2c * normal).xyz);
    vec3 inc = safeNormal(cpos);
    vec3 crefl = inc - cn * (2.0 * dot(inc, cn));
#else
    vec3 cn = vec3(0.0);
    vec3 crefl = vec3(0.0);
#endif
    vec3 refl = vec3(0.0);
#ifdef CUBE_REFLECT
#ifdef CUBE_GEN
    refl = gen(u_gen[0], u_gen[1], u_gen[2], u_gen[3], cn, crefl);
#else
    vec3 tv = safeNormal((u_l2w * local).xyz - u_eye.xyz);
    vec3 wn2 = safeNormal((u_l2w * normal).xyz);
    refl = tv - wn2 * (2.0 * dot(tv, wn2));
#endif
#endif
#ifdef DIFFUSE_GEN
    vec3 env = gen(u_gen[4], u_gen[5], u_gen[6], u_gen[7], cn, crefl);
#else
    vec3 env = vec3(0.5, 0.5, 0.0);
#endif
#ifdef SPEC_GEN
    vec3 senv = gen(u_gen[8], u_gen[9], u_gen[10], u_gen[11], cn, crefl);
#else
    vec3 senv = vec3(0.5, 0.5, 0.0);
#endif
#ifdef COORDS_GEN
    vec2 st = gen(u_gen[12], u_gen[13], u_gen[14], u_gen[15], cn, crefl).xy;
#ifdef COORDS_TO_REFL
    refl = vec3(u_envuv[0].x * st.x + u_envuv[0].z * st.y + u_envuv[1].x, u_envuv[0].y * st.x + u_envuv[0].w * st.y + u_envuv[1].y, 0.0);
#else
    uv = st;
#endif
#endif

    vec3 t = vec3(uv, 1.0);
#ifdef V_UV
    v_uv = rows(t, 0);
#endif
#ifdef V_UVB
    v_uvB = rows(t, 2);
#endif
#ifdef V_UVM
    v_uvM = rows(t, 4);
#endif
#ifdef V_UVE
    v_uvE = rows(t, 6);
#endif
#ifdef V_UVEM
    v_uvEM = rows(t, 8);
#endif
#ifdef V_UVCM
    v_uvCM = rows(t, 10);
#endif
#ifdef V_UVD
    v_uvD = rows(t, 12);
#endif
#ifdef V_UVO
    v_uvO = rows(t, 14);
#endif
#ifdef V_UVBUMP
    v_uvBump = rows(t, 16);
#endif
#ifdef V_UVSM
    v_uvSM = rows(t, 18);
#endif
#ifdef V_UV2
    v_uv2 = uv2;
#endif
#ifdef V_REFL
    v_refl = refl;
#endif
#ifdef V_ENV
    v_env = env;
#endif
#ifdef V_SENV
    v_senv = senv;
#endif
#ifdef V_VIEWW
    v_viewW = p.w;
#endif
#ifdef V_PROJ
    // modifiers apply before the per pixel divide, so they scale the homogeneous coordinate
    v_proj = vec3(dot(proj, u_rows[0].xyz), dot(proj, u_rows[1].xyz), proj.z);
    v_atten = atten;
#endif
#ifdef V_GRAD
    v_grad = grad;
#endif
}
)";

const char* const GFragmentSource = R"(
uniform sampler2D t0; uniform sampler2D t1; uniform sampler2D t2; uniform sampler2D t3; uniform sampler2D t4;
uniform sampler2D t5; uniform samplerCube t6; uniform sampler2D t7; uniform sampler2D t8; uniform sampler2D t9;
uniform sampler2D t10; uniform sampler2D t11; uniform sampler2D t12; uniform samplerCube t12c; uniform sampler2D t13;
uniform sampler2D t14; uniform samplerCube t14c; uniform sampler2D t15;
// alphaRef combineScale fogStart fogEnd | fogColor maskConstant | bumpScale lumaScale lumaOffset sBumpScale |
// sLumaScale sLumaOffset | emissiveColor
uniform vec4 u_fp[5];
vec3 fogged(vec3 c)
{
#ifdef FOG
    return mix(u_fp[1].rgb, c, clamp((u_fp[0].w - v_viewW) / max(u_fp[0].w - u_fp[0].z, 0.001), 0.0, 1.0));
#else
    return c;
#endif
}
vec4 bump()
{
#ifdef BUMP
    vec4 b = texture2D(t13, v_uvBump);
    // signed bump maps are kept biased by half
    return vec4(b.rg * 2.0 - 1.0, b.b, b.a);
#else
    return vec4(0.0, 0.0, 0.0, 1.0);
#endif
}
void main()
{
#ifdef PROJECTOR
    vec4 p = texture2D(t0, v_proj.xy / v_proj.z);
    vec3 rgb = p.rgb;
    float alpha = p.a;
#ifdef BASE
    vec4 b = texture2D(t2, v_uvB);
#if PROJ_BASE == 1
    rgb = p.rgb * b.rgb * 2.0;
#elif PROJ_BASE == 2
    rgb = mix(b.rgb, p.rgb, p.a);
#elif PROJ_BASE == 4
    rgb = p.rgb * b.rgb * 4.0;
#endif
#endif
    vec3 fade = vec3(v_atten) * v_color.rgb;
    float fadeAlpha = v_atten * v_color.a;
    float stages = 1.0;
#ifdef GRADIENT
    vec4 g = texture2D(t8, v_grad);
    fade *= g.rgb;
    fadeAlpha *= g.a;
    stages = 2.0;
#endif
#if PROJ_FB == 2
    alpha *= fadeAlpha;
#elif PROJ_FB == 3
    rgb *= fade;
#elif PROJ_FB == 4
    rgb *= fade * stages * 2.0;
    alpha *= fadeAlpha;
#else
    rgb = mix(vec3(0.5), rgb, fade);
#endif
    vec4 o = vec4(fogged(rgb), alpha);
#ifdef ALPHA_TEST
    if (o.a < u_fp[0].x)
        discard;
#endif
    gl_FragColor = o;
#else
    vec4 c = v_color;
    float baseAlpha = 1.0;
    float emission = 0.0;
    vec3 unlit = vec3(0.0);
#ifdef TEX
    vec4 a = texture2D(t0, v_uv);
    baseAlpha = a.a;
#ifdef COMBINE
    vec4 b = texture2D(t2, v_uvB);
#if MASK_SOURCE == 2
    vec4 m = vec4(u_fp[1].w);
#elif MASK_SOURCE == 3
    vec4 m = a;
#elif MASK_SOURCE == 0
#ifdef MASK
    vec4 m = texture2D(t3, v_uvM);
#else
    vec4 m = vec4(1.0);
#endif
#ifdef INVERT_MASK
    m = 1.0 - m;
#endif
#else
    vec4 m = v_color;
#endif
    vec3 rgb = a.rgb;
#if COMBINE_OP == 1
    rgb = b.rgb;
#elif COMBINE_OP == 2
    rgb = a.rgb * b.rgb;
#elif COMBINE_OP == 3
    rgb = a.rgb + b.rgb;
#elif COMBINE_OP == 4
    rgb = a.rgb - b.rgb;
#elif COMBINE_OP == 5
    rgb = mix(a.rgb, b.rgb, m.a);
#elif COMBINE_OP == 6
    rgb = a.rgb + b.rgb * m.a;
#elif COMBINE_OP == 7
    rgb = m.rgb;
#endif
    float alpha = m.a;
#if ALPHA_OP == 1
    alpha = a.a * b.a;
#elif ALPHA_OP == 2
    alpha = a.a + b.a;
#elif ALPHA_OP == 3
    alpha = a.a;
#elif ALPHA_OP == 4
    alpha = b.a;
#elif ALPHA_OP == 5
    alpha = mix(a.a, b.a, m.a);
#endif
    a = vec4(rgb * u_fp[0].y, alpha);
    emission = m.a;
    unlit = a.rgb;
#endif
#if PARTICLE_MODE == 2
    a = mix(a, texture2D(t0, v_uv2), v_color.a);
    c.a = 1.0;
#elif PARTICLE_MODE == 1
    a.rgb = mix(v_color.rgb, a.rgb, v_color.a);
    c.rgb = vec3(1.0);
#endif
#ifdef OPACITY
    a.a = texture2D(t11, v_uvO).a;
#elif defined(IGNORE_TEX_ALPHA)
    a.a = 1.0;
#endif
    c *= a;
#endif
#if TERRAIN_WEIGHT == 1
    c.rgb *= texture2D(t3, v_uv2).a;
#elif TERRAIN_WEIGHT == 2
    c.a *= texture2D(t3, v_uv2).a;
#endif
#ifdef LIGHTMAP
    c.rgb *= texture2D(t1, v_uv2).rgb;
#endif
#ifdef MODULATE_2X
    c.rgb *= 2.0;
#endif
#ifdef MASK_EMISSION
    c.rgb = mix(c.rgb, unlit, emission);
#endif
#ifdef DENV
    {
        vec4 b = bump();
#ifdef DENV_CUBE
        vec3 e = textureCube(t12c, v_env).rgb;
#else
        vec3 e = texture2D(t12, v_env.xy + b.rg * u_fp[2].x).rgb;
#endif
#ifdef BUMP_LUMA
        e *= clamp(b.a * u_fp[2].y + u_fp[2].z, 0.0, 1.0);
#endif
#if DENV_OP == 1
        c.rgb = c.rgb + e;
#else
        c.rgb = c.rgb * e * 2.0;
#endif
    }
#endif
#ifdef SENV
    {
        vec4 b = bump();
#ifdef SENV_CUBE
        vec3 e = textureCube(t14c, v_senv).rgb;
#else
        vec3 e = texture2D(t14, v_senv.xy + b.rg * u_fp[2].w).rgb;
#endif
#ifdef BUMP
        e *= clamp(b.a * u_fp[3].x + u_fp[3].y, 0.0, 1.0);
#endif
#if S_OP == 0
        c.rgb += e * v_color.rgb;
#elif S_OP == 1
        c.rgb += e;
#elif defined(S_MASK_FROM_BASE)
        c.rgb += e * baseAlpha;
#elif defined(S_MASK)
        c.rgb += e * texture2D(t15, v_uvSM).a;
#else
        c.rgb += e;
#endif
    }
#endif
#ifdef DETAIL
    c.rgb = clamp(c.rgb * texture2D(t10, v_uvD).rgb * 2.0, 0.0, 1.0);
#endif
#ifdef EMISSIVE
#ifdef EMISSIVE_MASK
    c.rgb = mix(c.rgb, texture2D(t4, v_uvE).rgb, texture2D(t5, v_uvEM).a);
#else
    c.rgb = texture2D(t4, v_uvE).rgb;
#endif
#endif
#ifdef EMISSIVE_COLOR
    c.rgb = u_fp[4].rgb;
#endif
#ifdef CUBE_MASK
    float cubeMask = texture2D(t7, v_uvCM).a;
#else
    float cubeMask = 1.0;
#endif
#ifdef CUBE
    c.rgb += textureCube(t6, v_refl).rgb * cubeMask;
#endif
#ifdef ENV
    c.rgb += texture2D(t9, v_refl.xy).rgb * cubeMask;
#endif
    c.rgb = fogged(c.rgb);
#ifdef ALPHA_TEST
    if (c.a < u_fp[0].x)
        discard;
#endif
    gl_FragColor = c;
#endif
}
)";

struct FTexture
{
    GLuint Id = 0;
    GLenum Target = GL_TEXTURE_2D;
    Format Fmt = Format::BGRA8;
    int Mips = 1;
    GLint WrapS = -1, WrapT = -1;
    int Width = 0, Height = 0;
};

struct FTarget
{
    FTexture Color;
    GLuint Framebuffer = 0;
    GLuint Depth = 0;
    int Width = 0, Height = 0;
};

struct FProgram
{
    GLuint Id = 0;
    GLint Matrix, Tint, Rows, Flip, Params;
    GLint LocalToWorld, LocalToCamera, CameraToWorld, Eye, GlobalColor, Ambient, Lights, Terrain, Proj, Gen, EnvUV;
    GLint Location[AttribCount]; // -1 for an input the program does not declare
};

// a program is told apart by its fragment work and its vertex work
struct FProgramKey
{
    uint64_t Fragment, Vertex;
    bool operator==(const FProgramKey& Other) const { return Fragment == Other.Fragment && Vertex == Other.Vertex; }
};
struct FProgramKeyHash
{
    size_t operator()(const FProgramKey& K) const { return std::hash<uint64_t>()(K.Fragment * 0x9e3779b97f4a7c15ull ^ K.Vertex); }
};

std::unordered_map<FProgramKey, FProgram, FProgramKeyHash> GPrograms;

// a buffer from CreateBuffer
struct FBuffer
{
    GLuint Id = 0;
};

// buffers refilled for vertices that live for one draw
GLuint TransientBuffer()
{
    static GLuint Ring[16] = {};
    static int Next = 0;
    GLuint& Id = Ring[Next];
    Next = (Next + 1) % 16;
    if (!Id)
        glGenBuffers(1, &Id);
    return Id;
}

// what a draw's vertex program does, and the inputs it reads
struct FVertexFeatures
{
    bool Attr[AttribCount] = {};
    int ColorSource = 0;
    int Lights = 0; // the loop's length, the light count rounded up to a power of two
    int Projector = 0;
    bool Lit = false, StaticAdd = false, Terrain = false, ProjAtten = false;
    bool CubeReflect = false, CubeGen = false, DiffuseGen = false, SpecGen = false, CoordsGen = false, CoordsToRefl = false, Camera = false;
};

FVertexFeatures VertexFeatures(const DrawState& S, const Geometry& G)
{
    const VertexWork& W = S.Work;
    FVertexFeatures F;
    F.ColorSource = W.ColorSource;
    F.Lit = W.Lit;
    if (F.Lit)
    {
        F.StaticAdd = W.StaticAdd;
        while (F.Lights < W.NumLights)
            F.Lights = F.Lights ? F.Lights * 2 : 1;
    }
    F.Terrain = W.Terrain;
    F.Projector = S.ProjectorFB >= 0 ? W.Projector : 0;
    F.ProjAtten = F.Projector == 2 && W.ProjectorAtten;
    F.CubeReflect = W.CubeReflect;
    F.CubeGen = W.CubeReflect && W.CubeGen.On;
    F.DiffuseGen = W.DiffuseGen.On;
    F.SpecGen = W.SpecGen.On;
    F.CoordsGen = W.CoordsGen.On;
    F.CoordsToRefl = F.CoordsGen && W.CoordsToRefl;
    F.Camera = F.CubeGen || F.DiffuseGen || F.SpecGen || F.CoordsGen;
    const auto Present = [&](Attrib A) { return G.Attribs[A].Type != AttribType::None; };
    F.Attr[AttribPosition] = Present(AttribPosition);
    F.Attr[AttribNormal] = Present(AttribNormal) && (F.Lit || F.ProjAtten || F.CubeReflect || F.Camera);
    F.Attr[AttribDiffuse] = Present(AttribDiffuse) && F.ColorSource == 1;
    F.Attr[AttribSpecular] = Present(AttribSpecular) && F.ColorSource == 2;
    F.Attr[AttribUV] = Present(AttribUV);
    F.Attr[AttribUV2] = Present(AttribUV2);
    F.Attr[AttribProjector] = Present(AttribProjector) && F.Projector == 1;
    return F;
}

uint64_t VertexKey(const FVertexFeatures& F)
{
    uint64_t K = 0;
    int Bit = 0;
    const auto Put = [&](uint64_t Value, int Bits)
    {
        K |= (Value & ((1ull << Bits) - 1)) << Bit;
        Bit += Bits;
    };
    for (int i = 0; i < AttribCount; i++)
        Put(F.Attr[i], 1);
    Put(F.ColorSource, 2);
    Put(F.Lit, 1);
    Put(F.Lights, 5);
    Put(F.StaticAdd, 1);
    Put(F.Terrain, 1);
    Put(F.Projector, 2);
    Put(F.ProjAtten, 1);
    Put(F.CubeReflect, 1);
    Put(F.CubeGen, 1);
    Put(F.DiffuseGen, 1);
    Put(F.SpecGen, 1);
    Put(F.CoordsGen, 1);
    Put(F.CoordsToRefl, 1);
    return K;
}

std::string VertexDefines(const FVertexFeatures& F)
{
    std::string D;
    const auto Flag = [&](bool On, const char* Name)
    {
        if (On)
            D += std::string("#define ") + Name + "\n";
    };
    const auto Value = [&](const char* Name, int V)
    {
        D += std::string("#define ") + Name + " " + std::to_string(V) + "\n";
    };
    static const char* const Names[AttribCount] = {"A_POS", "A_NORMAL", "A_DIFFUSE", "A_SPECULAR", "A_UV", "A_UV2", "A_PROJ"};
    for (int i = 0; i < AttribCount; i++)
        Flag(F.Attr[i], Names[i]);
    Value("COLOR_SOURCE", F.ColorSource);
    Flag(F.Lit, "LIT");
    Value("N_LIGHTS", F.Lights);
    Flag(F.StaticAdd, "STATIC_ADD");
    Flag(F.Terrain, "TERRAIN");
    Value("PROJ_MODE", F.Projector);
    Flag(F.ProjAtten, "PROJ_ATTEN");
    Flag(F.CubeReflect, "CUBE_REFLECT");
    Flag(F.CubeGen, "CUBE_GEN");
    Flag(F.DiffuseGen, "DIFFUSE_GEN");
    Flag(F.SpecGen, "SPEC_GEN");
    Flag(F.CoordsGen, "COORDS_GEN");
    Flag(F.CoordsToRefl, "COORDS_TO_REFL");
    Flag(F.Camera, "CAMERA");
    Flag(F.Lit || F.ProjAtten || (F.CubeReflect && !F.CubeGen), "WORLD");
    return D;
}
FTarget* GCurrentTarget = nullptr;
int GViewportX, GViewportY, GViewportW = ScreenWidth, GViewportH = ScreenHeight;
bool GOpen = false;
// d3d shares the window's depth stencil surface with every target its size, so those targets start with the stencil
// the window was last cleared to. vitaGL starts each target with stencil 0, so a screen sized target is given it.
unsigned GWindowStencil = 0;

int TargetWidth() { return GCurrentTarget ? GCurrentTarget->Width : ScreenWidth; }
int TargetHeight() { return GCurrentTarget ? GCurrentTarget->Height : ScreenHeight; }

// gl counts rows from the bottom of the window; a render target is drawn upside down, so its rows count from the top
int GlY(int Y, int H) { return GCurrentTarget ? Y : TargetHeight() - (Y + H); }

GLuint Compile(GLenum Type, const std::string& Source)
{
    const GLuint Shader = glCreateShader(Type);
    const GLchar* Text = Source.c_str();
    glShaderSource(Shader, 1, &Text, nullptr);
    glCompileShader(Shader);
    GLint Ok = 0;
    glGetShaderiv(Shader, GL_COMPILE_STATUS, &Ok);
    if (!Ok)
    {
        char Log[1024] = "";
        glGetShaderInfoLog(Shader, sizeof(Log), nullptr, Log);
        sceClibPrintf("VitaGfx: shader compile failed: %s\n", Log);
    }
    return Shader;
}

// the bits of a draw's state that change which program it needs
uint64_t FragmentKey(const DrawState& S)
{
    uint64_t K = 0;
    int Bit = 0;
    const auto Put = [&](uint64_t Value, int Bits)
    {
        K |= (Value & ((1ull << Bits) - 1)) << Bit;
        Bit += Bits;
    };
    const bool Projector = S.ProjectorFB >= 0;
    Put(Projector, 1);
    if (Projector)
    {
        Put(S.ProjectorFB, 3);
        Put(S.Texture2 != nullptr, 1);
        Put(S.ProjectorBase, 3);
        Put(S.Gradient != nullptr, 1);
        Put(S.Fog, 1);
        Put(S.AlphaRef >= 0.f, 1);
        return K;
    }
    const bool Combine = S.Texture && S.Texture2 && S.CombineOp >= 0;
    Put(S.Texture != nullptr, 1);
    Put(Combine, 1);
    Put(Combine ? S.CombineOp : 0, 3);
    Put(Combine ? S.AlphaOp : 0, 3);
    Put(Combine ? S.MaskSource : 0, 2);
    Put(S.MaskTexture != nullptr, 1);
    Put(S.InvertMask, 1);
    Put(S.Texture ? S.ParticleMode : 0, 2);
    Put(S.Opacity != nullptr, 1);
    Put(S.IgnoreTextureAlpha, 1);
    Put(S.MaskTexture ? S.TerrainWeight : 0, 2);
    Put(S.Lightmap != nullptr, 1);
    Put(S.Modulate2X, 1);
    Put(S.MaskEmission, 1);
    Put(S.DiffuseEnv != nullptr, 1);
    Put(S.DiffuseEnvCube, 1);
    Put(S.DiffuseEnvOp, 1);
    Put(S.Bump != nullptr, 1);
    Put(S.BumpLuma, 1);
    Put(S.SpecEnv != nullptr, 1);
    Put(S.SpecEnvCube, 1);
    Put(S.SpecOp, 2);
    Put(S.SpecMask != nullptr, 1);
    Put(S.SpecMaskFromBase, 1);
    Put(S.Detail != nullptr, 1);
    Put(S.Emissive != nullptr, 1);
    Put(S.EmissiveMask != nullptr, 1);
    Put(S.EmissiveColorEnable, 1);
    Put(S.Cube != nullptr, 1);
    Put(S.CubeMask != nullptr, 1);
    Put(S.EnvTexture != nullptr, 1);
    Put(S.Fog, 1);
    Put(S.AlphaRef >= 0.f, 1);
    return K;
}

std::string Defines(const DrawState& S)
{
    std::string D;
    const auto Flag = [&](bool On, const char* Name)
    {
        if (On)
            D += std::string("#define ") + Name + "\n";
    };
    const auto Value = [&](const char* Name, int V)
    {
        D += std::string("#define ") + Name + " " + std::to_string(V) + "\n";
    };
    Flag(S.Fog, "FOG");
    Flag(S.AlphaRef >= 0.f, "ALPHA_TEST");
    if (S.ProjectorFB >= 0)
    {
        Flag(true, "PROJECTOR");
        Value("PROJ_FB", S.ProjectorFB);
        Flag(S.Texture2 != nullptr, "BASE");
        Value("PROJ_BASE", S.ProjectorBase);
        Flag(S.Gradient != nullptr, "GRADIENT");
        Flag(S.Texture2 != nullptr, "V_UVB");
        Flag(true, "V_PROJ");
        Flag(S.Gradient != nullptr, "V_GRAD");
        Flag(S.Fog, "V_VIEWW");
        return D;
    }
    const bool Combine = S.Texture && S.Texture2 && S.CombineOp >= 0;
    Flag(S.Texture != nullptr, "TEX");
    Flag(Combine, "COMBINE");
    Value("COMBINE_OP", Combine ? S.CombineOp : 0);
    Value("ALPHA_OP", Combine ? S.AlphaOp : 0);
    Value("MASK_SOURCE", Combine ? S.MaskSource : 0);
    Flag(S.MaskTexture != nullptr, "MASK");
    Flag(S.InvertMask, "INVERT_MASK");
    Value("PARTICLE_MODE", S.Texture ? S.ParticleMode : 0);
    Flag(S.Opacity != nullptr, "OPACITY");
    Flag(S.IgnoreTextureAlpha, "IGNORE_TEX_ALPHA");
    Value("TERRAIN_WEIGHT", S.MaskTexture ? S.TerrainWeight : 0);
    Flag(S.Lightmap != nullptr, "LIGHTMAP");
    Flag(S.Modulate2X, "MODULATE_2X");
    Flag(S.MaskEmission, "MASK_EMISSION");
    Flag(S.DiffuseEnv != nullptr, "DENV");
    Flag(S.DiffuseEnvCube, "DENV_CUBE");
    Value("DENV_OP", S.DiffuseEnvOp);
    Flag(S.Bump != nullptr, "BUMP");
    Flag(S.BumpLuma, "BUMP_LUMA");
    Flag(S.SpecEnv != nullptr, "SENV");
    Flag(S.SpecEnvCube, "SENV_CUBE");
    Value("S_OP", S.SpecOp);
    Flag(S.SpecMask != nullptr, "S_MASK");
    Flag(S.SpecMaskFromBase, "S_MASK_FROM_BASE");
    Flag(S.Detail != nullptr, "DETAIL");
    Flag(S.Emissive != nullptr, "EMISSIVE");
    Flag(S.EmissiveMask != nullptr, "EMISSIVE_MASK");
    Flag(S.EmissiveColorEnable, "EMISSIVE_COLOR");
    Flag(S.Cube != nullptr, "CUBE");
    Flag(S.CubeMask != nullptr, "CUBE_MASK");
    Flag(S.EnvTexture != nullptr, "ENV");
    Flag(S.Texture != nullptr, "V_UV");
    Flag(S.Lightmap || (S.MaskTexture && S.TerrainWeight) || (S.Texture && S.ParticleMode == 2), "V_UV2");
    Flag(Combine, "V_UVB");
    Flag(S.MaskTexture != nullptr, "V_UVM");
    Flag(S.Emissive != nullptr, "V_UVE");
    Flag(S.EmissiveMask != nullptr, "V_UVEM");
    Flag(S.CubeMask != nullptr, "V_UVCM");
    Flag(S.Cube || S.EnvTexture, "V_REFL");
    Flag(S.Fog, "V_VIEWW");
    Flag(S.Detail != nullptr, "V_UVD");
    Flag(S.Opacity != nullptr, "V_UVO");
    Flag(S.DiffuseEnv != nullptr, "V_ENV");
    Flag(S.Bump != nullptr, "V_UVBUMP");
    Flag(S.SpecEnv != nullptr, "V_SENV");
    Flag(S.SpecMask != nullptr, "V_UVSM");
    return D;
}

const FProgram& ProgramFor(const DrawState& S, const FVertexFeatures& F)
{
    const FProgramKey Key = {FragmentKey(S), VertexKey(F)};
    auto Found = GPrograms.find(Key);
    if (Found != GPrograms.end())
        return Found->second;
    const std::string Head = Defines(S) + VertexDefines(F);
    const GLuint Vertex = Compile(GL_VERTEX_SHADER, Head + GVaryings + GVertexSource);
    const GLuint Fragment = Compile(GL_FRAGMENT_SHADER, Head + GVaryings + GFragmentSource);
    FProgram P;
    P.Id = glCreateProgram();
    glAttachShader(P.Id, Vertex);
    glAttachShader(P.Id, Fragment);
    static const char* const Attributes[AttribCount] = {"a_pos", "a_normal", "a_diffuse", "a_specular", "a_uv", "a_uv2", "a_proj"};
    // vitaGL's bindings assume the declared inputs take the first locations in order
    GLuint Next = 0;
    for (int i = 0; i < AttribCount; i++)
    {
        P.Location[i] = F.Attr[i] ? static_cast<GLint>(Next) : -1;
        if (F.Attr[i])
            glBindAttribLocation(P.Id, Next++, Attributes[i]);
    }
    glLinkProgram(P.Id);
    GLint Ok = 0;
    glGetProgramiv(P.Id, GL_LINK_STATUS, &Ok);
    if (!Ok)
        sceClibPrintf("VitaGfx: program link failed for key %016llx %016llx\n", static_cast<unsigned long long>(Key.Fragment), static_cast<unsigned long long>(Key.Vertex));
    glUseProgram(P.Id);
    // each sampler keeps its own unit
    static const char* const Samplers[] = {"t0", "t1", "t2", "t3", "t4", "t5", "t6", "t7", "t8", "t9", "t10", "t11", "t12", "t13", "t14", "t15"};
    for (int i = 0; i < 16; i++)
    {
        const GLint Location = glGetUniformLocation(P.Id, Samplers[i]);
        if (Location >= 0)
            glUniform1i(Location, i);
    }
    const GLint Cube12 = glGetUniformLocation(P.Id, "t12c");
    if (Cube12 >= 0)
        glUniform1i(Cube12, 12);
    const GLint Cube14 = glGetUniformLocation(P.Id, "t14c");
    if (Cube14 >= 0)
        glUniform1i(Cube14, 14);
    P.Matrix = glGetUniformLocation(P.Id, "u_m");
    P.Tint = glGetUniformLocation(P.Id, "u_tint");
    P.Rows = glGetUniformLocation(P.Id, "u_rows");
    P.Flip = glGetUniformLocation(P.Id, "u_flip");
    P.Params = glGetUniformLocation(P.Id, "u_fp");
    P.LocalToWorld = glGetUniformLocation(P.Id, "u_l2w");
    P.LocalToCamera = glGetUniformLocation(P.Id, "u_l2c");
    P.CameraToWorld = glGetUniformLocation(P.Id, "u_c2w");
    P.Eye = glGetUniformLocation(P.Id, "u_eye");
    P.GlobalColor = glGetUniformLocation(P.Id, "u_gcolor");
    P.Ambient = glGetUniformLocation(P.Id, "u_amb");
    P.Lights = glGetUniformLocation(P.Id, "u_lights");
    P.Terrain = glGetUniformLocation(P.Id, "u_terrain");
    P.Proj = glGetUniformLocation(P.Id, "u_proj");
    P.Gen = glGetUniformLocation(P.Id, "u_gen");
    P.EnvUV = glGetUniformLocation(P.Id, "u_envuv");
    return GPrograms.emplace(Key, P).first->second;
}

// binds a texture to a unit with its wrapping, which gl keeps on the texture itself
void BindTexture(int Unit, void* Handle, bool ClampU, bool ClampV)
{
    if (!Handle)
        return;
    FTexture* T = static_cast<FTexture*>(Handle);
    glActiveTexture(GL_TEXTURE0 + Unit);
    glBindTexture(T->Target, T->Id);
    const GLint S = ClampU ? GL_CLAMP_TO_EDGE : GL_REPEAT;
    const GLint V = ClampV ? GL_CLAMP_TO_EDGE : GL_REPEAT;
    if (T->WrapS != S)
    {
        glTexParameteri(T->Target, GL_TEXTURE_WRAP_S, S);
        T->WrapS = S;
    }
    if (T->WrapT != V)
    {
        glTexParameteri(T->Target, GL_TEXTURE_WRAP_T, V);
        T->WrapT = V;
    }
}

void ApplyBlend(Blend Mode)
{
    if (Mode == Blend::Opaque)
    {
        glDisable(GL_BLEND);
        return;
    }
    glEnable(GL_BLEND);
    switch (Mode)
    {
    case Blend::Alpha: glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA); break;
    case Blend::Add: glBlendFunc(GL_ONE, GL_ONE); break;
    case Blend::Modulate: glBlendFunc(GL_DST_COLOR, GL_ZERO); break;
    case Blend::Modulate2X: glBlendFunc(GL_DST_COLOR, GL_SRC_COLOR); break;
    case Blend::Premultiplied: glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA); break;
    case Blend::Invisible: glBlendFunc(GL_ZERO, GL_ONE); break;
    case Blend::Darken: glBlendFunc(GL_ZERO, GL_ONE_MINUS_SRC_COLOR); break;
    case Blend::Screen: glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_COLOR); break;
    case Blend::AlphaAdd: glBlendFunc(GL_SRC_ALPHA, GL_ONE); break;
    default: glBlendFunc(GL_ONE, GL_ZERO); break;
    }
}

GLenum StencilCompare(int Value)
{
    switch (Value)
    {
    case 1: return GL_NEVER;
    case 2: return GL_LESS;
    case 3: return GL_EQUAL;
    case 4: return GL_LEQUAL;
    case 5: return GL_GREATER;
    case 6: return GL_NOTEQUAL;
    case 7: return GL_GEQUAL;
    default: return GL_ALWAYS;
    }
}

GLenum StencilOperation(int Value)
{
    switch (Value)
    {
    case 2: return GL_ZERO;
    case 3: return GL_REPLACE;
    case 4: return GL_INCR;
    case 5: return GL_DECR;
    case 6: return GL_INVERT;
    case 7: return GL_INCR_WRAP;
    case 8: return GL_DECR_WRAP;
    default: return GL_KEEP;
    }
}

void ApplyDepthStencil(const DrawState& S)
{
    // depth always tests, so writes happen even when the draw does not test
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(S.DepthTest ? GL_LEQUAL : GL_ALWAYS);
    glDepthMask(S.DepthWrite ? GL_TRUE : GL_FALSE);
    // a zeroed state means always and keep, as 8 and 1 do
    const bool Stencil = (S.StencilTest != 0 && S.StencilTest != 8) || S.StencilFail > 1 || S.StencilZFail > 1 || S.StencilPass > 1;
    if (!Stencil)
    {
        glDisable(GL_STENCIL_TEST);
        return;
    }
    glEnable(GL_STENCIL_TEST);
    glStencilFunc(StencilCompare(S.StencilTest), S.StencilRef & 0xff, S.StencilMask & 0xff);
    glStencilOp(StencilOperation(S.StencilFail), StencilOperation(S.StencilZFail), StencilOperation(S.StencilPass));
    glStencilMask(S.StencilWriteMask & 0xff);
}

void ApplyRaster(int Cull, int ZBias)
{
    if (Cull == 0)
        glDisable(GL_CULL_FACE);
    else
    {
        glEnable(GL_CULL_FACE);
        glCullFace(GL_BACK);
        // drawing a render target upside down turns its winding over
        const bool Clockwise = (Cull == 2) != (GCurrentTarget != nullptr);
        glFrontFace(Clockwise ? GL_CW : GL_CCW);
    }
    // pulls decals and projectors toward the camera, as the xbox z bias does
    if (ZBias)
    {
        glEnable(GL_POLYGON_OFFSET_FILL);
        glPolygonOffset(-1.f, -2.f * ZBias);
    }
    else
        glDisable(GL_POLYGON_OFFSET_FILL);
    glViewport(GViewportX, GlY(GViewportY, GViewportH), GViewportW, GViewportH);
}

GLenum PrimMode(Prim P)
{
    switch (P)
    {
    case Prim::Points: return GL_POINTS;
    case Prim::Lines: return GL_LINES;
    case Prim::LineStrip: return GL_LINE_STRIP;
    case Prim::TriangleStrip: return GL_TRIANGLE_STRIP;
    default: return GL_TRIANGLES;
    }
}

// the shader wants a coordinate's u and v rows of the three by two matrix
void SplitUV(const float UV[6], float* Rows)
{
    Rows[0] = UV[0]; Rows[1] = UV[2]; Rows[2] = UV[4]; Rows[3] = 0.f;
    Rows[4] = UV[1]; Rows[5] = UV[3]; Rows[6] = UV[5]; Rows[7] = 0.f;
}

bool Compressed(Format F) { return F == Format::DXT1 || F == Format::DXT3 || F == Format::DXT5; }

GLenum CompressedFormat(Format F)
{
    return F == Format::DXT1 ? GL_COMPRESSED_RGBA_S3TC_DXT1_EXT : F == Format::DXT3 ? GL_COMPRESSED_RGBA_S3TC_DXT3_EXT : GL_COMPRESSED_RGBA_S3TC_DXT5_EXT;
}

// one level of a texture or cube face. signed formats are kept biased by half, as gl has no signed bytes here.
void UploadLevel(FTexture* T, GLenum Target, int Mip, int Width, int Height, const void* Data, int BytesPerRow)
{
    if (Mip == 0)
    {
        T->Width = Width;
        T->Height = Height;
    }
    if (Compressed(T->Fmt))
    {
        const int Rows = (Height + 3) / 4;
        glCompressedTexImage2D(Target, Mip, CompressedFormat(T->Fmt), Width, Height, 0, BytesPerRow * Rows, Data);
        return;
    }
    const uint8_t* Source = static_cast<const uint8_t*>(Data);
    std::vector<uint8_t> Pixels(static_cast<size_t>(Width) * Height * 4);
    for (int Y = 0; Y < Height; Y++)
    {
        const uint8_t* Row = Source + static_cast<size_t>(Y) * BytesPerRow;
        uint8_t* Out = Pixels.data() + static_cast<size_t>(Y) * Width * 4;
        for (int X = 0; X < Width; X++)
        {
            if (T->Fmt == Format::V8U8)
            {
                Out[X * 4 + 0] = Row[X * 2 + 0] ^ 0x80;
                Out[X * 4 + 1] = Row[X * 2 + 1] ^ 0x80;
                Out[X * 4 + 2] = 0x80;
                Out[X * 4 + 3] = 0xff;
            }
            else if (T->Fmt == Format::RGBA8Snorm)
            {
                for (int C = 0; C < 4; C++)
                    Out[X * 4 + C] = Row[X * 4 + C] ^ 0x80;
            }
            else
            {
                // bgra to rgba
                Out[X * 4 + 0] = Row[X * 4 + 2];
                Out[X * 4 + 1] = Row[X * 4 + 1];
                Out[X * 4 + 2] = Row[X * 4 + 0];
                Out[X * 4 + 3] = Row[X * 4 + 3];
            }
        }
    }
    glTexImage2D(Target, Mip, GL_RGBA, Width, Height, 0, GL_RGBA, GL_UNSIGNED_BYTE, Pixels.data());
}

FTexture* MakeTexture(GLenum Target, Format F, int Mips)
{
    FTexture* T = new FTexture;
    T->Target = Target;
    T->Fmt = F;
    T->Mips = Mips;
    glGenTextures(1, &T->Id);
    glBindTexture(Target, T->Id);
    glTexParameteri(Target, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(Target, GL_TEXTURE_MIN_FILTER, Mips > 1 ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR);
    return T;
}

void MakeTargetStorage(FTarget* T, int Width, int Height)
{
    T->Width = T->Color.Width = Width;
    T->Height = T->Color.Height = Height;
    glBindTexture(GL_TEXTURE_2D, T->Color.Id);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, Width, Height, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glBindRenderbuffer(GL_RENDERBUFFER, T->Depth);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH24_STENCIL8, Width, Height);
    glBindFramebuffer(GL_FRAMEBUFFER, T->Framebuffer);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, T->Color.Id, 0);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, T->Depth);
    const GLenum Status = glCheckFramebufferStatus(GL_FRAMEBUFFER);
    if (Status != GL_FRAMEBUFFER_COMPLETE)
        sceClibPrintf("VitaGfx: render target %dx%d incomplete (0x%04x)\n", Width, Height, Status);
    glBindFramebuffer(GL_FRAMEBUFFER, GCurrentTarget ? GCurrentTarget->Framebuffer : 0);
}

struct FHwProgram
{
    GLuint Id = 0;
    GLint C, Half, PixelC, TexScale, Signed, Bump, AlphaRef;
    unsigned Inputs = 0; // the input registers the vertex program reads
};

// the engine's blend numbering is d3d's
GLenum HwBlendFactor(int Value)
{
    switch (Value)
    {
    case 1: return GL_ZERO;
    case 3: return GL_SRC_COLOR;
    case 4: return GL_ONE_MINUS_SRC_COLOR;
    case 5: return GL_SRC_ALPHA;
    case 6: return GL_ONE_MINUS_SRC_ALPHA;
    case 7: return GL_DST_ALPHA;
    case 8: return GL_ONE_MINUS_DST_ALPHA;
    case 9: return GL_DST_COLOR;
    case 10: return GL_ONE_MINUS_DST_COLOR;
    case 11: return GL_SRC_ALPHA_SATURATE;
    default: return GL_ONE;
    }
}

bool Compiled(GLuint Shader)
{
    GLint Ok = 0;
    glGetShaderiv(Shader, GL_COMPILE_STATUS, &Ok);
    return Ok != 0;
}

// an empty stage reads (0, 0, 0, 1) as on d3d, not the texture the last draw left bound
FTexture* EmptyTexture(bool Cube)
{
    static FTexture* Empty[2] = {};
    FTexture*& T = Empty[Cube ? 1 : 0];
    if (!T)
    {
        T = MakeTexture(Cube ? GL_TEXTURE_CUBE_MAP : GL_TEXTURE_2D, Format::BGRA8, 1);
        const uint32_t Black = 0xff000000;
        for (int Face = 0; Face < (Cube ? 6 : 1); Face++)
            UploadLevel(T, Cube ? GL_TEXTURE_CUBE_MAP_POSITIVE_X + Face : GL_TEXTURE_2D, 0, 1, 1, &Black, 4);
    }
    return T;
}

}

void port::gfx::Open(int width, int height)
{
    if (GOpen)
        return;
    // the display is the screen's own size; a game size that differs only moves the viewport
    // a frame goes back to the window after its frame effects and visits targets more than once; vitaGL plans one
    // scene per frame for each. measured in GEO_01A: up to 6 window scenes and 7 on one target; 8 is gxm's limit.
    vglSetupRenderTargetScenesNum(8, 8);
    // vitaGL's garbage collector stays off the game thread's core
    vglSetupGarbageCollector(0x10000100, SCE_KERNEL_CPU_MASK_USER_0 | SCE_KERNEL_CPU_MASK_USER_1);
    // compiled shaders are kept on the card; named here because vitaGL's title id read is not terminated on vita3k
    vglSetShaderCachePath("ux0:data/shader_cache/DLTA00001");
    vglInitExtended(0, ScreenWidth, ScreenHeight, 8 * 1024 * 1024, SCE_GXM_MULTISAMPLE_NONE);
    for (GLuint i = 0; i < AttribCount; i++)
        glEnableVertexAttribArray(i);
    GOpen = true;
    sceClibPrintf("VitaGfx: vitaGL open at %dx%d, the game asks for %dx%d\n", ScreenWidth, ScreenHeight, width, height);
}

void port::gfx::Resize(int width, int height) {}
void port::gfx::SetFullscreen(bool fullscreen) {}
bool port::gfx::IsFullscreen() { return true; }
void port::gfx::SetVSync(bool vsync) {}

void port::gfx::BeginFrame()
{
    GCurrentTarget = nullptr;
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    SetViewport(0, 0, ScreenWidth, ScreenHeight);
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
    if (!color && !depth && !stencil)
        return;
    // a d3d clear stays inside the viewport
    glEnable(GL_SCISSOR_TEST);
    glScissor(GViewportX, GlY(GViewportY, GViewportH), GViewportW, GViewportH);
    GLbitfield Bits = 0;
    if (color)
    {
        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        glClearColor(r, g, b, a);
        Bits |= GL_COLOR_BUFFER_BIT;
    }
    if (depth)
    {
        glDepthMask(GL_TRUE);
        glClearDepthf(z);
        Bits |= GL_DEPTH_BUFFER_BIT;
    }
    if (stencil)
    {
        glStencilMask(0xff);
        glClearStencil(stencilValue & 0xff);
        Bits |= GL_STENCIL_BUFFER_BIT;
        if (!GCurrentTarget)
            GWindowStencil = stencilValue & 0xff;
    }
    glClear(Bits);
    glDisable(GL_SCISSOR_TEST);
}

void* port::gfx::CreateTexture(Format format, int width, int height, int mips)
{
    return MakeTexture(GL_TEXTURE_2D, format, mips);
}

void port::gfx::UploadTexture(void* texture, int mip, int width, int height, const void* data, int bytesPerRow)
{
    FTexture* T = static_cast<FTexture*>(texture);
    glBindTexture(GL_TEXTURE_2D, T->Id);
    UploadLevel(T, GL_TEXTURE_2D, mip, width, height, data, bytesPerRow);
}

void port::gfx::DestroyTexture(void* texture)
{
    FTexture* T = static_cast<FTexture*>(texture);
    if (!T)
        return;
    glDeleteTextures(1, &T->Id);
    delete T;
}

void* port::gfx::CreateHwProgram(const char* vertexText, const char* pixelText, const char* macros, unsigned cubeStages)
{
    std::string VertexSource, FragmentSource;
    unsigned Inputs = 0;
    if (!TranslateHardwareShaderGlsl(vertexText, pixelText, macros, cubeStages, VertexSource, FragmentSource, Inputs))
        return nullptr;
    const GLuint Vertex = Compile(GL_VERTEX_SHADER, VertexSource);
    const GLuint Fragment = Compile(GL_FRAGMENT_SHADER, FragmentSource);
    if (!Compiled(Vertex) || !Compiled(Fragment))
    {
        glDeleteShader(Vertex);
        glDeleteShader(Fragment);
        return nullptr;
    }
    FHwProgram* P = new FHwProgram;
    P->Inputs = Inputs;
    P->Id = glCreateProgram();
    glAttachShader(P->Id, Vertex);
    glAttachShader(P->Id, Fragment);
    for (GLuint i = 0; i < 16; i++)
    {
        if (Inputs & (1u << i))
            glBindAttribLocation(P->Id, i, ("a_v" + std::to_string(i)).c_str());
    }
    glLinkProgram(P->Id);
    GLint Ok = 0;
    glGetProgramiv(P->Id, GL_LINK_STATUS, &Ok);
    if (!Ok)
    {
        sceClibPrintf("VitaGfx: hardware shader link failed\n");
        glDeleteProgram(P->Id);
        delete P;
        return nullptr;
    }
    glUseProgram(P->Id);
    for (int i = 0; i < 4; i++)
    {
        const GLint Location = glGetUniformLocation(P->Id, ("s" + std::to_string(i)).c_str());
        if (Location >= 0)
            glUniform1i(Location, i);
    }
    P->C = glGetUniformLocation(P->Id, "c");
    P->Half = glGetUniformLocation(P->Id, "u_half");
    P->PixelC = glGetUniformLocation(P->Id, "u_c");
    P->TexScale = glGetUniformLocation(P->Id, "u_ts");
    P->Signed = glGetUniformLocation(P->Id, "u_sg");
    P->Bump = glGetUniformLocation(P->Id, "u_bump");
    P->AlphaRef = glGetUniformLocation(P->Id, "u_aref");
    return P;
}

void port::gfx::DrawHw(const HwDrawState& state, Prim prim, const float* inputs, int vertexCount, int inputsPerVertex, const uint32_t* indices, int indexCount)
{
    if (!GOpen || vertexCount <= 0 || !state.Program)
        return;
    const FHwProgram* P = static_cast<const FHwProgram*>(state.Program);
    glUseProgram(P->Id);
    if (state.BlendEnable)
    {
        glEnable(GL_BLEND);
        glBlendFunc(HwBlendFactor(state.SrcBlend), HwBlendFactor(state.DestBlend));
    }
    else
        glDisable(GL_BLEND);
    ApplyDepthStencil(state.Base);
    ApplyRaster(state.Base.Cull, state.Base.ZBias);

    if (P->C >= 0)
        glUniform4fv(P->C, 96, state.VertexConstants);
    const float Half[4] = {1.f / static_cast<float>(GViewportW), 1.f / static_cast<float>(GViewportH), GCurrentTarget ? -1.f : 1.f, 0.f};
    glUniform4fv(P->Half, 1, Half);
    if (P->PixelC >= 0)
        glUniform4fv(P->PixelC, 8, state.PixelConstants);
    if (P->Bump >= 0)
        glUniform4fv(P->Bump, 1, state.BumpScale);
    if (P->AlphaRef >= 0)
        glUniform1f(P->AlphaRef, state.Base.AlphaRef);

    float TexScale[16], Signed[16];
    for (int i = 0; i < 4; i++)
    {
        const bool Cube = (state.CubeStages & (1u << i)) != 0;
        FTexture* T = static_cast<FTexture*>(state.Textures[i]);
        if (!T)
            T = EmptyTexture(Cube);
        BindTexture(i, T, state.ClampU[i], state.ClampV[i]);
        const bool Linear = state.Linear[i] && T->Width > 0 && T->Height > 0;
        TexScale[i * 4 + 0] = Linear ? 1.f / static_cast<float>(T->Width) : 1.f;
        TexScale[i * 4 + 1] = Linear ? 1.f / static_cast<float>(T->Height) : 1.f;
        TexScale[i * 4 + 2] = TexScale[i * 4 + 3] = 1.f;
        // v8u8 reads as (u, v, 0, 1) and the four-channel signed format decodes every channel
        const float Uv = T->Fmt == Format::V8U8 || T->Fmt == Format::RGBA8Snorm ? 1.f : 0.f;
        Signed[i * 4 + 0] = Signed[i * 4 + 1] = Signed[i * 4 + 2] = Uv;
        Signed[i * 4 + 3] = T->Fmt == Format::RGBA8Snorm ? 1.f : 0.f;
    }
    if (P->TexScale >= 0)
        glUniform4fv(P->TexScale, 4, TexScale);
    if (P->Signed >= 0)
        glUniform4fv(P->Signed, 4, Signed);

    // inputs the vertex program reads past the ones given read zero, as the metal backend's do. vitaGL takes every
    // attribute as an offset into one interleaved stream, so those registers are padded into the vertices.
    int Stride = inputsPerVertex;
    for (int i = inputsPerVertex; i < 16; i++)
    {
        if (P->Inputs & (1u << i))
            Stride = i + 1;
    }
    const float* Vertices = inputs;
    static std::vector<float> Padded;
    if (Stride > inputsPerVertex)
    {
        Padded.assign(static_cast<size_t>(vertexCount) * Stride * 4, 0.f);
        for (int v = 0; v < vertexCount; v++)
            memcpy(&Padded[static_cast<size_t>(v) * Stride * 4], inputs + static_cast<size_t>(v) * inputsPerVertex * 4, inputsPerVertex * 16);
        Vertices = Padded.data();
    }
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
    for (GLuint i = 0; i < 16; i++)
    {
        if (!(P->Inputs & (1u << i)))
            continue;
        if (i >= AttribCount)
            glEnableVertexAttribArray(i);
        glVertexAttribPointer(i, 4, GL_FLOAT, GL_FALSE, Stride * 16, Vertices + i * 4);
    }
    if (indices)
        glDrawElements(PrimMode(prim), indexCount, GL_UNSIGNED_INT, indices);
    else
        glDrawArrays(PrimMode(prim), 0, vertexCount);
    // the fixed function programs use the first arrays only
    for (GLuint i = AttribCount; i < 16; i++)
    {
        if (P->Inputs & (1u << i))
            glDisableVertexAttribArray(i);
    }
}

void* port::gfx::CreateBuffer(const void* data, int bytes)
{
    FBuffer* B = new FBuffer;
    glGenBuffers(1, &B->Id);
    glBindBuffer(GL_ARRAY_BUFFER, B->Id);
    glBufferData(GL_ARRAY_BUFFER, bytes, data, GL_STATIC_DRAW);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    return B;
}

void port::gfx::DestroyBuffer(void* buffer)
{
    FBuffer* B = static_cast<FBuffer*>(buffer);
    if (!B)
        return;
    glDeleteBuffers(1, &B->Id);
    delete B;
}

void* port::gfx::CreateCubeTexture(Format format, int size)
{
    return MakeTexture(GL_TEXTURE_CUBE_MAP, format, 1);
}

void port::gfx::UploadCubeFace(void* texture, int face, int size, const void* data, int bytesPerRow)
{
    FTexture* T = static_cast<FTexture*>(texture);
    glBindTexture(GL_TEXTURE_CUBE_MAP, T->Id);
    UploadLevel(T, GL_TEXTURE_CUBE_MAP_POSITIVE_X + face, 0, size, size, data, bytesPerRow);
}

void* port::gfx::CreateRenderTarget(int width, int height)
{
    FTarget* T = new FTarget;
    glGenTextures(1, &T->Color.Id);
    glBindTexture(GL_TEXTURE_2D, T->Color.Id);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glGenRenderbuffers(1, &T->Depth);
    glGenFramebuffers(1, &T->Framebuffer);
    MakeTargetStorage(T, width, height);
    return T;
}

void port::gfx::ResizeRenderTarget(void* target, int width, int height)
{
    MakeTargetStorage(static_cast<FTarget*>(target), width, height);
}

void port::gfx::SetRenderTarget(void* target)
{
    FTarget* T = static_cast<FTarget*>(target);
    if (T == GCurrentTarget)
        return;
    GCurrentTarget = T;
    glBindFramebuffer(GL_FRAMEBUFFER, T ? T->Framebuffer : 0);
    SetViewport(0, 0, TargetWidth(), TargetHeight());
    if (T && T->Width == ScreenWidth && T->Height == ScreenHeight)
        Clear(false, 0.f, 0.f, 0.f, 0.f, false, 1.f, true, GWindowStencil);
}

void* port::gfx::RenderTargetColor(void* target)
{
    return target ? &static_cast<FTarget*>(target)->Color : nullptr;
}

void port::gfx::Draw(const DrawState& state, const Geometry& geometry)
{
    const int Count = geometry.IndexData ? geometry.IndexCount : geometry.VertexCount;
    if (!GOpen || Count <= 0)
        return;
    const FVertexFeatures F = VertexFeatures(state, geometry);
    const FProgram& P = ProgramFor(state, F);
    glUseProgram(P.Id);
    ApplyBlend(state.BlendMode);
    ApplyDepthStencil(state);
    ApplyRaster(state.Cull, state.ZBias);

    float Matrix[16];
    memcpy(Matrix, state.Matrix, sizeof(Matrix));
    // xbox pixel centres sit on whole coordinates and gl's on halves: move everything half a pixel right and down.
    // this is before the target flip, as in the hardware shader path.
    for (int Col = 0; Col < 4; Col++)
    {
        Matrix[Col * 4 + 0] += Matrix[Col * 4 + 3] / static_cast<float>(GViewportW);
        Matrix[Col * 4 + 1] -= Matrix[Col * 4 + 3] / static_cast<float>(GViewportH);
    }
    glUniformMatrix4fv(P.Matrix, 1, GL_FALSE, Matrix);
    glUniform4fv(P.Tint, 1, state.Tint);
    float Rows[80];
    SplitUV(state.UV, Rows + 0);
    SplitUV(state.UV2, Rows + 8);
    SplitUV(state.MaskUV, Rows + 16);
    SplitUV(state.EmissiveUV, Rows + 24);
    SplitUV(state.EmissiveMaskUV, Rows + 32);
    SplitUV(state.CubeMaskUV, Rows + 40);
    SplitUV(state.DetailUV, Rows + 48);
    SplitUV(state.OpacityUV, Rows + 56);
    SplitUV(state.BumpUV, Rows + 64);
    SplitUV(state.SpecMaskUV, Rows + 72);
    glUniform4fv(P.Rows, 20, Rows);
    const float Flip[4] = {GCurrentTarget ? -1.f : 1.f, 0.f, 0.f, 0.f};
    glUniform4fv(P.Flip, 1, Flip);
    const float Params[20] = {
        state.AlphaRef, state.CombineScale, state.FogStart, state.FogEnd,
        state.FogColor[0], state.FogColor[1], state.FogColor[2], state.MaskConstant,
        state.BumpScale, state.LumaScale, state.LumaOffset, state.SpecBumpScale,
        state.SpecLumaScale, state.SpecLumaOffset, 0.f, 0.f,
        state.EmissiveColor[0], state.EmissiveColor[1], state.EmissiveColor[2], 0.f};
    glUniform4fv(P.Params, 5, Params);


    // the fixed function vertex work
    const VertexWork& W = state.Work;
    if (P.LocalToWorld >= 0)
        glUniformMatrix4fv(P.LocalToWorld, 1, GL_FALSE, W.LocalToWorld);
    if (P.LocalToCamera >= 0)
        glUniformMatrix4fv(P.LocalToCamera, 1, GL_FALSE, W.LocalToCamera);
    if (P.CameraToWorld >= 0)
        glUniformMatrix4fv(P.CameraToWorld, 1, GL_FALSE, W.CameraToWorld);
    if (P.Eye >= 0)
        glUniform4f(P.Eye, W.Eye[0], W.Eye[1], W.Eye[2], 0.f);
    if (P.GlobalColor >= 0)
        glUniform4fv(P.GlobalColor, 1, W.GlobalColor);
    if (P.Ambient >= 0)
        glUniform4f(P.Ambient, W.Ambient[0], W.Ambient[1], W.Ambient[2], 0.f);
    if (P.Lights >= 0 && F.Lights > 0)
    {
        // per light: position and type, direction and range, spot direction and cos theta, colour and cos phi, falloff
        float Lights[MaxLights * 20] = {};
        for (int i = 0; i < W.NumLights && i < F.Lights; i++)
        {
            const Light& L = W.Lights[i];
            float* Out = Lights + i * 20;
            const float Rows[20] = {L.Position[0], L.Position[1], L.Position[2], static_cast<float>(L.Type),
                L.Direction[0], L.Direction[1], L.Direction[2], L.Range,
                L.SpotDirection[0], L.SpotDirection[1], L.SpotDirection[2], L.CosTheta,
                L.Color[0], L.Color[1], L.Color[2], L.CosPhi,
                L.A0, L.A1, L.A2, 0.f};
            memcpy(Out, Rows, sizeof(Rows));
        }
        glUniform4fv(P.Lights, F.Lights * 5, Lights);
    }
    if (P.Terrain >= 0)
    {
        float Terrain[8];
        memcpy(Terrain, W.TerrainU, 16);
        memcpy(Terrain + 4, W.TerrainV, 16);
        glUniform4fv(P.Terrain, 2, Terrain);
    }
    if (P.Proj >= 0)
    {
        float Proj[24] = {};
        memcpy(Proj + 0, W.ProjS, 16);
        memcpy(Proj + 4, W.ProjT, 16);
        memcpy(Proj + 8, W.ProjQ, 16);
        memcpy(Proj + 12, W.GradS, 16);
        memcpy(Proj + 16, W.GradT, 16);
        memcpy(Proj + 20, W.ProjectorAxis, 12);
        glUniform4fv(P.Proj, 6, Proj);
    }
    if (P.Gen >= 0)
    {
        // per generator: its flags, then its matrix's columns (identity without one)
        float Gen[64] = {};
        const EnvGen* Gens[4] = {&W.CubeGen, &W.DiffuseGen, &W.SpecGen, &W.CoordsGen};
        for (int g = 0; g < 4; g++)
        {
            float* Out = Gen + g * 16;
            Out[0] = Gens[g]->Normal ? 1.f : 0.f;
            Out[1] = Gens[g]->World ? 1.f : 0.f;
            Out[2] = Gens[g]->Sphere ? 1.f : 0.f;
            for (int Col = 0; Col < 3; Col++)
                for (int Row = 0; Row < 3; Row++)
                    Out[4 + Col * 4 + Row] = Gens[g]->HasMatrix ? Gens[g]->Matrix[Row * 3 + Col] : (Row == Col ? 1.f : 0.f);
        }
        glUniform4fv(P.Gen, 16, Gen);
    }
    if (P.EnvUV >= 0)
    {
        const float EnvUV[8] = {W.EnvUV[0], W.EnvUV[1], W.EnvUV[2], W.EnvUV[3], W.EnvUV[4], W.EnvUV[5], 0.f, 0.f};
        glUniform4fv(P.EnvUV, 2, EnvUV);
    }

    // the same units the shader's samplers name; the clamped ones match the metal backend's samplers
    BindTexture(0, state.Texture, state.ClampU, state.ClampV);
    BindTexture(1, state.Lightmap, true, true);
    BindTexture(2, state.Texture2, false, false);
    BindTexture(3, state.MaskTexture, state.TerrainWeight != 0, state.TerrainWeight != 0);
    BindTexture(4, state.Emissive, false, false);
    BindTexture(5, state.EmissiveMask, false, false);
    BindTexture(6, state.Cube, true, true);
    BindTexture(7, state.CubeMask, false, false);
    BindTexture(8, state.Gradient, true, true);
    BindTexture(9, state.EnvTexture, false, false);
    BindTexture(10, state.Detail, false, false);
    BindTexture(11, state.Opacity, false, false);
    BindTexture(12, state.DiffuseEnv, true, true);
    BindTexture(13, state.Bump, false, false);
    BindTexture(14, state.SpecEnv, true, true);
    BindTexture(15, state.SpecMask, false, false);


    // each stream is a kept buffer or a refilled one; gl takes an attribute's offset into the buffer bound when it is set
    GLuint Streams[MaxStreams] = {};
    for (int i = 0; i < geometry.NumStreams; i++)
    {
        const Stream& From = geometry.Streams[i];
        if (From.Buffer)
            Streams[i] = static_cast<FBuffer*>(From.Buffer)->Id;
        else if (From.Data && From.Bytes > 0)
        {
            Streams[i] = TransientBuffer();
            glBindBuffer(GL_ARRAY_BUFFER, Streams[i]);
            glBufferData(GL_ARRAY_BUFFER, From.Bytes, From.Data, GL_STREAM_DRAW);
        }
    }
    for (int a = 0; a < AttribCount; a++)
    {
        const AttribSource& From = geometry.Attribs[a];
        const GLint Location = P.Location[a];
        if (Location < 0 || From.Stream >= geometry.NumStreams || !Streams[From.Stream])
            continue;
        glBindBuffer(GL_ARRAY_BUFFER, Streams[From.Stream]);
        const GLsizei Stride = geometry.Streams[From.Stream].Stride;
        const void* Offset = reinterpret_cast<const void*>(static_cast<intptr_t>(From.Offset));
        switch (From.Type)
        {
        case AttribType::Float2: glVertexAttribPointer(Location, 2, GL_FLOAT, GL_FALSE, Stride, Offset); break;
        case AttribType::Float3: glVertexAttribPointer(Location, 3, GL_FLOAT, GL_FALSE, Stride, Offset); break;
        case AttribType::Color: glVertexAttribPointer(Location, 4, GL_UNSIGNED_BYTE, GL_TRUE, Stride, Offset); break;
        default: break;
        }
    }
    glBindBuffer(GL_ARRAY_BUFFER, 0);

    if (!geometry.IndexData)
    {
        glDrawArrays(PrimMode(geometry.Primitive), geometry.FirstVertex, Count);
        return;
    }
    const GLenum IndexType = geometry.IndexSize == 4 ? GL_UNSIGNED_INT : GL_UNSIGNED_SHORT;
    if (geometry.IndexBuffer && !geometry.BaseVertex)
    {
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, static_cast<FBuffer*>(geometry.IndexBuffer)->Id);
        glDrawElements(PrimMode(geometry.Primitive), Count, IndexType,
            reinterpret_cast<const void*>(static_cast<intptr_t>(geometry.FirstIndex * geometry.IndexSize)));
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
        return;
    }
    if (!geometry.BaseVertex)
    {
        glDrawElements(PrimMode(geometry.Primitive), Count, IndexType, geometry.IndexData);
        return;
    }
    // vitaGL's base vertex draw is broken, so the base goes into a copy of the indices
    static std::vector<uint32_t> Based;
    Based.resize(Count);
    for (int i = 0; i < Count; i++)
    {
        uint32_t Value = 0;
        memcpy(&Value, static_cast<const uint8_t*>(geometry.IndexData) + i * geometry.IndexSize, geometry.IndexSize);
        Based[i] = Value + geometry.BaseVertex;
    }
    glDrawElements(PrimMode(geometry.Primitive), Count, GL_UNSIGNED_INT, Based.data());
}

// occlusion queries make the cpu wait on the gpu and are not emulated by vita3k, so nothing is counted and everything
// is seen; the engine draws what its own visibility leaves
void port::gfx::BeginQuery(int slot) {}
void port::gfx::EndQuery() {}

bool port::gfx::QueryResult(int slot, unsigned& samples)
{
    samples = 0xffffffu;
    return true;
}

void port::gfx::EndFrame(bool show)
{
    if (GOpen && show)
        vglSwapBuffers(GL_FALSE);
}


