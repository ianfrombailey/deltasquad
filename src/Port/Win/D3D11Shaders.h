// the HLSL for D3D11Gfx.cpp. a port of the Metal shader in Mac/MetalGfx.mm, line for line where it can be: the same
// uniforms in the same order, the same fixed function vertex work, the same fragment combiner.
#pragma once

namespace port::gfx::d3d11 {

// matrices arrive as the engine's row vectors, so they are row_major and multiplied from the left by the vertex
const char* const SceneShaderSource = R"HLSL(
struct VOut
{
    float4 pos : SV_Position;
    float4 color : COLOR0;
    float2 uv : TEXCOORD0;
    float2 uv2 : TEXCOORD1;
    float2 uvB : TEXCOORD2;
    float2 uvM : TEXCOORD3;
    float2 uvE : TEXCOORD4;
    float2 uvEM : TEXCOORD5;
    float2 uvCM : TEXCOORD6;
    float3 refl : TEXCOORD7;
    float viewW : TEXCOORD8;
    float3 proj : TEXCOORD9;
    float2 grad : TEXCOORD10;
    float atten : TEXCOORD11;
    float2 uvD : TEXCOORD12;
    float2 uvO : TEXCOORD13;
    float3 env : TEXCOORD14;
    float2 uvBump : TEXCOORD15;
    float3 senv : TEXCOORD16;
    float2 uvSM : TEXCOORD17;
#if VELOCITY
    float4 vcur : TEXCOORD18;   // clip position now, and in the frame before: without the temporal jitter
    float4 vprev : TEXCOORD19;
    float4 vinfo : TEXCOORD20;   // x: one for a blended draw, which writes how strongly it covers the pixel instead of a vector
#endif
};

cbuffer VUB : register(b0)
{
    row_major float4x4 um;
    float4 utint;
    float4 uvU; float4 uvV;
    float4 bU; float4 bV;
    float4 mU; float4 mV;
    float4 eU; float4 eV;
    float4 emU; float4 emV;
    float4 cmU; float4 cmV;
    float4 dU; float4 dV;
    float4 oU; float4 oV;
    float4 bmU; float4 bmV;
    float4 smU; float4 smV;
    row_major float4x4 vcm;   // the motion vectors' matrices: local to clip now and in the frame before
    row_major float4x4 vpm;
    float4 vparam;            // x: this draw is blended, so it writes the reactive mask
};

// flags0: colour source, lit, static add, lights. flags1: terrain, projector mode, projector fade, cube reflection.
// flags2: cube, diffuse, specular and coordinate generators. flags3: coordinates to reflection, uv split.
cbuffer WUB : register(b1)
{
    row_major float4x4 l2w;
    row_major float4x4 l2c;
    row_major float4x4 c2w;
    float4 eye;
    float4 gcolor;
    float4 amb;
    int4 flags0;
    int4 flags1;
    int4 flags2;
    int4 flags3;
    float4 wterrain[2];
    float4 wproj[6];
    float4 wgen[16];
    float4 wenvuv[2];
    float4 wlights[80];
};

// where each input sits: x type (0 none, 1 float2, 2 float3, 3 bgra bytes), y stream, z offset, w stride
cbuffer ADB : register(b2)
{
    int4 ad[8];
};

Buffer<uint> s0 : register(t0);
Buffer<uint> s1 : register(t1);
Buffer<uint> s2 : register(t2);
Buffer<uint> s3 : register(t3);
Buffer<uint> s4 : register(t4);
Buffer<uint> s5 : register(t5);
Buffer<uint> s6 : register(t6);
Buffer<uint> s7 : register(t7);

uint fetchU(int4 a, uint vid, uint k)
{
    uint idx = (vid * (uint)a.w + (uint)a.z) / 4u + k;
    if (a.y == 1) return s1.Load(idx);
    if (a.y == 2) return s2.Load(idx);
    if (a.y == 3) return s3.Load(idx);
    if (a.y == 4) return s4.Load(idx);
    if (a.y == 5) return s5.Load(idx);
    if (a.y == 6) return s6.Load(idx);
    if (a.y == 7) return s7.Load(idx);
    return s0.Load(idx);
}
float2 fetchF2(int4 a, uint vid) { return float2(asfloat(fetchU(a, vid, 0)), asfloat(fetchU(a, vid, 1))); }
float3 fetchF3(int4 a, uint vid) { return float3(asfloat(fetchU(a, vid, 0)), asfloat(fetchU(a, vid, 1)), asfloat(fetchU(a, vid, 2))); }
// d3d's bgra bytes, as (r, g, b, a)
float4 fetchBGRA(int4 a, uint vid)
{
    uint x = fetchU(a, vid, 0);
    return float4((float)((x >> 16) & 255u), (float)((x >> 8) & 255u), (float)(x & 255u), (float)(x >> 24)) / 255.0;
}

float3 safeNormal(float3 v)
{
    float l = dot(v, v);
    return l < 1e-8 ? float3(0, 0, 0) : v * rsqrt(l);
}

// a generated env vector: flags (normal, world, sphere), then the matrix's columns
float3 genv(int i, float3 n, float3 r)
{
    float4 f = wgen[i * 4];
    float3 v = lerp(r, n, f.x);
    v = lerp(v, mul(float4(v, 0.0), c2w).xyz, f.y);
    v = float3(dot(v, wgen[i * 4 + 1].xyz), dot(v, wgen[i * 4 + 2].xyz), dot(v, wgen[i * 4 + 3].xyz));
    return lerp(v, float3(0.5 * v.x + 0.5, 0.5 - 0.5 * v.y, 0.0), f.z);
}

VOut VSMain(uint vid : SV_VertexID)
{
    float4 local = float4((ad[0].x != 0) ? fetchF3(ad[0], vid) : float3(0, 0, 0), 1.0);
    float4 normal = float4((ad[1].x != 0) ? fetchF3(ad[1], vid) : float3(0, 0, 1), 0.0);
    VOut o;
    o.pos = mul(local, um);
#if VELOCITY
    float4 plocal = (ad[7].x != 0) ? float4(fetchF3(ad[7], vid), 1.0) : local;
    o.vcur = mul(local, vcm);
    o.vinfo = vparam;
    o.vprev = mul(plocal, vpm);
#endif

    float4 c = float4(1, 1, 1, 1);
    if (flags0.x == 1 && ad[2].x != 0)
        c = fetchBGRA(ad[2], vid);
    else if (flags0.x == 2 && ad[3].x != 0)
        c = float4(fetchBGRA(ad[3], vid).rgb, 1.0);
    else if (flags0.x == 3)
        c = gcolor;
    else if (flags0.x == 4 && ad[3].x != 0)
        c = fetchBGRA(ad[3], vid);
    if (flags0.y != 0)
    {
        float3 wpos = mul(local, l2w).xyz;
        float3 wn = safeNormal(mul(normal, l2w).xyz);
        float3 sum = amb.rgb;
        if (flags0.z != 0)
            sum += c.rgb;
        for (int i = 0; i < flags0.w; i++)
        {
            float4 lp = wlights[i * 5];
            float4 ld = wlights[i * 5 + 1];
            float4 ls = wlights[i * 5 + 2];
            float4 lc = wlights[i * 5 + 3];
            float4 la = wlights[i * 5 + 4];
            float a = 0.0;
            if (lp.w == 2.0)
                a = max(0.0, -dot(ld.xyz, wn)) * 1.75;
            else if (lp.w != 0.0)
            {
                float3 l = lp.xyz - wpos;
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
        c.rgb = min(sum, float3(1, 1, 1));
    }
    o.color = c * utint;

    float2 uv = (ad[4].x != 0) ? fetchF2(ad[4], vid) : float2(0, 0);
    float2 uv2 = (ad[5].x != 0) ? fetchF2(ad[5], vid) : float2(0, 0);
    if (flags1.x != 0)
    {
        uv2 = uv;
        uv = float2(dot(local, wterrain[0]), dot(local, wterrain[1]));
    }
    float3 proj = float3(0, 0, 0);
    float2 grad = float2(0, 0);
    float atten = 1.0;
    if (flags1.y == 1 && ad[6].x != 0)
    {
        proj = fetchF3(ad[6], vid);
        uv = uv2;
    }
    else if (flags1.y == 2)
    {
        proj = float3(dot(local, wproj[0]), dot(local, wproj[1]), dot(local, wproj[2]));
        grad = float2(dot(local, wproj[3]), dot(local, wproj[4]));
        if (flags1.z != 0)
            atten = max(0.0, -dot(safeNormal(mul(normal, l2w).xyz), wproj[5].xyz));
    }
    float3 cpos = mul(local, l2c).xyz;
    float3 cn = safeNormal(mul(normal, l2c).xyz);
    float3 inc = safeNormal(cpos);
    float3 crefl = inc - cn * (2.0 * dot(inc, cn));
    float3 refl = float3(0, 0, 0);
    if (flags1.w != 0)
    {
        if (flags2.x != 0)
            refl = genv(0, cn, crefl);
        else
        {
            float3 tv = safeNormal(mul(local, l2w).xyz - eye.xyz);
            float3 wn = safeNormal(mul(normal, l2w).xyz);
            refl = tv - wn * (2.0 * dot(tv, wn));
        }
    }
    o.env = flags2.y != 0 ? genv(1, cn, crefl) : float3(0.5, 0.5, 0.0);
    o.senv = flags2.z != 0 ? genv(2, cn, crefl) : float3(0.5, 0.5, 0.0);
    if (flags2.w != 0)
    {
        float2 st = genv(3, cn, crefl).xy;
        if (flags3.x != 0)
            refl = float3(wenvuv[0].x * st.x + wenvuv[0].z * st.y + wenvuv[1].x, wenvuv[0].y * st.x + wenvuv[0].w * st.y + wenvuv[1].y, 0.0);
        else
            uv = st;
    }

    float3 t = float3(uv, 1.0);
    float3 tBase = flags3.y == 1 ? float3(uv2, 1.0) : t;
    float3 tSecond = flags3.y == 2 ? float3(uv2, 1.0) : t;
    o.uv = float2(dot(tBase, uvU.xyz), dot(tBase, uvV.xyz));
    o.uvB = float2(dot(tSecond, bU.xyz), dot(tSecond, bV.xyz));
    o.uvM = float2(dot(t, mU.xyz), dot(t, mV.xyz));
    o.uvE = float2(dot(t, eU.xyz), dot(t, eV.xyz));
    o.uvEM = float2(dot(t, emU.xyz), dot(t, emV.xyz));
    o.uvCM = float2(dot(t, cmU.xyz), dot(t, cmV.xyz));
    o.uvD = float2(dot(t, dU.xyz), dot(t, dV.xyz));
    o.uvO = float2(dot(t, oU.xyz), dot(t, oV.xyz));
    o.uvBump = float2(dot(t, bmU.xyz), dot(t, bmV.xyz));
    o.uvSM = float2(dot(t, smU.xyz), dot(t, smV.xyz));
    o.refl = refl;
    o.viewW = o.pos.w;
    o.uv2 = uv2;
    // modifiers apply before the per pixel divide, so they scale the homogeneous coordinate
    o.proj = float3(dot(proj, uvU.xyz), dot(proj, uvV.xyz), proj.z);
    o.grad = grad;
    o.atten = atten;
    return o;
}

cbuffer FUB : register(b0)
{
    float alphaRef; int hasTex; int hasLightmap; int modulate2x; int combineOp; int alphaOp; int invertMask; int hasMask; float combineScale;
    float fogStart; float fogEnd; int useFog; float4 fogColor; int hasEmissive; int hasEmissiveMask; int hasCube; int hasCubeMask; int projFB; int projBase; int hasGradient; int hasBase; int hasEnv; int terrainWeight; int hasDetail; int hasOpacity; int ignoreTexAlpha; int maskSource; float maskConstant; int particleMode;
    int hasDEnv; int dEnvCube; int dEnvOp; int hasBump; float bumpScale; int bumpLuma; float lumaScale; float lumaOffset;
    int hasSEnv; int sEnvCube; int sOp; float sBumpScale; float sLumaScale; float sLumaOffset; int hasSMask; int sMaskFromBase; int hasEmissiveColor; float emissiveR; float emissiveG; float emissiveB; int maskEmission;
};

Texture2D T0 : register(t0);
Texture2D T1 : register(t1);
Texture2D T2 : register(t2);
Texture2D T3 : register(t3);
Texture2D T4 : register(t4);
Texture2D T5 : register(t5);
TextureCube T6 : register(t6);
Texture2D T7 : register(t7);
Texture2D T8 : register(t8);
Texture2D T9 : register(t9);
Texture2D T10 : register(t10);
Texture2D T11 : register(t11);
Texture2D T12 : register(t12);
TextureCube T13 : register(t13);
Texture2D T14 : register(t14);
Texture2D T15 : register(t15);
TextureCube T16 : register(t16);
Texture2D T17 : register(t17);
SamplerState sp0 : register(s0);
SamplerState sp1 : register(s1);
SamplerState sp2 : register(s2);
SamplerState sp3 : register(s3);
SamplerState sp4 : register(s4);
SamplerState sp5 : register(s5);
SamplerState sp6 : register(s6);
SamplerState sp7 : register(s7);
SamplerState sp8 : register(s8);
SamplerState sp9 : register(s9);
SamplerState sp10 : register(s10);
SamplerState sp11 : register(s11);
SamplerState sp12 : register(s12);
SamplerState sp13 : register(s13);
SamplerState sp14 : register(s14);

float fogFactor(float viewW)
{
    return clamp((fogEnd - viewW) / max(fogEnd - fogStart, 0.001), 0.0, 1.0);
}

float4 PSBody(VOut i)
{
    if (projFB >= 0)
    {
        float4 p = T0.Sample(sp0, i.proj.xy / i.proj.z);
        float3 rgb = p.rgb;
        float alpha = p.a;
        if (hasBase != 0)
        {
            float4 b = T2.Sample(sp2, i.uvB);
            if (projBase == 1)
                rgb = p.rgb * b.rgb * 2.0;
            else if (projBase == 2)
                rgb = lerp(b.rgb, p.rgb, p.a);
            else if (projBase == 4)
                rgb = p.rgb * b.rgb * 4.0;
        }
        float3 fade = i.atten.xxx * i.color.rgb;
        float fadeAlpha = i.atten * i.color.a;
        int stages = 1;
        if (hasGradient != 0)
        {
            float4 g = T8.Sample(sp8, i.grad);
            fade *= g.rgb;
            fadeAlpha *= g.a;
            stages = 2;
        }
        if (projFB == 2)
            alpha *= fadeAlpha;
        else if (projFB == 3)
            rgb *= fade;
        else if (projFB == 4)
        {
            rgb *= fade * (float)stages * 2.0;
            alpha *= fadeAlpha;
        }
        else
            rgb = lerp(float3(0.5, 0.5, 0.5), rgb, fade);
        float4 result = float4(rgb, alpha);
        if (useFog != 0)
            result.rgb = lerp(fogColor.rgb, result.rgb, fogFactor(i.viewW));
        if (alphaRef >= 0.0 && result.a < alphaRef)
            discard;
        return result;
    }
    float4 c = i.color;
    float baseAlpha = 1.0;
    float emission = 0.0;
    float3 unlit = float3(0, 0, 0);
    if (hasTex != 0)
    {
        float4 a = T0.Sample(sp0, i.uv);
        baseAlpha = a.a;
        if (combineOp >= 0)
        {
            float4 b = T2.Sample(sp2, i.uvB);
            float4 m = i.color;
            if (maskSource == 2)
                m = (float4)maskConstant;
            else if (maskSource == 3)
                m = a;
            else if (maskSource == 0)
            {
                m = hasMask != 0 ? T3.Sample(sp3, i.uvM) : float4(1, 1, 1, 1);
                if (invertMask != 0)
                    m = 1.0 - m;
            }
            float3 rgb = a.rgb;
            if (combineOp == 1) rgb = b.rgb;
            else if (combineOp == 2) rgb = a.rgb * b.rgb;
            else if (combineOp == 3) rgb = a.rgb + b.rgb;
            // CO_Subtract takes the first material from the second: the console screens (an orange screen in Material2,
            // scrolling scanlines in Material1) came out black the other way round
            else if (combineOp == 4) rgb = b.rgb - a.rgb;
            else if (combineOp == 5) rgb = lerp(a.rgb, b.rgb, m.a);
            else if (combineOp == 6) rgb = a.rgb + b.rgb * m.a;
            else if (combineOp == 7) rgb = m.rgb;
            float alpha = m.a;
            if (alphaOp == 1) alpha = a.a * b.a;
            else if (alphaOp == 2) alpha = a.a + b.a;
            else if (alphaOp == 3) alpha = a.a;
            else if (alphaOp == 4) alpha = b.a;
            else if (alphaOp == 5) alpha = lerp(a.a, b.a, m.a);
            a = float4(rgb * combineScale, alpha);
            emission = m.a;
            unlit = a.rgb * utint.rgb;
        }
        if (particleMode == 2)
        {
            a = lerp(a, T0.Sample(sp0, i.uv2), i.color.a);
            c.a = 1.0;
        }
        else if (particleMode == 1)
        {
            a.rgb = lerp(i.color.rgb, a.rgb, i.color.a);
            c.rgb = float3(1, 1, 1);
        }
        if (hasOpacity != 0)
            a.a = T11.Sample(sp11, i.uvO).a;
        else if (ignoreTexAlpha != 0)
            a.a = 1.0;
        c *= a;
    }
    if (terrainWeight != 0 && hasMask != 0)
    {
        float w = T3.Sample(sp3, i.uv2).a;
        if (terrainWeight == 1)
            c.rgb *= w;
        else
            c.a *= w;
    }
    if (hasLightmap != 0)
        c.rgb *= T1.Sample(sp1, i.uv2).rgb;
    if (modulate2x != 0)
        c.rgb *= 2.0;
    if (maskEmission != 0)
        c.rgb = lerp(c.rgb, unlit, emission);
    if (hasDEnv != 0)
    {
        // a bump map moves the env map's coordinates by its signed (du, dv) and scales it by its luminance
        float4 b = hasBump != 0 ? T14.Sample(sp14, i.uvBump) : float4(0, 0, 0, 1);
        float3 e = dEnvCube != 0 ? T13.Sample(sp13, i.env).rgb : T12.Sample(sp12, i.env.xy + b.rg * bumpScale).rgb;
        if (bumpLuma != 0)
            e *= saturate(b.a * lumaScale + lumaOffset);
        c.rgb = dEnvOp == 1 ? c.rgb + e : c.rgb * e * 2.0;
    }
    if (hasSEnv != 0)
    {
        float4 b = hasBump != 0 ? T14.Sample(sp14, i.uvBump) : float4(0, 0, 0, 1);
        float3 e = sEnvCube != 0 ? T16.Sample(sp13, i.senv).rgb : T15.Sample(sp12, i.senv.xy + b.rg * sBumpScale).rgb;
        if (hasBump != 0)
            e *= saturate(b.a * sLumaScale + sLumaOffset);
        if (sOp == 0)
            c.rgb += e * i.color.rgb;
        else if (sOp == 1)
            c.rgb += e;
        else
            c.rgb += e * (sMaskFromBase != 0 ? baseAlpha : (hasSMask != 0 ? T17.Sample(sp14, i.uvSM).a : 1.0));
    }
    if (hasDetail != 0)
        c.rgb = saturate(c.rgb * T10.Sample(sp10, i.uvD).rgb * 2.0);
    if (hasEmissive != 0)
    {
        float amount = hasEmissiveMask != 0 ? T5.Sample(sp5, i.uvEM).a : 1.0;
        c.rgb = lerp(c.rgb, T4.Sample(sp4, i.uvE).rgb, amount);
    }
    if (hasEmissiveColor != 0)
        c.rgb = float3(emissiveR, emissiveG, emissiveB);
    if (hasCube != 0)
        c.rgb += T6.Sample(sp6, i.refl).rgb * (hasCubeMask != 0 ? T7.Sample(sp7, i.uvCM).a : 1.0);
    if (hasEnv != 0)
        c.rgb += T9.Sample(sp9, i.refl.xy).rgb * (hasCubeMask != 0 ? T7.Sample(sp7, i.uvCM).a : 1.0);
    if (useFog != 0)
        c.rgb = lerp(fogColor.rgb, c.rgb, fogFactor(i.viewW));
    if (alphaRef >= 0.0 && c.a < alphaRef)
        discard;
    return c;
}

float4 PSMain(VOut i) : SV_Target
{
    return PSBody(i);
}

#if VELOCITY
// where this pixel's surface point was in the frame before, minus where it is, as a fraction of the image (uv, y down), both without
// the temporal jitter. a point behind the camera in either frame has no usable position and does not move.
float2 velocityOf(float4 cur, float4 prev)
{
    if (cur.w <= 1e-5 || prev.w <= 1e-5)
        return float2(0.0, 0.0);
    float2 d = prev.xy / prev.w - cur.xy / cur.w;
    return float2(d.x * 0.5, -d.y * 0.5);
}

struct POutVel
{
    float4 color : SV_Target0;
    float4 vel : SV_Target1;   // the vector, how strongly a blended draw covers the pixel, and one where a vector was written
};

POutVel PSMainVel(VOut i)
{
    POutVel o;
    o.color = PSBody(i);
    o.vel = float4(velocityOf(i.vcur, i.vprev), i.vinfo.x * saturate(o.color.a), 1.0);
    return o;
}
#endif
)HLSL";

// the game image onto the window: one triangle that covers the viewport
const char* const BlitShaderSource = R"HLSL(
struct BOut { float4 pos : SV_Position; float2 uv : TEXCOORD0; };
Texture2D src : register(t0);
SamplerState smp : register(s0);
// x: 1 when the window shows hdr (scRGB, where 1.0 is 80 nits), else 0. y: the paper white in units of 80 nits.
// z: the peak brightness as a multiple of the paper white.
cbuffer BlitParams : register(b0)
{
    float4 hdr;
};
float3 SrgbToLinear(float3 c)
{
    return lerp(c / 12.92, pow((c + 0.055) / 1.055, 2.4), step(0.04045, c));
}
// the image can hold more than white (hdr output draws the game into 16 bit float targets, where bright lighting and
// additive effects pass 1.0). 1.0 stays the paper white; above it the light is squeezed smoothly toward the display's
// peak, with the same slope at 1.0 so there is no visible knee.
float3 Shoulder(float3 c)
{
    c = max(c, 0.0);
    float m = max(c.r, max(c.g, c.b));
    if (m <= 1.0)
        return c;
    float p = max(hdr.z, 1.001);
    float o = 1.0 + (p - 1.0) * (1.0 - exp(-(m - 1.0) / (p - 1.0)));
    return c * (o / m);
}
BOut BlitVS(uint id : SV_VertexID)
{
    BOut o;
    float2 p = float2((float)((id << 1) & 2u), (float)(id & 2u));
    o.pos = float4(p * float2(2.0, -2.0) + float2(-1.0, 1.0), 0.0, 1.0);
    o.uv = p;
    return o;
}
float4 BlitPS(BOut i) : SV_Target
{
    float3 f = max(src.Sample(smp, i.uv).rgb, 0.0);
    // brightness: hdr.w is one over the client's gamma
    f = pow(f, hdr.w);
    if (hdr.x < 0.5)
        return float4(f, 1.0);
    return float4(Shoulder(SrgbToLinear(f)) * hdr.y, 1.0);
}
)HLSL";

}
