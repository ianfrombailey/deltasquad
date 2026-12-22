// the HLSL for VulkanGfx.cpp's scene draws: D3D11Shaders.h's SceneShaderSource with the changes Vulkan (through shaderc's HLSL front
// end) needs, and nothing else. the fixed function vertex work and the fragment combiner are the same, line for line.
//   - the engine's row vector matrices are four float4 rows and `vmul`, not row_major float4x4 and mul
//   - the vertex outputs are packed into float4s (11 interpolants instead of 19), since Vulkan only promises 16 locations of room
//   - each resource has a [[vk::binding]] in one descriptor set: uniforms 0 to 3 (vertex 0 to 2, pixel 3), the eight vertex stream
//     texel buffers 4 to 11, the pixel stage's 18 textures 12 to 29 and its 15 samplers 30 to 44
//   - with VELOCITY defined (the source is compiled twice, see VulkanGfx.cpp) the vertex stage also hands the pixel stage this vertex's
//     clip position with and without last frame's transform, and PSMainVel writes where the surface point moved to as a second output
// the blit and post passes are taken from the D3D11 sources at run time (see VulkanGfx.cpp).
#pragma once

namespace port::gfx::vulkan {

const char* const SceneShaderSource = R"HLSL(
// row vector times a matrix given as four rows (the engine's matrices are row vectors)
float4 vmul(float4 v, float4 r0, float4 r1, float4 r2, float4 r3)
{
    return v.x * r0 + v.y * r1 + v.z * r2 + v.w * r3;
}

struct VOut
{
    float4 pos : SV_Position;
    float4 color : TEXCOORD0;
    float4 p1 : TEXCOORD1;  // uv, uv2
    float4 p2 : TEXCOORD2;  // uvB, uvM
    float4 p3 : TEXCOORD3;  // uvE, uvEM
    float4 p4 : TEXCOORD4;  // uvCM, uvD
    float4 p5 : TEXCOORD5;  // uvO, uvBump
    float4 p6 : TEXCOORD6;  // uvSM, grad
    float4 p7 : TEXCOORD7;  // refl, viewW
    float4 p8 : TEXCOORD8;  // proj, atten
    float3 env : TEXCOORD9;
    float3 senv : TEXCOORD10;
#if VELOCITY
    float4 vcur : TEXCOORD11;   // clip position now, and in the frame before: without the temporal jitter
    float4 vprev : TEXCOORD12;
    float4 vinfo : TEXCOORD13;   // x: one for a blended draw, which writes how strongly it covers the pixel instead of a vector
#endif
};

[[vk::binding(0, 0)]] cbuffer VUB
{
    float4 um[4];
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
    float4 vcm[4];   // the motion vectors' matrices: local to clip now and in the frame before, as the engine has them
    float4 vpm[4];
    float4 vparam;   // x: this draw is blended, so it writes the reactive mask
};

// flags0: colour source, lit, static add, lights. flags1: terrain, projector mode, projector fade, cube reflection.
// flags2: cube, diffuse, specular and coordinate generators. flags3: coordinates to reflection, uv split.
[[vk::binding(1, 0)]] cbuffer WUB
{
    float4 l2w[4];
    float4 l2c[4];
    float4 c2w[4];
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
[[vk::binding(2, 0)]] cbuffer ADB
{
    int4 ad[8];   // the eighth is last frame's position, for a mesh that moves its own vertices
};

[[vk::binding(4, 0)]] Buffer<uint> s0;
[[vk::binding(5, 0)]] Buffer<uint> s1;
[[vk::binding(6, 0)]] Buffer<uint> s2;
[[vk::binding(7, 0)]] Buffer<uint> s3;
[[vk::binding(8, 0)]] Buffer<uint> s4;
[[vk::binding(9, 0)]] Buffer<uint> s5;
[[vk::binding(10, 0)]] Buffer<uint> s6;
[[vk::binding(11, 0)]] Buffer<uint> s7;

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
    v = lerp(v, vmul(float4(v, 0.0), c2w[0], c2w[1], c2w[2], c2w[3]).xyz, f.y);
    v = float3(dot(v, wgen[i * 4 + 1].xyz), dot(v, wgen[i * 4 + 2].xyz), dot(v, wgen[i * 4 + 3].xyz));
    return lerp(v, float3(0.5 * v.x + 0.5, 0.5 - 0.5 * v.y, 0.0), f.z);
}

VOut VSMain(uint vid : SV_VertexID)
{
    float4 local = float4((ad[0].x != 0) ? fetchF3(ad[0], vid) : float3(0, 0, 0), 1.0);
    float4 normal = float4((ad[1].x != 0) ? fetchF3(ad[1], vid) : float3(0, 0, 1), 0.0);
    VOut o;
    o.pos = vmul(local, um[0], um[1], um[2], um[3]);
#if VELOCITY
    float4 plocal = (ad[7].x != 0) ? float4(fetchF3(ad[7], vid), 1.0) : local;
    o.vcur = vmul(local, vcm[0], vcm[1], vcm[2], vcm[3]);
    o.vinfo = vparam;
    o.vprev = vmul(plocal, vpm[0], vpm[1], vpm[2], vpm[3]);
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
        float3 wpos = vmul(local, l2w[0], l2w[1], l2w[2], l2w[3]).xyz;
        float3 wn = safeNormal(vmul(normal, l2w[0], l2w[1], l2w[2], l2w[3]).xyz);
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
            atten = max(0.0, -dot(safeNormal(vmul(normal, l2w[0], l2w[1], l2w[2], l2w[3]).xyz), wproj[5].xyz));
    }
    float3 cpos = vmul(local, l2c[0], l2c[1], l2c[2], l2c[3]).xyz;
    float3 cn = safeNormal(vmul(normal, l2c[0], l2c[1], l2c[2], l2c[3]).xyz);
    float3 inc = safeNormal(cpos);
    float3 crefl = inc - cn * (2.0 * dot(inc, cn));
    float3 refl = float3(0, 0, 0);
    if (flags1.w != 0)
    {
        if (flags2.x != 0)
            refl = genv(0, cn, crefl);
        else
        {
            float3 tv = safeNormal(vmul(local, l2w[0], l2w[1], l2w[2], l2w[3]).xyz - eye.xyz);
            float3 wn = safeNormal(vmul(normal, l2w[0], l2w[1], l2w[2], l2w[3]).xyz);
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
    o.p1.xy = float2(dot(tBase, uvU.xyz), dot(tBase, uvV.xyz));
    o.p2.xy = float2(dot(tSecond, bU.xyz), dot(tSecond, bV.xyz));
    o.p2.zw = float2(dot(t, mU.xyz), dot(t, mV.xyz));
    o.p3.xy = float2(dot(t, eU.xyz), dot(t, eV.xyz));
    o.p3.zw = float2(dot(t, emU.xyz), dot(t, emV.xyz));
    o.p4.xy = float2(dot(t, cmU.xyz), dot(t, cmV.xyz));
    o.p4.zw = float2(dot(t, dU.xyz), dot(t, dV.xyz));
    o.p5.xy = float2(dot(t, oU.xyz), dot(t, oV.xyz));
    o.p5.zw = float2(dot(t, bmU.xyz), dot(t, bmV.xyz));
    o.p6.xy = float2(dot(t, smU.xyz), dot(t, smV.xyz));
    o.p7.xyz = refl;
    o.p7.w = o.pos.w;
    o.p1.zw = uv2;
    // modifiers apply before the per pixel divide, so they scale the homogeneous coordinate
    o.p8.xyz = float3(dot(proj, uvU.xyz), dot(proj, uvV.xyz), proj.z);
    o.p6.zw = grad;
    o.p8.w = atten;
    return o;
}

[[vk::binding(3, 0)]] cbuffer FUB
{
    float alphaRef; int hasTex; int hasLightmap; int modulate2x; int combineOp; int alphaOp; int invertMask; int hasMask; float combineScale;
    float fogStart; float fogEnd; int useFog; float4 fogColor; int hasEmissive; int hasEmissiveMask; int hasCube; int hasCubeMask; int projFB; int projBase; int hasGradient; int hasBase; int hasEnv; int terrainWeight; int hasDetail; int hasOpacity; int ignoreTexAlpha; int maskSource; float maskConstant; int particleMode;
    int hasDEnv; int dEnvCube; int dEnvOp; int hasBump; float bumpScale; int bumpLuma; float lumaScale; float lumaOffset;
    int hasSEnv; int sEnvCube; int sOp; float sBumpScale; float sLumaScale; float sLumaOffset; int hasSMask; int sMaskFromBase; int hasEmissiveColor; float emissiveR; float emissiveG; float emissiveB; int maskEmission;
};

[[vk::binding(12, 0)]] Texture2D T0;
[[vk::binding(13, 0)]] Texture2D T1;
[[vk::binding(14, 0)]] Texture2D T2;
[[vk::binding(15, 0)]] Texture2D T3;
[[vk::binding(16, 0)]] Texture2D T4;
[[vk::binding(17, 0)]] Texture2D T5;
[[vk::binding(18, 0)]] TextureCube T6;
[[vk::binding(19, 0)]] Texture2D T7;
[[vk::binding(20, 0)]] Texture2D T8;
[[vk::binding(21, 0)]] Texture2D T9;
[[vk::binding(22, 0)]] Texture2D T10;
[[vk::binding(23, 0)]] Texture2D T11;
[[vk::binding(24, 0)]] Texture2D T12;
[[vk::binding(25, 0)]] TextureCube T13;
[[vk::binding(26, 0)]] Texture2D T14;
[[vk::binding(27, 0)]] Texture2D T15;
[[vk::binding(28, 0)]] TextureCube T16;
[[vk::binding(29, 0)]] Texture2D T17;
[[vk::binding(30, 0)]] SamplerState sp0;
[[vk::binding(31, 0)]] SamplerState sp1;
[[vk::binding(32, 0)]] SamplerState sp2;
[[vk::binding(33, 0)]] SamplerState sp3;
[[vk::binding(34, 0)]] SamplerState sp4;
[[vk::binding(35, 0)]] SamplerState sp5;
[[vk::binding(36, 0)]] SamplerState sp6;
[[vk::binding(37, 0)]] SamplerState sp7;
[[vk::binding(38, 0)]] SamplerState sp8;
[[vk::binding(39, 0)]] SamplerState sp9;
[[vk::binding(40, 0)]] SamplerState sp10;
[[vk::binding(41, 0)]] SamplerState sp11;
[[vk::binding(42, 0)]] SamplerState sp12;
[[vk::binding(43, 0)]] SamplerState sp13;
[[vk::binding(44, 0)]] SamplerState sp14;

float fogFactor(float viewW)
{
    return clamp((fogEnd - viewW) / max(fogEnd - fogStart, 0.001), 0.0, 1.0);
}

float4 PSBody(VOut i)
{
    if (projFB >= 0)
    {
        float4 p = T0.Sample(sp0, i.p8.xy / i.p8.z);
        float3 rgb = p.rgb;
        float alpha = p.a;
        if (hasBase != 0)
        {
            float4 b = T2.Sample(sp2, i.p2.xy);
            if (projBase == 1)
                rgb = p.rgb * b.rgb * 2.0;
            else if (projBase == 2)
                rgb = lerp(b.rgb, p.rgb, p.a);
            else if (projBase == 4)
                rgb = p.rgb * b.rgb * 4.0;
        }
        float3 fade = float3(i.p8.w, i.p8.w, i.p8.w) * i.color.rgb;
        float fadeAlpha = i.p8.w * i.color.a;
        int stages = 1;
        if (hasGradient != 0)
        {
            float4 g = T8.Sample(sp8, i.p6.zw);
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
            result.rgb = lerp(fogColor.rgb, result.rgb, fogFactor(i.p7.w));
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
        float4 a = T0.Sample(sp0, i.p1.xy);
        baseAlpha = a.a;
        if (combineOp >= 0)
        {
            float4 b = T2.Sample(sp2, i.p2.xy);
            float4 m = i.color;
            if (maskSource == 2)
                m = (float4)maskConstant;
            else if (maskSource == 3)
                m = a;
            else if (maskSource == 0)
            {
                m = hasMask != 0 ? T3.Sample(sp3, i.p2.zw) : float4(1, 1, 1, 1);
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
            a = lerp(a, T0.Sample(sp0, i.p1.zw), i.color.a);
            c.a = 1.0;
        }
        else if (particleMode == 1)
        {
            a.rgb = lerp(i.color.rgb, a.rgb, i.color.a);
            c.rgb = float3(1, 1, 1);
        }
        if (hasOpacity != 0)
            a.a = T11.Sample(sp11, i.p5.xy).a;
        else if (ignoreTexAlpha != 0)
            a.a = 1.0;
        c *= a;
    }
    if (terrainWeight != 0 && hasMask != 0)
    {
        float w = T3.Sample(sp3, i.p1.zw).a;
        if (terrainWeight == 1)
            c.rgb *= w;
        else
            c.a *= w;
    }
    if (hasLightmap != 0)
        c.rgb *= T1.Sample(sp1, i.p1.zw).rgb;
    if (modulate2x != 0)
        c.rgb *= 2.0;
    if (maskEmission != 0)
        c.rgb = lerp(c.rgb, unlit, emission);
    if (hasDEnv != 0)
    {
        // a bump map moves the env map's coordinates by its signed (du, dv) and scales it by its luminance
        float4 b = hasBump != 0 ? T14.Sample(sp14, i.p5.zw) : float4(0, 0, 0, 1);
        float3 e = dEnvCube != 0 ? T13.Sample(sp13, i.env).rgb : T12.Sample(sp12, i.env.xy + b.rg * bumpScale).rgb;
        if (bumpLuma != 0)
            e *= saturate(b.a * lumaScale + lumaOffset);
        c.rgb = dEnvOp == 1 ? c.rgb + e : c.rgb * e * 2.0;
    }
    if (hasSEnv != 0)
    {
        float4 b = hasBump != 0 ? T14.Sample(sp14, i.p5.zw) : float4(0, 0, 0, 1);
        float3 e = sEnvCube != 0 ? T16.Sample(sp13, i.senv).rgb : T15.Sample(sp12, i.senv.xy + b.rg * sBumpScale).rgb;
        if (hasBump != 0)
            e *= saturate(b.a * sLumaScale + sLumaOffset);
        if (sOp == 0)
            c.rgb += e * i.color.rgb;
        else if (sOp == 1)
            c.rgb += e;
        else
            c.rgb += e * (sMaskFromBase != 0 ? baseAlpha : (hasSMask != 0 ? T17.Sample(sp14, i.p6.xy).a : 1.0));
    }
    if (hasDetail != 0)
        c.rgb = saturate(c.rgb * T10.Sample(sp10, i.p4.zw).rgb * 2.0);
    if (hasEmissive != 0)
    {
        float amount = hasEmissiveMask != 0 ? T5.Sample(sp5, i.p3.zw).a : 1.0;
        c.rgb = lerp(c.rgb, T4.Sample(sp4, i.p3.xy).rgb, amount);
    }
    if (hasEmissiveColor != 0)
        c.rgb = float3(emissiveR, emissiveG, emissiveB);
    if (hasCube != 0)
        c.rgb += T6.Sample(sp6, i.p7.xyz).rgb * (hasCubeMask != 0 ? T7.Sample(sp7, i.p4.xy).a : 1.0);
    if (hasEnv != 0)
        c.rgb += T9.Sample(sp9, i.p7.xy).rgb * (hasCubeMask != 0 ? T7.Sample(sp7, i.p4.xy).a : 1.0);
    if (useFog != 0)
        c.rgb = lerp(fogColor.rgb, c.rgb, fogFactor(i.p7.w));
    if (alphaRef >= 0.0 && c.a < alphaRef)
        discard;
    return c;
}

float4 PSMain(VOut i) : SV_Target
{
    return PSBody(i);
}

#if VELOCITY
// where this pixel's surface point was in the frame before, minus where it is, as a fraction of the image (uv, y down), both without the
// temporal jitter. a point behind the camera in either frame has no usable position and does not move.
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

}
