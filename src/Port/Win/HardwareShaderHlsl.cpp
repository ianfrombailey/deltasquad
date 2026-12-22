#include "HardwareShaderHlsl.h"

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

// {NAME} pulls in the text after NAME's definition, up to the next definition
std::string ExpandMacros(std::string Text, const std::string& Macros)
{
    size_t Open = 0;
    while ((Open = Text.find('{', Open)) != std::string::npos)
    {
        const size_t Close = Text.find('}', Open);
        if (Close == std::string::npos)
            break;
        const std::string Key = Text.substr(Open, Close + 1 - Open);
        const size_t Found = Macros.find(Key);
        if (Found == std::string::npos)
        {
            Open = Close + 1;
            continue;
        }
        const size_t Begin = Found + Key.size();
        const size_t Next = Macros.find('{', Begin);
        const std::string Block = Macros.substr(Begin, Next == std::string::npos ? std::string::npos : Next - Begin);
        Text.replace(Open, Close + 1 - Open, Block);
        Open += Block.size();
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
    // the xbox final combiner's inputs; this path has no fog, so its factor stays 1
    if (bPixel)
    {
        if (Name == "zero") return "float4(0.0, 0.0, 0.0, 0.0)";
        if (Name == "fog") return "float4(0.0, 0.0, 0.0, 1.0)";
        if (Name == "sum") return "(r[0] + i.d1)";
        if (Name == "prod") return "xfcProd";
    }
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

    bool bBias = false, bBx2 = false, bSat = false;
    const size_t Under = Text.find('_');
    if (Under != std::string::npos)
    {
        const std::string Modifier = Text.substr(Under + 1);
        Text.resize(Under);
        if (Modifier == "bias")
            bBias = true;
        else if (Modifier == "bx2")
            bBx2 = true;
        // the xbox assembler also clamps a source register to 0..1
        else if (Modifier == "sat")
            bSat = true;
        else
            return std::string();
    }

    // the assembler also takes constants written c[20]
    if (Text.size() > 3 && Text.compare(0, 2, "c[") == 0 && Text.back() == ']' && IsNumber(Text.substr(2, Text.size() - 3)))
        Text = "c" + Text.substr(2, Text.size() - 3);

    std::string Result = RegisterExpression(Text, bPixel);
    if (Result.empty())
        return Result;
    if (!Swizzle.empty())
    {
        while (Swizzle.size() < 4)
            Swizzle += Swizzle.back();
        Result = "(" + Result + ")." + Swizzle;
    }
    if (bSat)
        Result = "saturate(" + Result + ")";
    if (bBias)
        Result = "(" + Result + " - float4(0.5, 0.5, 0.5, 0.5))";
    if (bBx2)
        Result = "(2.0 * (" + Result + " - float4(0.5, 0.5, 0.5, 0.5)))";
    if (bNegate)
        Result = "(-" + Result + ")";
    if (bInvert)
        Result = "(float4(1.0, 1.0, 1.0, 1.0) - " + Result + ")";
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
    if (Op == "dp3" && N == 2) return "((float4)dot((" + S[0] + ").xyz, (" + S[1] + ").xyz))";
    if (bPixel)
    {
        if (Op == "lrp" && N == 3) return "lerp(" + S[2] + ", " + S[1] + ", " + S[0] + ")";
        if (Op == "cnd" && N == 3) return "((" + S[0] + ").a > 0.5 ? " + S[1] + " : " + S[2] + ")";
        return std::string();
    }
    if (Op == "dp4" && N == 2) return "((float4)dot(" + S[0] + ", " + S[1] + "))";
    if (Op == "min" && N == 2) return "min(" + S[0] + ", " + S[1] + ")";
    if (Op == "max" && N == 2) return "max(" + S[0] + ", " + S[1] + ")";
    if (Op == "rcp" && N == 1) return "((float4)(1.0 / (" + S[0] + ").x))";
    if (Op == "rsq" && N == 1) return "((float4)(1.0 / sqrt(abs((" + S[0] + ").x))))";
    if (Op == "frc" && N == 1) return "frac(" + S[0] + ")";
    if (Op == "sge" && N == 2) return "((float4)((" + S[0] + ") >= (" + S[1] + ")))";
    if (Op == "slt" && N == 2) return "((float4)((" + S[0] + ") < (" + S[1] + ")))";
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
        // the xbox texts name their version xvs
        if (Line.Op.compare(0, 3, "vs.") == 0 || Line.Op.compare(0, 4, "xvs.") == 0)
        {
            if (Line.Op.compare(0, 5, "vs.1.") != 0 && Line.Op.compare(0, 6, "xvs.1.") != 0)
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

// the stage of a tN register, or -1
int TextureStage(const std::string& Text)
{
    return Text.size() == 2 && Text[0] == 't' && Text[1] >= '0' && Text[1] <= '3' ? Text[1] - '0' : -1;
}

bool TranslatePixel(const std::string& Text, unsigned CubeStages, std::string& Body)
{
    bool bHeader = false;
    int Pads = 0;
    for (const FLine& Line : ParseLines(Text))
    {
        if (Line.Op.compare(0, 3, "ps.") == 0 || Line.Op.compare(0, 4, "xps.") == 0)
        {
            if (Line.Op.compare(0, 5, "ps.1.") != 0 && Line.Op.compare(0, 6, "xps.1.") != 0)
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
            const int Stage = Line.Args.size() == 1 ? TextureStage(Line.Args[0]) : -1;
            if (Stage < 0)
                return false;
            const std::string N = std::to_string(Stage);
            if (CubeStages & (1u << Stage))
                Body += "    t[" + N + "] = tex" + N + ".Sample(s" + N + ", i.t" + N + ".xyz);\n";
            else
                // render targets are linear textures on the xbox, addressed in texels
                Body += "    { float sw, sh; tex" + N + ".GetDimensions(sw, sh); float2 sz = float2(sw, sh) / float2(texScaleX[" + N + "], texScaleY[" + N + "]); t[" + N + "] = tex" + N + ".Sample(s" + N + ", linearT[" + N + "] != 0 ? i.t" + N + ".xy / sz : i.t" + N + ".xy); }\n";
            continue;
        }
        if (Line.Op == "texbem")
        {
            // the stage's coordinates moved by an earlier stage's signed (du, dv) through a diagonal bump matrix
            const int Stage = Line.Args.size() == 2 ? TextureStage(Line.Args[0]) : -1;
            const int From = Line.Args.size() == 2 ? TextureStage(Line.Args[1]) : -1;
            if (Stage < 0 || From < 0 || From >= Stage || (CubeStages & (1u << Stage)))
                return false;
            const std::string N = std::to_string(Stage), F = std::to_string(From);
            Body += "    { float2 uv = i.t" + N + ".xy + bumpScale[" + N + "] * t[" + F + "].rg; float sw, sh; tex" + N + ".GetDimensions(sw, sh); float2 sz = float2(sw, sh) / float2(texScaleX[" + N + "], texScaleY[" + N + "]);\n";
            Body += "      t[" + N + "] = tex" + N + ".Sample(s" + N + ", linearT[" + N + "] != 0 ? uv / sz : uv); }\n";
            continue;
        }
        if (Line.Op == "texm3x2pad" || Line.Op == "texm3x3pad" || Line.Op == "texm3x2tex" || Line.Op == "texm3x3vspec" || Line.Op == "texreg2rgb")
        {
            const int Stage = Line.Args.size() == 2 ? TextureStage(Line.Args[0]) : -1;
            if (Stage < 0)
                return false;
            const std::string Source = SourceExpression(Line.Args[1], true);
            if (Source.empty())
                return false;
            const std::string N = std::to_string(Stage);
            const bool bCube = (CubeStages & (1u << Stage)) != 0;
            const std::string Row = "dot(i.t" + N + ".xyz, (" + Source + ").xyz)";
            if (Line.Op == "texreg2rgb")
            {
                Body += "    t[" + N + "] = tex" + N + ".Sample(s" + N + ", (" + Source + ")." + (bCube ? "xyz" : "xy") + ");\n";
                continue;
            }
            if (Pads > 2)
                return false;
            Body += "    m[" + std::to_string(Pads) + "] = " + Row + ";\n";
            if (Line.Op == "texm3x2pad" || Line.Op == "texm3x3pad")
            {
                Pads++;
                continue;
            }
            if (Line.Op == "texm3x2tex")
            {
                if (bCube || Pads != 1)
                    return false;
                Body += "    t[" + N + "] = tex" + N + ".Sample(s" + N + ", float2(m[0], m[1]));\n";
            }
            else
            {
                // the eye vector rides in the w of the three matrix rows
                if (!bCube || Pads != 2 || Stage < 2)
                    return false;
                const std::string A = std::to_string(Stage - 2), B = std::to_string(Stage - 1);
                Body += "    { float3 n = float3(m[0], m[1], m[2]); float3 e = float3(i.t" + A + ".w, i.t" + B + ".w, i.t" + N + ".w);\n";
                Body += "      t[" + N + "] = tex" + N + ".Sample(s" + N + ", 2.0 * dot(n, e) / dot(n, n) * n - e); }\n";
            }
            Pads = 0;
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

        // xbox combiner ops: two products (or dot products) and, for xmma and xmmc, their sum or a choice by r0.a
        if (Op == "xmma" || Op == "xmmc" || Op == "xdm" || Op == "xdd")
        {
            const size_t Dests = Op == "xmma" || Op == "xmmc" ? 3 : 2;
            if (Line.Args.size() != Dests + 4)
                return false;
            std::string S[4];
            for (int i = 0; i < 4; i++)
            {
                S[i] = SourceExpression(Line.Args[Dests + i], true);
                if (S[i].empty())
                    return false;
            }
            const auto Dot = [](const std::string& A, const std::string& B) { return "((float4)dot((" + A + ").xyz, (" + B + ").xyz))"; };
            std::string Results[3] = {Op == "xdm" || Op == "xdd" ? Dot(S[0], S[1]) : S[0] + " * " + S[1], Op == "xdd" ? Dot(S[2], S[3]) : S[2] + " * " + S[3], ""};
            Body += "    { float4 p0 = " + Results[0] + "; float4 p1 = " + Results[1] + ";\n";
            Results[0] = "p0";
            Results[1] = "p1";
            Results[2] = Op == "xmma" ? "p0 + p1" : "(r[0].a > 0.5 ? p1 : p0)";
            for (size_t d = 0; d < Dests; d++)
            {
                if (Line.Args[d] == "discard")
                    continue;
                std::string Name, Mask;
                if (!ParseDestination(Line.Args[d], true, Name, Mask))
                    return false;
                std::string Expression = Results[d];
                if (Scale != 1.0)
                    Expression = "(" + Expression + ") * " + std::to_string(Scale);
                if (bSaturate)
                    Expression = "saturate(" + Expression + ")";
                Body += "  ";
                WriteAssignment(Body, Name, Mask, Expression);
            }
            Body += "    }\n";
            continue;
        }
        // the xbox final combiner: rgb = A*B + (1-A)*C + D, alpha = G, inputs and result clamped to 0..1
        if (Op == "xfc")
        {
            if (Line.Args.size() != 7)
                return false;
            std::string S[7];
            for (int i = 0; i < 7; i++)
            {
                S[i] = SourceExpression(Line.Args[i], true);
                if (S[i].empty())
                    return false;
                S[i] = "saturate(" + S[i] + ")";
            }
            Body += "    { float4 xfcProd = " + S[4] + " * " + S[5] + ";\n";
            Body += "      r[0] = saturate(float4((" + S[0] + " * " + S[1] + " + (float4(1.0, 1.0, 1.0, 1.0) - " + S[0] + ") * " + S[2] + " + " + S[3] + ").rgb, (" + S[6] + ").a)); }\n";
            continue;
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

// fogw.x: the clip w (the view depth) for the distance fog, which Direct3D 8 put on after the pixel program by itself
const char* const GHeader = R"(struct VOut { float4 pos : SV_Position; float4 d0 : TEXCOORD0; float4 d1 : TEXCOORD1; float4 t0 : TEXCOORD2; float4 t1 : TEXCOORD3; float4 t2 : TEXCOORD4; float4 t3 : TEXCOORD5; float4 fogw : TEXCOORD9; };
)";

}

bool TranslateHardwareShaderHlsl(const std::string& VertexText, const std::string& PixelText, const std::string& Macros, unsigned CubeStages, std::string& OutSource, bool Vulkan, bool Velocity)
{
    std::string VertexBody, PixelBody;
    if (!TranslateVertex(ExpandMacros(VertexText, Macros), VertexBody) || !TranslatePixel(PixelText, CubeStages, PixelBody))
        return false;

    // one source holds both stages; their resources sit on different registers so either stage compiles on its own.
    // vertex stage: constants b0 and the input rows as 32 bit words at t8. pixel stage: constants b1, textures t0 to t3.
    // Direct3D names each resource's register; Vulkan names its binding, in one descriptor set: vertex constants 0, pixel
    // constants 1, the input words 2, the textures 3 to 6 and their samplers 7 to 10
    auto Resource = [Vulkan](const std::string& Kind, const std::string& Name, int Binding, const std::string& Register) -> std::string {
        return Vulkan ? "[[vk::binding(" + std::to_string(Binding) + ", 0)]] " + Kind + " " + Name : Kind + " " + Name + " : register(" + Register + ")";
    };
    OutSource = GHeader;
    // the motion vectors' variant runs the vertex program twice, on this frame's constants and on the last frame's (and, for a
    // skinned mesh, its last positions), and hands the pixel stage both clip positions to divide there
    if (Velocity)
        OutSource = "struct VOut { float4 pos : SV_Position; float4 d0 : TEXCOORD0; float4 d1 : TEXCOORD1; float4 t0 : TEXCOORD2; float4 t1 : TEXCOORD3; float4 t2 : TEXCOORD4; float4 t3 : TEXCOORD5; float4 vcur : TEXCOORD6; float4 vprev : TEXCOORD7; float4 vinfo : TEXCOORD8; float4 fogw : TEXCOORD9; };\n";
    // Vulkan: both variants have the same layout (the structure in VulkanGfx.cpp), which ends with the descriptors of a draw whose
    // input registers are read straight from the vertex streams (directInfo.x not 0) instead of from built rows
    if (Vulkan)
    {
        OutSource += Resource("cbuffer", "VertexConstants", 0, "b0") + std::string(Velocity ? "\n{\n    float4 cc[96];" : "\n{\n    float4 c[96];") + R"(
    int inputCount;
    int inputBase;
    float2 halfPixel;
    float2 jitter;
    float4 cp[96];
    int prevRegister;
    int prevBase;
    int2 prevPad;   // x: this draw is blended, so it writes the reactive mask instead of a vector. y: the rows of previous positions (direct draws)
    int4 directInfo; // x: the registers come from the streams
    int4 inDesc[16]; // per register: x first word of the vertex 0 value, y words a vertex, z 0 constant, 1 to 4 floats, 5 four bytes
    float4 inConst[16];
};
)";
    }
    else
        OutSource += Resource("cbuffer", "VertexConstants", 0, "b0") + (Velocity ? R"(
{
    float4 cc[96];
    int inputCount;
    int inputBase;
    float2 halfPixel;
    float2 jitter;
    float4 cp[96];
    int prevRegister;
    int prevBase;
    int2 prevPad;   // x: this draw is blended, so it writes the reactive mask instead of a vector
};
)" : R"(
{
    float4 c[96];
    int inputCount;
    int inputBase;
    float2 halfPixel;
    float2 jitter;
};
)");
    // Vulkan: the words of a stream the card keeps come from a second buffer (inDesc.w not 0)
    if (Vulkan)
        OutSource += Resource("Buffer<uint>", "keptWords", 11, "t9") + ";\n";
    OutSource += Resource("Buffer<uint>", "inputWords", 2, "t8") + ";\n";
    if (Vulkan)
        OutSource += R"(uint rd(bool k, uint i)
{
    if (k)
        return keptWords[i];
    return inputWords[i];
}
)";
    OutSource += Velocity ? R"(VOut vsrun(uint vid, float4 c[96], int prevReg)
{
    VOut o = (VOut)0;
)" : R"(VOut vsmain(uint vid : SV_VertexID)
{
    VOut o = (VOut)0;
)";
    OutSource += R"(    float4 v[16];
    float4 r[12];
    for (int k = 0; k < 16; k++)
        v[k] = float4(0.0, 0.0, 0.0, 0.0);
    for (int q = 0; q < 12; q++)
        r[q] = float4(0.0, 0.0, 0.0, 0.0);
)";
    if (!Vulkan)
        OutSource += R"(    for (int n = 0; n < inputCount && n < 16; n++)
    {
        uint b = (uint)inputBase + (vid * (uint)inputCount + (uint)n) * 4u;
        v[n] = float4(asfloat(inputWords[b]), asfloat(inputWords[b + 1u]), asfloat(inputWords[b + 2u]), asfloat(inputWords[b + 3u]));
    }
)";
    else
    {
        OutSource += R"(    if (directInfo.x != 0)
    {
        for (int n = 0; n < 16; n++)
        {
            int4 d = inDesc[n];
            if (d.z == 0)
                v[n] = inConst[n];
            else
            {
                uint b = (uint)d.x + vid * (uint)d.y;
                bool kept = d.w != 0;
                uint w0 = rd(kept, b);
                if (d.z == 5)
                    v[n] = float4((float)((w0 >> 16u) & 255u), (float)((w0 >> 8u) & 255u), (float)(w0 & 255u), (float)(w0 >> 24u)) * (1.0 / 255.0);
                else
                {
                    float4 f = float4(asfloat(w0), 0.0, 0.0, 1.0);
                    if (d.z >= 2)
                        f.y = asfloat(rd(kept, b + 1u));
                    if (d.z >= 3)
                        f.z = asfloat(rd(kept, b + 2u));
                    if (d.z >= 4)
                        f.w = asfloat(rd(kept, b + 3u));
                    v[n] = f;
                }
            }
        }
    }
    else
    {
        for (int n = 0; n < inputCount && n < 16; n++)
        {
            uint b = (uint)inputBase + (vid * (uint)inputCount + (uint)n) * 4u;
            v[n] = float4(asfloat(inputWords[b]), asfloat(inputWords[b + 1u]), asfloat(inputWords[b + 2u]), asfloat(inputWords[b + 3u]));
        }
    }
)";
    }
    if (Velocity)
    {
        OutSource += R"(    if (prevReg >= 0 && prevReg < 16)
    {
)";
        // a direct draw has the previous positions as three floats a vertex, as many as the mesh had last frame (prevPad.y)
        if (Vulkan)
            OutSource += R"(        if (directInfo.x != 0)
        {
            uint pb = (uint)prevBase + min(vid, (uint)max(prevPad.y, 1) - 1u) * 3u;
            v[prevReg] = float4(asfloat(inputWords[pb]), asfloat(inputWords[pb + 1u]), asfloat(inputWords[pb + 2u]), 1.0);
        }
        else
)";
        OutSource += R"(        {
            uint pb = (uint)prevBase + vid * 4u;
            v[prevReg] = float4(asfloat(inputWords[pb]), asfloat(inputWords[pb + 1u]), asfloat(inputWords[pb + 2u]), asfloat(inputWords[pb + 3u]));
        }
    }
)";
    }
    OutSource += R"(    float4 unusedFog = float4(0.0, 0.0, 0.0, 0.0);
    float4 unusedPts = float4(0.0, 0.0, 0.0, 0.0);
)";
    OutSource += VertexBody;
    OutSource += "    o.fogw = float4(o.pos.w, 0.0, 0.0, 0.0);\n";
    if (Velocity)
    {
        // the two runs' clip positions as they come out of the program, before the half pixel and the jitter
        OutSource += R"(    return o;
}

