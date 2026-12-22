#pragma once

#include <string>

// turns a material's vs.1.x and ps.1.x text into HLSL (shader model 5) source with the entry points vsmain and fsmain.
// false means a program uses something not handled. Macros holds the {NAME} blocks the vertex text pulls in; bit n of
// CubeStages marks stage n as a cubemap.
//
// the vertex stage reads its input rows from Buffer<uint> t8 (four floats per register, inputCount registers a vertex)
// and its constants from b0: 96 float4, then int inputCount, int inputBase (in words), float2 halfPixel. the pixel stage
// reads b1: 8 float4, then float4 (alpha reference in x), int4 (render target stages) and float4 (texbem scales); the
// textures are t0 to t3 with samplers s0 to s3.
//
// with Vulkan set the resources get `[[vk::binding(n, 0)]]` attributes instead of registers, for glslang's HLSL front end:
// vertex constants 0, pixel constants 1, the input words (a Buffer<uint>) 2, textures 3 to 6, samplers 7 to 10.
bool TranslateHardwareShaderHlsl(const std::string& VertexText, const std::string& PixelText, const std::string& Macros, unsigned CubeStages, std::string& OutSource, bool Vulkan = false, bool Velocity = false);
