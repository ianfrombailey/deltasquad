#include "HardwareShaderMsl.h"

#include <cctype>
#include <cstdlib>
#include <cstring>
#include <sstream>
#include <vector>

namespace {

struct FLine
{
    std::string Op;
    std::vector<std::string> Args;
};

std::string StripBlockComments(std::string Text)
{
    size_t Start;
    while ((Start = Text.find("/*")) != std::string::npos)
    {
        const size_t End = Text.find("*/", Start + 2);
        if (End == std::string::npos)
            return Text.substr(0, Start);
        Text.erase(Start, End + 2 - Start);
    }
    return Text;
}

std::vector<FLine> ParseLines(const std::string& Source)
{
    std::vector<FLine> Lines;
    std::istringstream Stream(StripBlockComments(Source));
    std::string Raw;
    while (std::getline(Stream, Raw))
    {
        for (const char* Marker : {";", "//"})
        {
            const size_t Found = Raw.find(Marker);
            if (Found != std::string::npos)
                Raw.resize(Found);
        }
        size_t Begin = 0;
        while (Begin < Raw.size() && (isspace(static_cast<unsigned char>(Raw[Begin])) || Raw[Begin] == '+'))
            Begin++;
        size_t OpEnd = Begin;
        while (OpEnd < Raw.size() && !isspace(static_cast<unsigned char>(Raw[OpEnd])))
            OpEnd++;
        if (OpEnd == Begin)
            continue;
        FLine Line;
        Line.Op = Raw.substr(Begin, OpEnd - Begin);
        std::string Arg;
        for (size_t i = OpEnd; i <= Raw.size(); i++)
        {
            const char C = i < Raw.size() ? Raw[i] : ',';
            if (C == ',')
            {
                if (!Arg.empty())
                    Line.Args.push_back(Arg);
                Arg.clear();
            }
            else if (!isspace(static_cast<unsigned char>(C)))
                Arg += static_cast<char>(tolower(static_cast<unsigned char>(C)));
        }
        Lines.push_back(Line);
    }
    return Lines;
}

bool IsNumber(const std::string& Text)
{
    if (Text.empty())
        return false;
    for (char C : Text)
    {
        if (!isdigit(static_cast<unsigned char>(C)))
            return false;
    }
    return true;
}

// a source register as a float4 expression, or empty if the register is not allowed here
std::string RegisterExpression(const std::string& Name, bool bPixel)
{
    if (Name.size() < 2 || !IsNumber(Name.substr(1)))
        return std::string();
    const int Index = atoi(Name.c_str() + 1);
    switch (Name[0])
    {
    case 'r': return Index < 12 ? "r[" + std::to_string(Index) + "]" : std::string();
    case 'c':
        if (Index >= (bPixel ? 8 : 96))
            return std::string();
        return (bPixel ? "C[" : "c[") + std::to_string(Index) + "]";
    case 'v':
        if (bPixel)
            return Index < 2 ? (Index ? std::string("i.d1") : std::string("i.d0")) : std::string();
        return Index < 16 ? "v[" + std::to_string(Index) + "]" : std::string();
    case 't': return bPixel && Index < 4 ? "t[" + std::to_string(Index) + "]" : std::string();
    default: return std::string();
    }
}

std::string SourceExpression(std::string Text, bool bPixel)
{
    bool bNegate = false, bInvert = false;
    if (Text.compare(0, 2, "1-") == 0)
    {
        bInvert = true;
        Text.erase(0, 2);
    }
    if (!Text.empty() && Text[0] == '-')
    {
        bNegate = true;
        Text.erase(0, 1);
    }

    std::string Swizzle;
    const size_t Dot = Text.find('.');
    if (Dot != std::string::npos)
    {
        Swizzle = Text.substr(Dot + 1);
        Text.resize(Dot);
    }
    if (Swizzle.size() > 4)
        return std::string();
    for (char C : Swizzle)
    {
        if (!strchr("xyzwrgba", C))
            return std::string();
    }

    bool bBias = false, bBx2 = false;
    const size_t Under = Text.find('_');
    if (Under != std::string::npos)
    {
        const std::string Modifier = Text.substr(Under + 1);
        Text.resize(Under);
        if (Modifier == "bias")
            bBias = true;
        else if (Modifier == "bx2")
            bBx2 = true;
        else
            return std::string();
    }

    std::string Result = RegisterExpression(Text, bPixel);
    if (Result.empty())
        return Result;
    if (!Swizzle.empty())
    {
        while (Swizzle.size() < 4)
            Swizzle += Swizzle.back();
        Result = "(" + Result + ")." + Swizzle;
    }
    if (bBias)
        Result = "(" + Result + " - float4(0.5))";
    if (bBx2)
        Result = "(2.0 * (" + Result + " - float4(0.5)))";
    if (bNegate)
        Result = "(-" + Result + ")";
    if (bInvert)
        Result = "(float4(1.0) - " + Result + ")";
    return Result;
}

// the destination and its write mask; the mask is empty for all four components
bool ParseDestination(const std::string& Text, bool bPixel, std::string& Name, std::string& Mask)
{
    std::string Reg = Text;
    Mask.clear();
    const size_t Dot = Reg.find('.');
    if (Dot != std::string::npos)
    {
        Mask = Reg.substr(Dot + 1);
        Reg.resize(Dot);
    }
    for (char C : Mask)
    {
        if (!strchr("xyzwrgba", C))
            return false;
    }
    if (Reg.size() >= 2 && Reg[0] == 'r' && IsNumber(Reg.substr(1)) && atoi(Reg.c_str() + 1) < 12)
    {
        Name = "r[" + Reg.substr(1) + "]";
        return true;
    }
    if (bPixel)
        return false;
    if (Reg == "opos") Name = "o.pos";
    else if (Reg == "od0") Name = "o.d0";
    else if (Reg == "od1") Name = "o.d1";
    else if (Reg == "ot0") Name = "o.t0";
    else if (Reg == "ot1") Name = "o.t1";
    else if (Reg == "ot2") Name = "o.t2";
    else if (Reg == "ot3") Name = "o.t3";
    else if (Reg == "ofog") Name = "unusedFog";
    else if (Reg == "opts") Name = "unusedPts";
    else return false;
    return true;
}

// one float4 result for a pixel or vertex arithmetic instruction
std::string InstructionExpression(const std::string& Op, const std::vector<std::string>& S, bool bPixel)
{
    const size_t N = S.size();
    if (Op == "mov" && N == 1) return S[0];
    if (Op == "add" && N == 2) return S[0] + " + " + S[1];
    if (Op == "sub" && N == 2) return S[0] + " - " + S[1];
    if (Op == "mul" && N == 2) return S[0] + " * " + S[1];
    if (Op == "mad" && N == 3) return S[0] + " * " + S[1] + " + " + S[2];
    if (Op == "dp3" && N == 2) return "float4(dot((" + S[0] + ").xyz, (" + S[1] + ").xyz))";
    if (bPixel)
    {
        if (Op == "lrp" && N == 3) return "mix(" + S[2] + ", " + S[1] + ", " + S[0] + ")";
        if (Op == "cnd" && N == 3) return "((" + S[0] + ").a > 0.5 ? " + S[1] + " : " + S[2] + ")";
        return std::string();
    }
    if (Op == "dp4" && N == 2) return "float4(dot(" + S[0] + ", " + S[1] + "))";
    if (Op == "min" && N == 2) return "min(" + S[0] + ", " + S[1] + ")";
    if (Op == "max" && N == 2) return "max(" + S[0] + ", " + S[1] + ")";
    if (Op == "rcp" && N == 1) return "float4(1.0 / (" + S[0] + ").x)";
    if (Op == "rsq" && N == 1) return "float4(1.0 / sqrt(fabs((" + S[0] + ").x)))";
    if (Op == "frc" && N == 1) return "fract(" + S[0] + ")";
    if (Op == "sge" && N == 2) return "select(float4(0.0), float4(1.0), " + S[0] + " >= " + S[1] + ")";
    if (Op == "slt" && N == 2) return "select(float4(0.0), float4(1.0), " + S[0] + " < " + S[1] + ")";
    return std::string();
}

void WriteAssignment(std::string& Body, const std::string& Name, const std::string& Mask, const std::string& Expression)
{
    if (Mask.empty())
        Body += "    " + Name + " = " + Expression + ";\n";
    else
        Body += "    " + Name + "." + Mask + " = (" + Expression + ")." + Mask + ";\n";
}

bool TranslateMatrixMacro(const FLine& Line, std::string& Body)
{
    const int Rows = Line.Op == "m3x3" || Line.Op == "m4x3" ? 3 : 4;
    const bool bThreeSource = Line.Op == "m3x3";
    if (Line.Args.size() != 3 || Line.Args[2].size() < 2 || Line.Args[2][0] != 'c' || !IsNumber(Line.Args[2].substr(1)))
        return false;
    std::string Name, Mask;
    if (!ParseDestination(Line.Args[0], false, Name, Mask) || !Mask.empty())
        return false;
    const std::string Source = SourceExpression(Line.Args[1], false);
    if (Source.empty())
        return false;
    const int First = atoi(Line.Args[2].c_str() + 1);
    if (First + Rows > 96)
        return false;
    static const char* const Components[4] = {"x", "y", "z", "w"};
    for (int Row = 0; Row < Rows; Row++)
    {
        const std::string Constant = "c[" + std::to_string(First + Row) + "]";
        const std::string Dot = bThreeSource ? "dot((" + Source + ").xyz, " + Constant + ".xyz)" : "dot(" + Source + ", " + Constant + ")";
        Body += "    " + Name + "." + Components[Row] + " = " + Dot + ";\n";
    }
    return true;
}

bool TranslateVertex(const std::string& Text, std::string& Body)
{
    bool bHeader = false;
    for (const FLine& Line : ParseLines(Text))
    {
        if (Line.Op.compare(0, 3, "vs.") == 0)
        {
            if (Line.Op.compare(0, 5, "vs.1.") != 0)
                return false;
            bHeader = true;
            continue;
        }
        if (Line.Op.find('{') != std::string::npos)
            return false;
        if (Line.Op == "m4x4" || Line.Op == "m4x3" || Line.Op == "m3x3")
        {
            if (!TranslateMatrixMacro(Line, Body))
                return false;
            continue;
        }
        if (Line.Args.size() < 2)
            return false;
        std::string Name, Mask;
        if (!ParseDestination(Line.Args[0], false, Name, Mask))
            return false;
        std::vector<std::string> Sources;
        for (size_t i = 1; i < Line.Args.size(); i++)
        {
            Sources.push_back(SourceExpression(Line.Args[i], false));
            if (Sources.back().empty())
                return false;
        }
        const std::string Expression = InstructionExpression(Line.Op, Sources, false);
        if (Expression.empty())
            return false;
        WriteAssignment(Body, Name, Mask, Expression);
    }
    return bHeader;
}

bool TranslatePixel(const std::string& Text, std::string& Body)
{
    bool bHeader = false;
    for (const FLine& Line : ParseLines(Text))
    {
        if (Line.Op.compare(0, 3, "ps.") == 0)
        {
            if (Line.Op.compare(0, 5, "ps.1.") != 0)
                return false;
            bHeader = true;
            continue;
        }
        if (Line.Op == "def")
        {
            if (Line.Args.size() != 5 || Line.Args[0].size() < 2 || Line.Args[0][0] != 'c')
                return false;
            Body += "    C[" + Line.Args[0].substr(1) + "] = float4(" + Line.Args[1] + ", " + Line.Args[2] + ", " + Line.Args[3] + ", " + Line.Args[4] + ");\n";
            continue;
        }
        if (Line.Op == "tex")
        {
            if (Line.Args.size() != 1 || Line.Args[0].size() != 2 || Line.Args[0][0] != 't' || Line.Args[0][1] < '0' || Line.Args[0][1] > '3')
                return false;
            const std::string N(1, Line.Args[0][1]);
            // render targets are linear textures on the xbox, addressed in texels
            Body += "    t[" + N + "] = tex" + N + ".sample(s" + N + ", linear[" + N + "] ? i.t" + N + ".xy / float2(tex" + N + ".get_width(), tex" + N + ".get_height()) : i.t" + N + ".xy);\n";
            continue;
        }
        if (Line.Args.size() < 2)
            return false;

        std::string Op = Line.Op;
        double Scale = 1.0;
        bool bSaturate = false;
        size_t Under;
        while ((Under = Op.rfind('_')) != std::string::npos)
        {
            const std::string Modifier = Op.substr(Under + 1);
            Op.resize(Under);
            if (Modifier == "x2") Scale *= 2.0;
            else if (Modifier == "x4") Scale *= 4.0;
            else if (Modifier == "d2") Scale *= 0.5;
            else if (Modifier == "sat") bSaturate = true;
            else return false;
        }

        std::string Name, Mask;
        if (!ParseDestination(Line.Args[0], true, Name, Mask))
            return false;
        std::vector<std::string> Sources;
        for (size_t i = 1; i < Line.Args.size(); i++)
        {
            Sources.push_back(SourceExpression(Line.Args[i], true));
            if (Sources.back().empty())
                return false;
        }
        std::string Expression = InstructionExpression(Op, Sources, true);
        if (Expression.empty())
            return false;
        if (Scale != 1.0)
            Expression = "(" + Expression + ") * " + std::to_string(Scale);
        if (bSaturate)
            Expression = "saturate(" + Expression + ")";
        WriteAssignment(Body, Name, Mask, Expression);
    }
    return bHeader;
}

const char* const GHeader = R"(#include <metal_stdlib>
using namespace metal;
struct VOut { float4 pos [[position]]; float4 d0; float4 d1; float4 t0; float4 t1; float4 t2; float4 t3; };
)";

}

