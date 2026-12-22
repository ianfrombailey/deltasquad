// the launcher's settings: reads and writes the [Video] section of PortSettings.ini, the file the game's own video
// options menu uses (UnPortClient.cpp, ReadVideoSetting / WriteVideoSetting). plain C++17 with no windows headers, so it
// can be tested anywhere. keys the launcher does not know are left exactly as they are.
#pragma once

#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

namespace launcher
{

struct Mode
{
    int X, Y;
};

struct Aspect
{
    const char* Name;
    std::vector<Mode> Modes;
};

// the same list as GVideoModes in UnPortClient.cpp
inline const std::vector<Aspect>& Aspects()
{
    static const std::vector<Aspect> List = {
        {"4:3", {{640, 480}, {800, 600}, {1024, 768}, {1280, 960}, {1440, 1080}, {1600, 1200}, {1920, 1440}, {2048, 1536}}},
        {"16:10", {{1280, 800}, {1440, 900}, {1680, 1050}, {1920, 1200}, {2560, 1600}, {2880, 1800}}},
        {"16:9", {{1280, 720}, {1366, 768}, {1600, 900}, {1920, 1080}, {2560, 1440}, {3200, 1800}, {3840, 2160}}},
        {"21:9", {{2560, 1080}, {3440, 1440}, {5120, 2160}}},
        {"32:9", {{3840, 1080}, {5120, 1440}}},
    };
    return List;
}

// the values the game accepts for each choice, first one is the default
inline const std::vector<std::string>& DisplayModes() { static const std::vector<std::string> V = {"WINDOWED", "FULLSCREEN"}; return V; }
inline const std::vector<std::string>& Renderers() { static const std::vector<std::string> V = {"VULKAN", "D3D11"}; return V; }
inline const std::vector<std::string>& OnOff() { static const std::vector<std::string> V = {"ON", "OFF"}; return V; }
inline const std::vector<std::string>& AntiAliasing() { static const std::vector<std::string> V = {"OFF", "FXAA", "SMAA", "TAA"}; return V; }
inline const std::vector<std::string>& Upscalers()
{
    static const std::vector<std::string> V = {"OFF", "FSR ULTRA QUALITY", "FSR QUALITY", "FSR BALANCED", "FSR PERFORMANCE"};
    return V;
}
inline const std::vector<std::string>& Supersampling() { static const std::vector<std::string> V = {"OFF", "1.5X", "2X", "3X"}; return V; }

// the lines of an ini file, edited in place
class IniFile
{
public:
    std::vector<std::string> Lines;

    void Parse(const std::string& Text)
    {
        Lines.clear();
        std::string Line;
        for (char C : Text)
        {
            if (C == '\n')
            {
                if (!Line.empty() && Line.back() == '\r')
                    Line.pop_back();
                Lines.push_back(Line);
                Line.clear();
            }
            else
                Line += C;
        }
        if (!Line.empty())
            Lines.push_back(Line);
    }

    std::string Text() const
    {
        std::string Out;
        for (const std::string& L : Lines)
            Out += L + "\r\n";
        return Out;
    }

    bool Get(const std::string& Section, const std::string& Key, std::string& Value) const
    {
        bool In = false;
        for (const std::string& L : Lines)
        {
            std::string Name;
            if (IsSection(L, Name))
                In = Equal(Name, Section);
            else if (In && KeyOf(L) && Equal(*KeyOf(L), Key))
            {
                Value = Trim(L.substr(L.find('=') + 1));
                return true;
            }
        }
        return false;
    }

    void Set(const std::string& Section, const std::string& Key, const std::string& Value)
    {
        bool In = false;
        size_t SectionEnd = std::string::npos;
        for (size_t i = 0; i < Lines.size(); i++)
        {
            std::string Name;
            if (IsSection(Lines[i], Name))
            {
                In = Equal(Name, Section);
                if (In)
                    SectionEnd = i + 1;
            }
            else if (In)
            {
                if (KeyOf(Lines[i]) && Equal(*KeyOf(Lines[i]), Key))
                {
                    Lines[i] = Key + "=" + Value;
                    return;
                }
                if (!Trim(Lines[i]).empty())
                    SectionEnd = i + 1;
            }
        }
        if (SectionEnd == std::string::npos)
        {
            Lines.push_back("[" + Section + "]");
            Lines.push_back(Key + "=" + Value);
        }
        else
            Lines.insert(Lines.begin() + static_cast<std::ptrdiff_t>(SectionEnd), Key + "=" + Value);
    }

private:
    static std::string Trim(const std::string& S)
    {
        size_t A = 0, B = S.size();
        while (A < B && std::isspace(static_cast<unsigned char>(S[A])))
            A++;
        while (B > A && std::isspace(static_cast<unsigned char>(S[B - 1])))
            B--;
        return S.substr(A, B - A);
    }
    static bool Equal(const std::string& A, const std::string& B)
    {
        if (A.size() != B.size())
            return false;
        for (size_t i = 0; i < A.size(); i++)
            if (std::tolower(static_cast<unsigned char>(A[i])) != std::tolower(static_cast<unsigned char>(B[i])))
                return false;
        return true;
    }
    static bool IsSection(const std::string& L, std::string& Name)
    {
        const std::string T = Trim(L);
        if (T.size() >= 2 && T.front() == '[' && T.back() == ']')
        {
            Name = T.substr(1, T.size() - 2);
            return true;
        }
        return false;
    }
    // the key of a "key=value" line, none for comments and blank lines
    static const std::string* KeyOf(const std::string& L)
    {
        static thread_local std::string Key;
        const std::string T = Trim(L);
        if (T.empty() || T[0] == ';' || T[0] == '[')
            return nullptr;
        const size_t Eq = T.find('=');
        if (Eq == std::string::npos)
            return nullptr;
        Key = Trim(T.substr(0, Eq));
        return &Key;
    }
};

// the choices as indexes into the lists above, so a button just steps through them
struct Settings
{
    int Display = 0;
    int AspectIndex = 2;
    int ModeIndex = 3;
    int Renderer = 0;
    int VSync = 0;
    int AA = 0;
    int Upscaler = 0;
    int SSAA = 0;

