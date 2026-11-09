#pragma once

#include <string>

// turns a material's vs.1.x and ps.1.x text into metal source. false means a program uses something not handled.
bool TranslateHardwareShader(const std::string& VertexText, const std::string& PixelText, std::string& OutSource);