VOut vsmain(uint vid : SV_VertexID)
{
    VOut o = vsrun(vid, cc, -1);
    VOut p = vsrun(vid, cp, prevRegister);
    o.vcur = o.pos;
    o.vprev = p.pos;
    o.vinfo = float4((float)prevPad.x, 0.0, 0.0, 0.0);
    o.pos.xy += float2(halfPixel.x, -halfPixel.y) * o.pos.w;
    if (o.pos.w != 1.0)
        o.pos.xy += float2(jitter.x, -jitter.y) * o.pos.w;
    return o;
}
)";
    }
    else
    {
        // jitter (temporal AA) only shifts perspective draws: a 2D draw has w of exactly one
        OutSource += R"(    o.pos.xy += float2(halfPixel.x, -halfPixel.y) * o.pos.w;
    if (o.pos.w != 1.0)
        o.pos.xy += float2(jitter.x, -jitter.y) * o.pos.w;
    return o;
}
)";
    }
    OutSource += Resource("cbuffer", "PixelConstants", 1, "b1") + R"(
{
    float4 pc[8];
    float4 alphaRefValue;
    int4 linearT;
    float4 bumpScale;
    float4 texScaleX;
    float4 texScaleY;
    float4 fogInfo;     // the distance fog: x its start, y its end, z 1 when it is on
    float4 fogColor;
};
)";
    for (int Stage = 0; Stage < 4; Stage++)
    {
        const std::string N = std::to_string(Stage);
        OutSource += Resource(CubeStages & (1u << Stage) ? "TextureCube<float4>" : "Texture2D<float4>", "tex" + N, 3 + Stage, "t" + N) + ";\n";
        OutSource += Resource("SamplerState", "s" + N, 7 + Stage, "s" + N) + ";\n";
    }
    OutSource += Velocity ? "float4 fsbody(VOut i)\n{\n" : "float4 fsmain(VOut i) : SV_Target\n{\n";
    OutSource += R"(    float4 C[8];
    for (int n = 0; n < 8; n++)
        C[n] = pc[n];
    float4 t[4];
    float4 r[12];
    float m[3];
    for (int k = 0; k < 4; k++)
        t[k] = float4(0.0, 0.0, 0.0, 0.0);
    for (int q = 0; q < 12; q++)
        r[q] = float4(0.0, 0.0, 0.0, 0.0);
    m[0] = 0.0;
    m[1] = 0.0;
    m[2] = 0.0;
)";
    OutSource += PixelBody;
    // the distance fog, as Direct3D 8 put it on after the program (the fixed function fog): the same linear fog the scene shader has
    OutSource += R"(    if (fogInfo.z > 0.5)
        r[0].rgb = lerp(fogColor.rgb, r[0].rgb, saturate((fogInfo.y - i.fogw.x) / max(fogInfo.y - fogInfo.x, 0.001)));
    if (alphaRefValue.x >= 0.0 && r[0].a < alphaRefValue.x)
        discard;
    return r[0];
}
)";
    if (Velocity)
    {
        // where the surface was last frame minus where it is, as a fraction of the image (uv, y down)
        OutSource += R"(
struct FOut
{
    float4 color : SV_Target0;
    float4 vel : SV_Target1;   // the vector, how strongly a blended draw covers the pixel, and one where a vector was written
};

FOut fsmain(VOut i)
{
    FOut o;
    o.color = fsbody(i);
    float2 d = float2(0.0, 0.0);
    if (i.vcur.w > 1e-5 && i.vprev.w > 1e-5)
        d = i.vprev.xy / i.vprev.w - i.vcur.xy / i.vcur.w;
    o.vel = float4(d.x * 0.5, -d.y * 0.5, i.vinfo.x * saturate(o.color.a), 1.0);
    return o;
}
)";
    }
    return true;
}