bool TranslateHardwareShader(const std::string& VertexText, const std::string& PixelText, std::string& OutSource)
{
    std::string VertexBody, PixelBody;
    if (!TranslateVertex(VertexText, VertexBody) || !TranslatePixel(PixelText, PixelBody))
        return false;

    OutSource = GHeader;
    OutSource += R"(vertex VOut vsmain(uint vid [[vertex_id]], constant float4* input [[buffer(0)]], constant float4* c [[buffer(1)]], constant int& inputCount [[buffer(2)]])
{
    VOut o = {};
    float4 v[16] = {};
    for (int n = 0; n < inputCount; n++)
        v[n] = input[vid * inputCount + n];
    float4 r[12] = {};
    float4 unusedFog = 0.0;
    float4 unusedPts = 0.0;
)";
    OutSource += VertexBody;
    OutSource += R"(    (void)unusedFog;
    (void)unusedPts;
    return o;
}
fragment float4 fsmain(VOut i [[stage_in]], constant float4* c [[buffer(0)]], constant float& alphaRef [[buffer(1)]], constant int* linear [[buffer(2)]],
    texture2d<float> tex0 [[texture(0)]], sampler s0 [[sampler(0)]], texture2d<float> tex1 [[texture(1)]], sampler s1 [[sampler(1)]],
    texture2d<float> tex2 [[texture(2)]], sampler s2 [[sampler(2)]], texture2d<float> tex3 [[texture(3)]], sampler s3 [[sampler(3)]])
{
    float4 C[8];
    for (int n = 0; n < 8; n++)
        C[n] = c[n];
    float4 t[4] = {};
    float4 r[12] = {};
)";
    OutSource += PixelBody;
    OutSource += R"(    if (alphaRef >= 0.0 && r[0].a < alphaRef)
        discard_fragment();
    return r[0];
}
)";
    return true;
}