    static int IndexOf(const std::vector<std::string>& List, const std::string& Value, int Default)
    {
        for (size_t i = 0; i < List.size(); i++)
        {
            if (List[i].size() != Value.size())
                continue;
            bool Same = true;
            for (size_t j = 0; j < Value.size(); j++)
                if (std::toupper(static_cast<unsigned char>(List[i][j])) != std::toupper(static_cast<unsigned char>(Value[j])))
                    Same = false;
            if (Same)
                return static_cast<int>(i);
        }
        return Default;
    }

    void Load(const IniFile& Ini)
    {
        std::string V;
        if (Ini.Get("Video", "DisplayMode", V))
            Display = IndexOf(DisplayModes(), V, 0);
        if (Ini.Get("Video", "RenderDevice", V))
            Renderer = V == "D3D11" || V == "DX11" || V == "DIRECTX 11" || V == "DIRECTX11" || V == "DIRECT3D 11" ? 1 : 0;
        if (Ini.Get("Video", "VSync", V))
            VSync = IndexOf(OnOff(), V, 0);
        if (Ini.Get("Video", "AA", V))
            AA = IndexOf(AntiAliasing(), V, 0);
        if (Ini.Get("Video", "Upscaler", V))
            Upscaler = IndexOf(Upscalers(), V, 0);
        if (Ini.Get("Video", "SSAA", V))
            SSAA = IndexOf(Supersampling(), V, 0);
        std::string Aspect;
        if (Ini.Get("Video", "AspectRatio", Aspect))
        {
            for (size_t i = 0; i < Aspects().size(); i++)
                if (Aspect == Aspects()[i].Name)
                    AspectIndex = static_cast<int>(i);
        }
        std::string X, Y;
        if (Ini.Get("Video", "ResX", X) && Ini.Get("Video", "ResY", Y))
        {
            const int W = std::atoi(X.c_str()), H = std::atoi(Y.c_str());
            // a size that is not in the list keeps the closest one of the chosen aspect ratio
            const std::vector<Mode>& Modes = Aspects()[AspectIndex].Modes;
            int Best = 0;
            long BestDistance = -1;
            for (size_t i = 0; i < Modes.size(); i++)
            {
                const long D = std::labs(Modes[i].X - W) + std::labs(Modes[i].Y - H);
                if (BestDistance < 0 || D < BestDistance)
                {
                    BestDistance = D;
                    Best = static_cast<int>(i);
                }
            }
            ModeIndex = Best;
        }
        Clamp();
    }

    void Clamp()
    {
        const int Aspect = static_cast<int>(Aspects().size());
        if (AspectIndex < 0 || AspectIndex >= Aspect)
            AspectIndex = 2;
        const int Count = static_cast<int>(Aspects()[AspectIndex].Modes.size());
        if (ModeIndex < 0 || ModeIndex >= Count)
            ModeIndex = Count / 2;
    }

    // changing the aspect ratio keeps roughly the same height
    void StepAspect(int By)
    {
        const int Count = static_cast<int>(Aspects().size());
        const int Height = Aspects()[AspectIndex].Modes[ModeIndex].Y;
        AspectIndex = (AspectIndex + By + Count) % Count;
        const std::vector<Mode>& Modes = Aspects()[AspectIndex].Modes;
        int Best = 0;
        for (size_t i = 0; i < Modes.size(); i++)
            if (std::abs(Modes[i].Y - Height) < std::abs(Modes[Best].Y - Height))
                Best = static_cast<int>(i);
        ModeIndex = Best;
    }

    void StepMode(int By)
    {
        const int Count = static_cast<int>(Aspects()[AspectIndex].Modes.size());
        ModeIndex = (ModeIndex + By + Count) % Count;
    }

    static void Step(int& Index, int Count, int By) { Index = (Index + By + Count) % Count; }

    void Save(IniFile& Ini) const
    {
        const Mode M = Aspects()[AspectIndex].Modes[ModeIndex];
        Ini.Set("Video", "DisplayMode", DisplayModes()[Display]);
        Ini.Set("Video", "AspectRatio", Aspects()[AspectIndex].Name);
        Ini.Set("Video", "ResX", std::to_string(M.X));
        Ini.Set("Video", "ResY", std::to_string(M.Y));
        Ini.Set("Video", "RenderDevice", Renderers()[Renderer]);
        Ini.Set("Video", "VSync", OnOff()[VSync]);
        Ini.Set("Video", "AA", AntiAliasing()[AA]);
        Ini.Set("Video", "Upscaler", Upscalers()[Upscaler]);
        Ini.Set("Video", "SSAA", Supersampling()[SSAA]);
    }
};

}
