// the HLSL for the anti-aliasing and upscaling passes of D3D11Gfx.cpp. every pass is a pixel shader over the fullscreen triangle of
// BlitVS (D3D11Shaders.h); the entry points are compiled one by one. the game's image holds display (gamma) values, so the
// passes work on those as they are. none of this is copied from the reference implementations' lookup tables: SMAA's area
// is computed here and the edge search walks the pixels, and the FSR 1.0 passes follow AMD's published algorithm.
#pragma once

namespace port::gfx::d3d11 {

const char* const PostShaderSource = R"HLSL(
struct BOut { float4 pos : SV_Position; float2 uv : TEXCOORD0; };

Texture2D t0 : register(t0);
Texture2D t1 : register(t1);
Texture2D t2 : register(t2);
Texture2D<float> depthTex : register(t3);
SamplerState smp : register(s0);

// size: the source in pixels (xy) and one over it (zw).
// p0, p1: per pass, see each shader.
cbuffer PostParams : register(b0)
{
    float4 size;
    float4 p0;
    float4 p1;
    row_major float4x4 invViewProj;   // this frame's clip space back to the world
    row_major float4x4 prevViewProj;  // the world into last frame's clip space
};

float Luma(float3 c)
{
    return dot(min(c, 4.0), float3(0.299, 0.587, 0.114));
}

int2 ClampPx(int2 p)
{
    return clamp(p, int2(0, 0), int2(size.xy) - 1);
}

float4 LoadPx(int2 p)
{
    return t0.Load(int3(ClampPx(p), 0));
}

// ---- plain copy: the anti-aliased scene goes back into the game's image, so what is drawn over it (the hud) is left alone ----

float4 CopyPS(BOut i) : SV_Target
{
    return t0.Load(int3(int2(i.pos.xy), 0));
}

// ---- FXAA: one pass, edge direction and end search along the edge, as in FXAA 3.11's quality path ----

float4 FxaaPS(BOut i) : SV_Target
{
    float2 pos = i.uv;
    float2 rcpFrame = size.zw;
    float4 centre = t0.SampleLevel(smp, pos, 0);
    float lumaM = Luma(centre.rgb);
    float lumaS = Luma(t0.SampleLevel(smp, pos, 0, int2(0, 1)).rgb);
    float lumaE = Luma(t0.SampleLevel(smp, pos, 0, int2(1, 0)).rgb);
    float lumaN = Luma(t0.SampleLevel(smp, pos, 0, int2(0, -1)).rgb);
    float lumaW = Luma(t0.SampleLevel(smp, pos, 0, int2(-1, 0)).rgb);
    float rangeMax = max(max(lumaN, lumaW), max(lumaE, max(lumaS, lumaM)));
    float rangeMin = min(min(lumaN, lumaW), min(lumaE, min(lumaS, lumaM)));
    float range = rangeMax - rangeMin;
    if (range < max(0.0312, rangeMax * 0.125))
        return centre;

    float lumaNW = Luma(t0.SampleLevel(smp, pos, 0, int2(-1, -1)).rgb);
    float lumaNE = Luma(t0.SampleLevel(smp, pos, 0, int2(1, -1)).rgb);
    float lumaSW = Luma(t0.SampleLevel(smp, pos, 0, int2(-1, 1)).rgb);
    float lumaSE = Luma(t0.SampleLevel(smp, pos, 0, int2(1, 1)).rgb);

    float lumaNS = lumaN + lumaS;
    float lumaWE = lumaW + lumaE;
    float lumaNWSW = lumaNW + lumaSW;
    float lumaNESE = lumaNE + lumaSE;
    float lumaNWNE = lumaNW + lumaNE;
    float lumaSWSE = lumaSW + lumaSE;
    float edgeHorz = abs(-2.0 * lumaW + lumaNWSW) + abs(-2.0 * lumaM + lumaNS) * 2.0 + abs(-2.0 * lumaE + lumaNESE);
    float edgeVert = abs(-2.0 * lumaN + lumaNWNE) + abs(-2.0 * lumaM + lumaWE) * 2.0 + abs(-2.0 * lumaS + lumaSWSE);
    bool horz = edgeHorz >= edgeVert;

    // the sub pixel blend: how far this pixel stands out from the average of its neighbours
    float subpixA = (lumaNS + lumaWE) * 2.0 + lumaNWSW + lumaNESE;
    float subpixB = subpixA * (1.0 / 12.0) - lumaM;

    float lumaP = horz ? lumaN : lumaW;
    float lumaQ = horz ? lumaS : lumaE;
    float lengthSign = horz ? rcpFrame.y : rcpFrame.x;
    float gradientP = lumaP - lumaM;
    float gradientQ = lumaQ - lumaM;
    float lumaPP = lumaP + lumaM;
    float lumaQQ = lumaQ + lumaM;
    bool pairP = abs(gradientP) >= abs(gradientQ);
    float gradient = max(abs(gradientP), abs(gradientQ));
    if (pairP)
        lengthSign = -lengthSign;
    float subpixC = saturate(abs(subpixB) / range);

    float2 posB = pos;
    float2 offNP = horz ? float2(rcpFrame.x, 0.0) : float2(0.0, rcpFrame.y);
    if (!horz)
        posB.x += lengthSign * 0.5;
    else
        posB.y += lengthSign * 0.5;

    float2 posN = posB - offNP;
    float2 posP = posB + offNP;
    float subpixD = -2.0 * subpixC + 3.0;
    float lumaEndN = Luma(t0.SampleLevel(smp, posN, 0).rgb);
    float subpixE = subpixC * subpixC;
    float lumaEndP = Luma(t0.SampleLevel(smp, posP, 0).rgb);
    if (!pairP)
        lumaPP = lumaQQ;
    float gradientScaled = gradient * 0.25;
    float lumaMM = lumaM - lumaPP * 0.5;
    float subpixF = subpixD * subpixE;
    bool lumaMLTZero = lumaMM < 0.0;
    lumaEndN -= lumaPP * 0.5;
    lumaEndP -= lumaPP * 0.5;
    bool doneN = abs(lumaEndN) >= gradientScaled;
    bool doneP = abs(lumaEndP) >= gradientScaled;

    const float steps[11] = { 1.0, 1.0, 1.0, 1.0, 1.5, 2.0, 2.0, 2.0, 2.0, 4.0, 8.0 };
    [unroll]
    for (int k = 0; k < 11; k++)
    {
        if (!(doneN && doneP))
        {
            if (!doneN)
            {
                posN -= offNP * steps[k];
                lumaEndN = Luma(t0.SampleLevel(smp, posN, 0).rgb) - lumaPP * 0.5;
                doneN = abs(lumaEndN) >= gradientScaled;
            }
            if (!doneP)
            {
                posP += offNP * steps[k];
                lumaEndP = Luma(t0.SampleLevel(smp, posP, 0).rgb) - lumaPP * 0.5;
                doneP = abs(lumaEndP) >= gradientScaled;
            }
        }
    }

    float dstN = horz ? pos.x - posN.x : pos.y - posN.y;
    float dstP = horz ? posP.x - pos.x : posP.y - pos.y;
    bool directionN = dstN < dstP;
    float lumaEndG = directionN ? lumaEndN : lumaEndP;
    bool goodSpan = (lumaEndG < 0.0) != lumaMLTZero;
    float spanLength = dstP + dstN;
    float dst = directionN ? dstN : dstP;
    float pixelOffset = dst * (-1.0 / max(spanLength, 1e-6)) + 0.5;
    float subpixG = subpixF * subpixF;
    float pixelOffsetGood = goodSpan ? pixelOffset : 0.0;
    float pixelOffsetSubpix = max(pixelOffsetGood, subpixG * 0.75);
    if (!horz)
        pos.x += pixelOffsetSubpix * lengthSign;
    else
        pos.y += pixelOffsetSubpix * lengthSign;
    return float4(t0.SampleLevel(smp, pos, 0).rgb, centre.a);
}

// ---- SMAA 1x style morphological AA, three passes ----
// edges (rg): r is set where pixel and left neighbour differ, g where pixel and the one above do.
// weights (rgba): r how much of the pixel above this pixel's colour mixes in... see the blend pass; stored per pixel that owns
// the edge: r = this pixel takes from the one above, g = the one above takes from this pixel, b = this pixel takes from the
// left one, a = the left one takes from this pixel.

float4 SmaaEdgesPS(BOut i) : SV_Target
{
    int2 p = int2(i.pos.xy);
    float L = Luma(LoadPx(p).rgb);
    float Ll = Luma(LoadPx(p + int2(-1, 0)).rgb);
    float Lt = Luma(LoadPx(p + int2(0, -1)).rgb);
    float2 delta = abs(L - float2(Ll, Lt));
    float2 edges = step(0.1, delta);
    if (edges.x + edges.y == 0.0)
        return float4(0.0, 0.0, 0.0, 0.0);
    float Lr = Luma(LoadPx(p + int2(1, 0)).rgb);
    float Lb = Luma(LoadPx(p + int2(0, 1)).rgb);
    float Lll = Luma(LoadPx(p + int2(-2, 0)).rgb);
    float Ltt = Luma(LoadPx(p + int2(0, -2)).rgb);
    float maxDelta = max(max(delta.x, delta.y), max(max(abs(L - Lr), abs(L - Lb)), max(abs(Ll - Lll), abs(Lt - Ltt))));
    // local contrast adaptation: a weak edge next to a strong one is dropped
    edges *= step(maxDelta, 2.0 * delta);
    return float4(edges, 0.0, 0.0);
}

float2 EdgeAt(int2 p)
{
    if (any(p < 0) || any(p >= int2(size.xy)))
        return float2(0.0, 0.0);
    return t0.Load(int3(p, 0)).rg;
}

// the area between the blending line and the pixel row's edge over [x0, x1] of a segment n pixels long. the line runs from
// the height hL at the left end to zero at the middle, and on to hR at the right end (heights are in pixels, plus toward
// the neighbour side), so a one sided end gives half a line, two ends the same way a V and opposite ways one straight line.
float SegmentArea(float x0, float x1, float n, float hL, float hR)
{
    float half_ = n * 0.5;
    float l0 = clamp(x0, 0.0, half_), l1 = clamp(x1, 0.0, half_);
    float a = hL * ((l1 - l1 * l1 / (2.0 * half_)) - (l0 - l0 * l0 / (2.0 * half_)));
    float r0 = clamp(x0, half_, n) - half_, r1 = clamp(x1, half_, n) - half_;
    a += hR * ((r1 * r1 - r0 * r0) / (2.0 * half_));
    return a;
}

#define SMAA_MAX_STEPS 32

float4 SmaaWeightsPS(BOut i) : SV_Target
{
    int2 p = int2(i.pos.xy);
    float2 e = EdgeAt(p);
    float4 w = float4(0.0, 0.0, 0.0, 0.0);
    if (e.y > 0.5)
    {
        // a horizontal edge along the top of this pixel: how far does it run each way?
        int dl = 0;
        int dr = 0;
        [loop] for (int s = 1; s <= SMAA_MAX_STEPS; s++)
        {
            if (EdgeAt(p + int2(-s, 0)).y < 0.5)
                break;
            dl = s;
        }
        [loop] for (int s2 = 1; s2 <= SMAA_MAX_STEPS; s2++)
        {
            if (EdgeAt(p + int2(s2, 0)).y < 0.5)
                break;
            dr = s2;
        }
        int2 pl = p + int2(-dl, 0);
        int2 pr = p + int2(dr, 0);
        // the vertical edges at each end decide which way the line leaves the segment
        float hL = dl >= SMAA_MAX_STEPS ? 0.0 : 0.5 * EdgeAt(pl + int2(0, -1)).x - 0.5 * EdgeAt(pl).x;
        float hR = dr >= SMAA_MAX_STEPS ? 0.0 : 0.5 * EdgeAt(pr + int2(1, -1)).x - 0.5 * EdgeAt(pr + int2(1, 0)).x;
        float n = (float)(dl + dr + 1);
        float a = SegmentArea((float)dl, (float)dl + 1.0, n, hL, hR);
        w.x = max(-a, 0.0);
        w.y = max(a, 0.0);
    }
    if (e.x > 0.5)
    {
        int du = 0;
        int dd = 0;
        [loop] for (int s3 = 1; s3 <= SMAA_MAX_STEPS; s3++)
        {
            if (EdgeAt(p + int2(0, -s3)).x < 0.5)
                break;
            du = s3;
        }
        [loop] for (int s4 = 1; s4 <= SMAA_MAX_STEPS; s4++)
        {
            if (EdgeAt(p + int2(0, s4)).x < 0.5)
                break;
            dd = s4;
        }
        int2 pt = p + int2(0, -du);
        int2 pb = p + int2(0, dd);
        float hT = du >= SMAA_MAX_STEPS ? 0.0 : 0.5 * EdgeAt(pt + int2(-1, 0)).y - 0.5 * EdgeAt(pt).y;
        float hB = dd >= SMAA_MAX_STEPS ? 0.0 : 0.5 * EdgeAt(pb + int2(-1, 1)).y - 0.5 * EdgeAt(pb + int2(0, 1)).y;
        float n = (float)(du + dd + 1);
        float a = SegmentArea((float)du, (float)du + 1.0, n, hT, hB);
        w.z = max(-a, 0.0);
        w.w = max(a, 0.0);
    }
    return w;
}

// supersampling: size is the large picture, p0.xy the size it comes down to. a tent filter a pixel and a half wide in the small
// picture, so every texel of the large one counts and the result is as smooth as a box would be without its ringing.
float4 DownPS(BOut i) : SV_Target
{
    float2 scale = size.xy / p0.xy;
    float2 centre = (floor(i.pos.xy) + 0.5) * scale;
    float2 radius = 0.75 * scale;
    int2 lo = int2(floor(centre - radius));
    int2 hi = int2(ceil(centre + radius));
    float3 sum = 0;
    float total = 0;
    for (int y = lo.y; y <= hi.y; y++)
    {
        for (int x = lo.x; x <= hi.x; x++)
        {
            float2 d = (float2(x, y) + 0.5 - centre) / radius;
            float w = max(1.0 - abs(d.x), 0.0) * max(1.0 - abs(d.y), 0.0);
            if (w > 0.0)
            {
                sum += LoadPx(int2(x, y)).rgb * w;
                total += w;
            }
        }
    }
    return float4(sum / max(total, 1e-5), 1.0);
}

float4 SmaaBlendPS(BOut i) : SV_Target
{
    int2 p = int2(i.pos.xy);
    float4 c = LoadPx(p);
    int2 last = int2(size.xy) - 1;
    float wT = t1.Load(int3(p, 0)).x;
    float wL = t1.Load(int3(p, 0)).z;
    float wB = t1.Load(int3(min(p + int2(0, 1), last), 0)).y;
    float wR = t1.Load(int3(min(p + int2(1, 0), last), 0)).w;
    if (max(max(wT, wB), max(wL, wR)) <= 1e-4)
        return c;
    // one direction only, the stronger, as SMAA does, so corners are not blended twice
    bool horizontal = max(wL, wR) > max(wT, wB);
    float wa = horizontal ? wL : wT;
    float wb = horizontal ? wR : wB;
    float4 ca = horizontal ? LoadPx(p + int2(-1, 0)) : LoadPx(p + int2(0, -1));
    float4 cb = horizontal ? LoadPx(p + int2(1, 0)) : LoadPx(p + int2(0, 1));
    float s = wa + wb;
    float norm = s > 1.0 ? 1.0 / s : 1.0;
    return c * (1.0 - s * norm) + (ca * wa + cb * wb) * norm;
}

// ---- temporal AA ----
// t0: this frame (jittered), t1: the history, depthTex: the scene's depth. p0: x 1 with a history, y 1 when the camera
// matrices are good, z the feedback at rest, w the feedback at speed.

float3 SampleCatmullRom(Texture2D tex, float2 uv, float2 texSize)
{
    float2 samplePos = uv * texSize;
    float2 texPos1 = floor(samplePos - 0.5) + 0.5;
    float2 f = samplePos - texPos1;
    float2 w0 = f * (-0.5 + f * (1.0 - 0.5 * f));
    float2 w1 = 1.0 + f * f * (-2.5 + 1.5 * f);
    float2 w2 = f * (0.5 + f * (2.0 - 1.5 * f));
    float2 w3 = f * f * (-0.5 + 0.5 * f);
    float2 w12 = w1 + w2;
    float2 offset12 = w2 / (w1 + w2);
    float2 texPos0 = (texPos1 - 1.0) / texSize;
    float2 texPos3 = (texPos1 + 2.0) / texSize;
    float2 texPos12 = (texPos1 + offset12) / texSize;
    float3 result = float3(0.0, 0.0, 0.0);
    result += tex.SampleLevel(smp, float2(texPos0.x, texPos0.y), 0).rgb * w0.x * w0.y;
    result += tex.SampleLevel(smp, float2(texPos12.x, texPos0.y), 0).rgb * w12.x * w0.y;
    result += tex.SampleLevel(smp, float2(texPos3.x, texPos0.y), 0).rgb * w3.x * w0.y;
    result += tex.SampleLevel(smp, float2(texPos0.x, texPos12.y), 0).rgb * w0.x * w12.y;
    result += tex.SampleLevel(smp, float2(texPos12.x, texPos12.y), 0).rgb * w12.x * w12.y;
    result += tex.SampleLevel(smp, float2(texPos3.x, texPos12.y), 0).rgb * w3.x * w12.y;
    result += tex.SampleLevel(smp, float2(texPos0.x, texPos3.y), 0).rgb * w0.x * w3.y;
    result += tex.SampleLevel(smp, float2(texPos12.x, texPos3.y), 0).rgb * w12.x * w3.y;
    result += tex.SampleLevel(smp, float2(texPos3.x, texPos3.y), 0).rgb * w3.x * w3.y;
    return max(result, 0.0);
}

float3 ClipToBox(float3 boxMin, float3 boxMax, float3 history)
{
    float3 centre = 0.5 * (boxMax + boxMin);
    float3 extent = 0.5 * (boxMax - boxMin) + 1e-5;
    float3 v = history - centre;
    float3 a = abs(v / extent);
    float m = max(a.x, max(a.y, a.z));
    return m > 1.0 ? centre + v / m : history;
}

float4 TaaPS(BOut i) : SV_Target
{
    int2 p = int2(i.pos.xy);
    float2 uv = (float2(p) + 0.5) * size.zw;

    float3 c0 = LoadPx(p).rgb;
    float3 sum = c0;
    float3 sum2 = c0 * c0;
    float3 bmin = c0;
    float3 bmax = c0;
    [unroll] for (int y = -1; y <= 1; y++)
    {
        [unroll] for (int x = -1; x <= 1; x++)
        {
            if (x == 0 && y == 0)
                continue;
            float3 n = min(LoadPx(p + int2(x, y)).rgb, 8.0);
            sum += n;
            sum2 += n * n;
            bmin = min(bmin, n);
            bmax = max(bmax, n);
        }
    }
    float3 mean = sum / 9.0;
    float3 sigma = sqrt(max(sum2 / 9.0 - mean * mean, 0.0));
    // the variance box, held inside the plain min and max of the neighbourhood
    float3 vmin = max(bmin, mean - 1.25 * sigma);
    float3 vmax = min(bmax, mean + 1.25 * sigma);

    float2 prevUV = uv;
    // the motion vectors (t2, p1.x set; the finished ones, see VelFixPS): where this pixel was last frame, as the longest vector of
    // the pixel and its eight neighbours so an edge follows what moves over it. Without them every pixel takes the camera's motion
    // from the depth below
    bool haveVelocity = false;
    if (p1.x > 0.5)
    {
        float2 v = float2(0.0, 0.0);
        float best = -1.0;
        [unroll] for (int vy = -1; vy <= 1; vy++)
        {
            [unroll] for (int vx = -1; vx <= 1; vx++)
            {
                float2 w = t2.Load(int3(clamp(p + int2(vx, vy), int2(0, 0), int2(size.xy) - 1), 0)).rg;
                float m = dot(w, w);
                if (m > best)
                {
                    best = m;
                    v = w;
                }
            }
        }
        if (best >= 0.0)
        {
            prevUV = uv + v;
            haveVelocity = true;
        }
    }
    if (!haveVelocity && p0.y > 0.5)
    {
        float depth = depthTex.Load(int3(p, 0));
        float2 ndc = float2(uv.x * 2.0 - 1.0, 1.0 - uv.y * 2.0);
        float4 world = mul(float4(ndc, depth, 1.0), invViewProj);
        if (abs(world.w) > 1e-8)
        {
            world /= world.w;
            float4 pc = mul(world, prevViewProj);
            if (pc.w > 1e-5)
            {
                float2 pn = pc.xy / pc.w;
                prevUV = float2(pn.x * 0.5 + 0.5, 0.5 - pn.y * 0.5);
            }
        }
    }

    float feedback = 0.0;
    if (p0.x > 0.5 && all(prevUV > 0.0) && all(prevUV < 1.0))
    {
        float speed = length((prevUV - uv) * size.xy);
        feedback = lerp(p0.z, p0.w, saturate(speed / 8.0));
        // blended effects (smoke, glass, glows) have no motion of their own: keep less of the history under them
        if (p1.x > 0.5)
            feedback *= 1.0 - 0.8 * saturate(t2.Load(int3(p, 0)).b);
        float3 history = SampleCatmullRom(t1, prevUV, size.xy);
        history = ClipToBox(vmin, vmax, history);
        // weigh by brightness, so one very bright pixel does not smear
        float wc = (1.0 - feedback) / (1.0 + Luma(c0));
        float wh = feedback / (1.0 + Luma(history));
        return float4((c0 * wc + history * wh) / max(wc + wh, 1e-5), 1.0);
    }
    return float4(c0, 1.0);
}

// the motion vectors with the holes filled. t2 is what the world wrote: rg the vector, b how strongly the pixel is covered by
// blended effects, a one where an opaque draw wrote a vector. Where none did (the sky, a hud) the vector is the camera's own
// motion, worked out from the depth, which is also the right answer behind a blended effect. p0.y: the two cameras are known.
float4 VelFixPS(BOut i) : SV_Target
{
    int2 p = int2(i.pos.xy);
    float4 v = t2.Load(int3(p, 0));
    if (v.a > 0.5)
        return float4(v.rg, v.b, 1.0);
    float2 uv = (float2(p) + 0.5) * size.zw;
    float2 vel = float2(0.0, 0.0);
    if (p0.y > 0.5)
    {
        float depth = depthTex.Load(int3(p, 0));
        float2 ndc = float2(uv.x * 2.0 - 1.0, 1.0 - uv.y * 2.0);
        float4 world = mul(float4(ndc, depth, 1.0), invViewProj);
        if (abs(world.w) > 1e-8)
        {
            world /= world.w;
            float4 pc = mul(world, prevViewProj);
            if (pc.w > 1e-5)
            {
                float2 pn = pc.xy / pc.w;
                vel = float2(pn.x * 0.5 + 0.5, 0.5 - pn.y * 0.5) - uv;
            }
        }
    }
    return float4(vel, v.b, 1.0);
}

// shows the finished vectors in place of the picture (DELTASQUAD_VELOCITY_VIEW=1): black where nothing moves, a hue for the
// direction, brightness for the length (16 pixels or more is full), and white mixed in under blended effects.
float4 VelViewPS(BOut i) : SV_Target
{
    int2 p = int2(i.pos.xy);
    float4 v = t2.Load(int3(p, 0));
    float2 px = v.rg * size.xy;
    float m = length(px);
    float a = atan2(px.y, px.x);
    float3 hue = saturate(abs(frac(a / 6.2831853 + float3(0.0, 2.0 / 3.0, 1.0 / 3.0)) * 6.0 - 3.0) - 1.0);
    float3 c = float3(0.0, 0.0, 0.0);
    if (m >= 0.25)
        c = hue * (0.25 + 0.75 * saturate(m / 8.0));
    c = lerp(c, float3(1.0, 1.0, 1.0), 0.5 * saturate(v.b));
    return float4(c, 1.0);
}

// ---- FSR 1.0: EASU upscales to the size of the target, RCAS (in FinalPS) sharpens it ----
// p0.xy: the target's size in pixels.

float3 EasuLoad(int2 p)
{
    return t0.Load(int3(ClampPx(p), 0)).rgb;
}

float EasuLuma(float3 c)
{
    return c.b * 0.5 + (c.r * 0.5 + c.g);
}

void EasuSet(inout float2 dir, inout float len, float w, float lA, float lB, float lC, float lD, float lE)
{
    float lenX = max(abs(lD - lC), abs(lC - lB));
    float dirX = lD - lB;
    dir.x += dirX * w;
    lenX = saturate(abs(dirX) * rcp(max(lenX, 1e-8)));
    lenX *= lenX;
    len += lenX * w;
    float lenY = max(abs(lE - lC), abs(lC - lA));
    float dirY = lE - lA;
    dir.y += dirY * w;
    lenY = saturate(abs(dirY) * rcp(max(lenY, 1e-8)));
    lenY *= lenY;
    len += lenY * w;
}

void EasuTap(inout float3 aC, inout float aW, float2 off, float2 dir, float2 len, float lob, float clp, float3 c)
{
    float2 v;
    v.x = (off.x * dir.x) + (off.y * dir.y);
    v.y = (off.x * (-dir.y)) + (off.y * dir.x);
    v *= len;
    float d2 = v.x * v.x + v.y * v.y;
    d2 = min(d2, clp);
    float wB = (2.0 / 5.0) * d2 - 1.0;
    float wA = lob * d2 - 1.0;
    wB *= wB;
    wA *= wA;
    wB = (25.0 / 16.0) * wB - (25.0 / 16.0 - 1.0);
    float w = wB * wA;
    aC += c * w;
    aW += w;
}

float4 EasuPS(BOut i) : SV_Target
{
    float2 ip = floor(i.pos.xy);
    float2 scale = size.xy / p0.xy;
    float2 pp = ip * scale + (0.5 * scale - 0.5);
    float2 fp = floor(pp);
    pp -= fp;
    int2 f0 = int2(fp);

    //    b c
    //  e f g h
    //  i j k l
    //    n o
    float3 b = EasuLoad(f0 + int2(0, -1));
    float3 c = EasuLoad(f0 + int2(1, -1));
    float3 e = EasuLoad(f0 + int2(-1, 0));
    float3 f = EasuLoad(f0 + int2(0, 0));
    float3 g = EasuLoad(f0 + int2(1, 0));
    float3 h = EasuLoad(f0 + int2(2, 0));
    float3 ii = EasuLoad(f0 + int2(-1, 1));
    float3 j = EasuLoad(f0 + int2(0, 1));
    float3 k = EasuLoad(f0 + int2(1, 1));
    float3 l = EasuLoad(f0 + int2(2, 1));
    float3 n = EasuLoad(f0 + int2(0, 2));
    float3 o = EasuLoad(f0 + int2(1, 2));

    float bL = EasuLuma(b), cL = EasuLuma(c), eL = EasuLuma(e), fL = EasuLuma(f), gL = EasuLuma(g), hL = EasuLuma(h);
    float iL = EasuLuma(ii), jL = EasuLuma(j), kL = EasuLuma(k), lL = EasuLuma(l), nL = EasuLuma(n), oL = EasuLuma(o);

    float2 dir = float2(0.0, 0.0);
    float len = 0.0;
    EasuSet(dir, len, (1.0 - pp.x) * (1.0 - pp.y), bL, eL, fL, gL, jL);
    EasuSet(dir, len, pp.x * (1.0 - pp.y), cL, fL, gL, hL, kL);
    EasuSet(dir, len, (1.0 - pp.x) * pp.y, fL, iL, jL, kL, nL);
    EasuSet(dir, len, pp.x * pp.y, gL, jL, kL, lL, oL);

    float2 dir2 = dir * dir;
    float dirR = dir2.x + dir2.y;
    bool zro = dirR < (1.0 / 32768.0);
    dirR = rsqrt(max(dirR, 1e-12));
    dirR = zro ? 1.0 : dirR;
    dir.x = zro ? 1.0 : dir.x;
    dir *= dirR;
    len = len * 0.5;
    len *= len;
    float stretch = (dir.x * dir.x + dir.y * dir.y) * rcp(max(abs(dir.x), abs(dir.y)));
    float2 len2 = float2(1.0 + (stretch - 1.0) * len, 1.0 - 0.5 * len);
    float lob = 0.5 + ((1.0 / 4.0 - 0.04) - 0.5) * len;
    float clp = rcp(lob);

    float3 min4 = min(min(min(f, g), j), k);
    float3 max4 = max(max(max(f, g), j), k);
    float3 aC = float3(0.0, 0.0, 0.0);
    float aW = 0.0;
    EasuTap(aC, aW, float2(0.0, -1.0) - pp, dir, len2, lob, clp, b);
    EasuTap(aC, aW, float2(1.0, -1.0) - pp, dir, len2, lob, clp, c);
    EasuTap(aC, aW, float2(-1.0, 1.0) - pp, dir, len2, lob, clp, ii);
    EasuTap(aC, aW, float2(0.0, 1.0) - pp, dir, len2, lob, clp, j);
    EasuTap(aC, aW, float2(0.0, 0.0) - pp, dir, len2, lob, clp, f);
    EasuTap(aC, aW, float2(-1.0, 0.0) - pp, dir, len2, lob, clp, e);
    EasuTap(aC, aW, float2(1.0, 1.0) - pp, dir, len2, lob, clp, k);
    EasuTap(aC, aW, float2(2.0, 1.0) - pp, dir, len2, lob, clp, l);
    EasuTap(aC, aW, float2(2.0, 0.0) - pp, dir, len2, lob, clp, h);
    EasuTap(aC, aW, float2(1.0, 0.0) - pp, dir, len2, lob, clp, g);
    EasuTap(aC, aW, float2(1.0, 2.0) - pp, dir, len2, lob, clp, o);
    EasuTap(aC, aW, float2(0.0, 2.0) - pp, dir, len2, lob, clp, n);
    float3 pix = min(max4, max(min4, aC * rcp(max(aW, 1e-8))));
    return float4(pix, 1.0);
}

// ---- the last pass: RCAS sharpening of the upscaled image, then the same output as the plain blit ----
// p0.z: RCAS strength (2 to the minus the sharpness in stops), 0 for none. p1: as the blit's hdr: x 1 when the window shows hdr,
// y the paper white in units of 80 nits, z the peak as a multiple of the paper white.

float3 SrgbToLinear(float3 c)
{
    return lerp(c / 12.92, pow((c + 0.055) / 1.055, 2.4), step(0.04045, c));
}

float3 Shoulder(float3 c)
{
    c = max(c, 0.0);
    float m = max(c.r, max(c.g, c.b));
    if (m <= 1.0)
        return c;
    float pk = max(p1.z, 1.001);
    float o = 1.0 + (pk - 1.0) * (1.0 - exp(-(m - 1.0) / (pk - 1.0)));
    return c * (o / m);
}

float4 FinalPS(BOut i) : SV_Target
{
    int2 p = int2(floor(i.uv * size.xy));
    float3 e = LoadPx(p).rgb;
    float3 pix = e;
    if (p0.z > 0.0)
    {
        float3 b = LoadPx(p + int2(0, -1)).rgb;
        float3 d = LoadPx(p + int2(-1, 0)).rgb;
        float3 f = LoadPx(p + int2(1, 0)).rgb;
        float3 h = LoadPx(p + int2(0, 1)).rgb;
        float3 mn4 = min(min(b, d), min(f, h));
        float3 mx4 = max(max(b, d), max(f, h));
        float3 hitMin = min(mn4, e) * rcp(max(4.0 * mx4, 1e-5));
        float3 hitMax = (1.0 - max(mx4, e)) * rcp(min(4.0 * mn4 - 4.0, -1e-5));
        float3 lobeRGB = max(-hitMin, hitMax);
        float lobe = max(-0.1875, min(max(lobeRGB.r, max(lobeRGB.g, lobeRGB.b)), 0.0)) * p0.z;
        float rcpL = rcp(4.0 * lobe + 1.0);
        pix = (lobe * b + lobe * d + lobe * h + lobe * f + e) * rcpL;
    }
    pix = pow(max(pix, 0.0), p1.w);
    if (p1.x < 0.5)
        return float4(pix, 1.0);
    return float4(Shoulder(SrgbToLinear(pix)) * p1.y, 1.0);
}

// ---- FSR 3.1 and FSR 4 (the Vulkan backend): the world they upscaled (t0, the size of this pass) shown wherever the hud did not draw ----
// t1 is the game's image at the render size with the hud on it, t2 a copy of it from before the hud, p0.xy the render size. a pixel
// that any of its four nearest render sized texels the hud changed shows the render sized picture, every other the upscaled world
float4 FsrComposePS(BOut i) : SV_Target
{
    int2 px = int2(i.pos.xy);
    float2 uv = (float2(px) + 0.5) * size.zw;
    int2 last = int2(p0.xy) - 1;
    int2 b = int2(floor(uv * p0.xy - 0.5));
    bool hud = false;
    [unroll] for (int y = 0; y <= 1; y++)
    {
        [unroll] for (int x = 0; x <= 1; x++)
        {
            int2 q = clamp(b + int2(x, y), int2(0, 0), last);
            float3 d = abs(t1.Load(int3(q, 0)).rgb - t2.Load(int3(q, 0)).rgb);
            hud = hud || any(d > 0.0005);
        }
    }
    if (hud)
        return t1.SampleLevel(smp, uv, 0);
    return t0.Load(int3(px, 0));
}
)HLSL";

}
