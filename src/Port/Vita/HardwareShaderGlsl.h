#pragma once

#include <string>

// turns a material's vs.1.x and ps.1.x text into a glsl vertex and fragment program. false means a program uses
// something not handled. Macros holds the {NAME} blocks the vertex text pulls in; bit n of CubeStages marks stage n
// as a cubemap. bit n of OutInputs is set when the vertex program reads input register vN.
bool TranslateHardwareShaderGlsl(const std::string& VertexText, const std::string& PixelText, const std::string& Macros, unsigned CubeStages,
    std::string& OutVertex, std::string& OutFragment, unsigned& OutInputs);
