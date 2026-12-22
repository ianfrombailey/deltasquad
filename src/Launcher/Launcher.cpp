// the Windows launcher: a small frameless window with Play, Mods, Help and Exit, in the style of the original game's
// installer. Play starts deltasquad.exe, with the ticked mods as -MODS=A;B (see appApplyMods in Core/Src/UnMisc.cpp).
//
// mods live in game\Mods\<name>\, laid out like the game's own folders (Textures\, Maps\, System\ ...). a file there is
// used instead of the original of the same name, and nothing in the game's own folders is touched. drop a mod folder or a
// .zip on the window to install it. a mod may hold a mod.ini:
//     [Mod]
//     Name=Shown name
//     Description=One or two lines about it.
// the ticked mods and their order are kept in game\Mods\mods.ini; the top of the list wins when two mods hold the same file.
//
// artwork is not built in. put your own files in a "launcher" folder next to the exe:
//   launcher/background.png   720x470, drawn behind everything (.png, .jpg or .bmp)
//   launcher/logo.png         drawn at the top right, scaled to fit 360x130 (a png's transparency is kept)
// without them the window has a plain generated background and the name as text.
#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cwchar>
#include <cwctype>
#include <memory>
#include <string>
#include <vector>

#include <windows.h>
#include <objidl.h>
#include <shellapi.h>
// gdiplus.h's headers want min and max, which NOMINMAX (set for the whole build) removes
using std::max;
using std::min;
#include <gdiplus.h>

namespace
{

const int WindowW = 720;
const int WindowH = 470;
const int ButtonX = 330, ButtonW = 310, ButtonH = 24;
const int ModRows = 8, ModPitch = 28, ModTop = 108;

enum class Screen { Main, Mods, Help };

enum Action
{
    ActPlay, ActMods, ActHelp, ActExit, ActBack,
    ActToggleMod, ActModUp, ActModDown,
};

struct Item
{
    std::wstring Text;
    std::wstring Describe;
    Action What = ActBack;
    int Arg = 0;
    bool Left = false;
    RECT Rect = {};
};

struct Mod
{
    std::wstring Folder;       // the folder's name, which is also what -MODS= carries
    std::wstring Name;
    std::wstring Description;
    bool Enabled = false;
};

HWND GWindow;
HFONT GFont, GBigFont, GSmallFont;
Screen GScreen = Screen::Main;
std::vector<Item> GItems;
int GHover = -1;
int GPressed = -1;
bool GTracking = false;
std::wstring GStatus;

std::wstring GExeDir, GGameExe, GSystemDir, GGameDir, GModsDir;
std::vector<std::wstring> GGameFolders;   // the folders of the game (Textures, Maps ...), lower case
std::vector<Mod> GMods;
int GModScroll = 0;

std::unique_ptr<Gdiplus::Image> GBackground, GLogo;
HBITMAP GGenerated;

// RECT fields are long, which makes GDI+'s int and float overloads ambiguous: these pick the int ones
void Line(Gdiplus::Graphics& G, const Gdiplus::Pen* P, long A, long B, long C, long D)
{
    G.DrawLine(P, static_cast<INT>(A), static_cast<INT>(B), static_cast<INT>(C), static_cast<INT>(D));
}
void FillBox(Gdiplus::Graphics& G, const Gdiplus::Brush* Br, long X, long Y, long W, long H)
{
    G.FillRectangle(Br, static_cast<INT>(X), static_cast<INT>(Y), static_cast<INT>(W), static_cast<INT>(H));
}
void Outline(Gdiplus::Graphics& G, const Gdiplus::Pen* P, long X, long Y, long W, long H)
{
    G.DrawRectangle(P, static_cast<INT>(X), static_cast<INT>(Y), static_cast<INT>(W), static_cast<INT>(H));
}

// ---- files -----------------------------------------------------------------------------------------------------------

bool FileExists(const std::wstring& Path)
{
    const DWORD A = GetFileAttributesW(Path.c_str());
    return A != INVALID_FILE_ATTRIBUTES && !(A & FILE_ATTRIBUTE_DIRECTORY);
}

bool DirExists(const std::wstring& Path)
{
    const DWORD A = GetFileAttributesW(Path.c_str());
    return A != INVALID_FILE_ATTRIBUTES && (A & FILE_ATTRIBUTE_DIRECTORY);
}

std::wstring Lower(std::wstring S)
{
    for (wchar_t& C : S)
        C = static_cast<wchar_t>(std::towlower(C));
    return S;
}

std::vector<std::wstring> Split(const std::wstring& S, wchar_t Separator)
{
    std::vector<std::wstring> Out;
    std::wstring Part;
    for (wchar_t C : S)
    {
        if (C == Separator)
        {
            if (!Part.empty())
                Out.push_back(Part);
            Part.clear();
        }
        else
            Part += C;
    }
    if (!Part.empty())
        Out.push_back(Part);
    return Out;
}

// the names of the folders inside a folder
std::vector<std::wstring> ListDirs(const std::wstring& Dir)
{
    std::vector<std::wstring> Out;
    WIN32_FIND_DATAW Data;
    HANDLE Find = FindFirstFileW((Dir + L"\\*").c_str(), &Data);
    if (Find == INVALID_HANDLE_VALUE)
        return Out;
    do
    {
        if ((Data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && wcscmp(Data.cFileName, L".") && wcscmp(Data.cFileName, L".."))
            Out.push_back(Data.cFileName);
    } while (FindNextFileW(Find, &Data));
    FindClose(Find);
    return Out;
}

bool CopyTree(const std::wstring& From, const std::wstring& To)
{
    if (!CreateDirectoryW(To.c_str(), nullptr) && GetLastError() != ERROR_ALREADY_EXISTS)
        return false;
    WIN32_FIND_DATAW Data;
    HANDLE Find = FindFirstFileW((From + L"\\*").c_str(), &Data);
    if (Find == INVALID_HANDLE_VALUE)
        return true;
    bool Ok = true;
    do
    {
        if (!wcscmp(Data.cFileName, L".") || !wcscmp(Data.cFileName, L".."))
            continue;
        const std::wstring Source = From + L"\\" + Data.cFileName, Target = To + L"\\" + Data.cFileName;
        if (Data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
            Ok = CopyTree(Source, Target) && Ok;
        else
            Ok = CopyFileW(Source.c_str(), Target.c_str(), FALSE) != 0 && Ok;
    } while (FindNextFileW(Find, &Data));
    FindClose(Find);
    return Ok;
}

void RemoveTree(const std::wstring& Dir)
{
    WIN32_FIND_DATAW Data;
    HANDLE Find = FindFirstFileW((Dir + L"\\*").c_str(), &Data);
    if (Find != INVALID_HANDLE_VALUE)
    {
        do
        {
            if (!wcscmp(Data.cFileName, L".") || !wcscmp(Data.cFileName, L".."))
                continue;
            const std::wstring Path = Dir + L"\\" + Data.cFileName;
            if (Data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
                RemoveTree(Path);
            else
            {
                SetFileAttributesW(Path.c_str(), FILE_ATTRIBUTE_NORMAL);
                DeleteFileW(Path.c_str());
            }
        } while (FindNextFileW(Find, &Data));
        FindClose(Find);
    }
    RemoveDirectoryW(Dir.c_str());
}

// where the game's files are: the same places deltasquad.exe looks when it is started without BASEDIR=
void FindPaths()
{
    wchar_t Buffer[MAX_PATH * 2];
    GetModuleFileNameW(nullptr, Buffer, static_cast<DWORD>(sizeof(Buffer) / sizeof(Buffer[0])));
    GExeDir = Buffer;
    GExeDir = GExeDir.substr(0, GExeDir.find_last_of(L"\\/") + 1);
    GGameExe = GExeDir + L"deltasquad.exe";
    for (const wchar_t* Sub : {L"game\\System\\", L"System\\"})
    {
        if (FileExists(GExeDir + Sub + L"WinPort.ini"))
        {
            GSystemDir = GExeDir + Sub;
            break;
        }
    }
    if (GSystemDir.empty())
        return;
    // the Mods folder sits beside System, which is where the game looks for it (..\Mods from System)
    std::wstring Parent = GSystemDir.substr(0, GSystemDir.size() - 1);
    Parent = Parent.substr(0, Parent.find_last_of(L'\\') + 1);
    GGameDir = Parent;
    GModsDir = GGameDir + L"Mods\\";
    for (const std::wstring& Name : ListDirs(GGameDir.substr(0, GGameDir.size() - 1)))
    {
        if (Lower(Name) != L"mods")
            GGameFolders.push_back(Lower(Name));
    }
}

// ---- mods ------------------------------------------------------------------------------------------------------------

// the name goes through a command line and a path pattern, so only these characters are kept
std::wstring Sanitize(const std::wstring& Name)
{
    std::wstring Out;
    for (wchar_t C : Name)
        Out += (C < 128 && (std::isalnum(static_cast<unsigned char>(C)) || C == L'_' || C == L'-' || C == L'.')) ? C : L'_';
    return Out;
}

std::wstring ModsIni() { return GModsDir + L"mods.ini"; }

std::wstring ReadIni(const std::wstring& Path, const wchar_t* Section, const wchar_t* Key)
{
    wchar_t Buffer[4096];
    GetPrivateProfileStringW(Section, Key, L"", Buffer, static_cast<DWORD>(sizeof(Buffer) / sizeof(Buffer[0])), Path.c_str());
    return Buffer;
}

void SaveMods()
{
    if (GModsDir.empty())
        return;
    CreateDirectoryW(GModsDir.c_str(), nullptr);
    std::wstring Order, Active;
    for (const Mod& M : GMods)
    {
        Order += (Order.empty() ? L"" : L";") + M.Folder;
        if (M.Enabled)
            Active += (Active.empty() ? L"" : L";") + M.Folder;
    }
    WritePrivateProfileStringW(L"Launcher", L"Order", Order.c_str(), ModsIni().c_str());
    WritePrivateProfileStringW(L"Launcher", L"Active", Active.c_str(), ModsIni().c_str());
}

void ScanMods()
{
    GMods.clear();
    if (GModsDir.empty())
        return;
    const std::vector<std::wstring> Order = Split(ReadIni(ModsIni(), L"Launcher", L"Order"), L';');
    const std::vector<std::wstring> Active = Split(ReadIni(ModsIni(), L"Launcher", L"Active"), L';');

    std::vector<std::wstring> Folders;
    for (std::wstring Name : ListDirs(GModsDir.substr(0, GModsDir.size() - 1)))
    {
        if (Name[0] == L'_')
            continue;   // _incoming, while a zip is being unpacked
        const std::wstring Clean = Sanitize(Name);
        if (Clean != Name)
        {
            // a folder named with spaces or the like is renamed, since its name has to fit on the game's command line
            if (DirExists(GModsDir + Clean) || !MoveFileW((GModsDir + Name).c_str(), (GModsDir + Clean).c_str()))
                continue;
            Name = Clean;
        }
        Folders.push_back(Name);
    }
    std::sort(Folders.begin(), Folders.end(), [](const std::wstring& A, const std::wstring& B) { return Lower(A) < Lower(B); });

    auto Has = [&](const std::wstring& Name) {
        for (const Mod& M : GMods)
            if (Lower(M.Folder) == Lower(Name))
                return true;
        return false;
    };
    auto Exists = [&](const std::wstring& Name) {
        for (const std::wstring& F : Folders)
            if (Lower(F) == Lower(Name))
                return F;
        return std::wstring();
    };
    for (const std::wstring& Name : Order)
    {
        const std::wstring Folder = Exists(Name);
        if (!Folder.empty() && !Has(Folder))
            GMods.push_back(Mod{Folder});
    }
    for (const std::wstring& Folder : Folders)
        if (!Has(Folder))
            GMods.push_back(Mod{Folder});

    for (Mod& M : GMods)
    {
        for (const std::wstring& A : Active)
            if (Lower(A) == Lower(M.Folder))
                M.Enabled = true;
        const std::wstring Ini = GModsDir + M.Folder + L"\\mod.ini";
        M.Name = M.Folder;
        if (FileExists(Ini))
        {
            const std::wstring Name = ReadIni(Ini, L"Mod", L"Name");
            if (!Name.empty())
                M.Name = Name;
            M.Description = ReadIni(Ini, L"Mod", L"Description");
        }
    }
    const int MaxScroll = std::max(0, static_cast<int>(GMods.size()) - ModRows);
    GModScroll = std::min(GModScroll, MaxScroll);
}

// a mod holds folders like the game's own, or says it is one with a mod.ini
bool IsModRoot(const std::wstring& Dir)
{
    if (FileExists(Dir + L"\\mod.ini"))
        return true;
    for (const std::wstring& Name : ListDirs(Dir))
    {
        // Fonts holds a mod's HD font pages, which the game itself has no folder for
        if (Lower(Name) == L"fonts" || std::find(GGameFolders.begin(), GGameFolders.end(), Lower(Name)) != GGameFolders.end())
            return true;
    }
    return false;
}

// the mod's folder inside a dropped folder or an unpacked zip: it, or its only subfolder (zips often add one)
std::wstring FindModRoot(const std::wstring& Dir)
{
    if (IsModRoot(Dir))
        return Dir;
    std::vector<std::wstring> Subs;
    for (const std::wstring& Name : ListDirs(Dir))
        if (Lower(Name) != L"__macosx")
            Subs.push_back(Name);
    if (Subs.size() == 1 && IsModRoot(Dir + L"\\" + Subs[0]))
        return Dir + L"\\" + Subs[0];
    return std::wstring();
}

std::wstring Leaf(std::wstring Path)
{
    while (!Path.empty() && (Path.back() == L'\\' || Path.back() == L'/'))
        Path.pop_back();
    return Path.substr(Path.find_last_of(L"\\/") + 1);
}

void Redraw()
{
    InvalidateRect(GWindow, nullptr, FALSE);
}

void ShowStatus(const std::wstring& Text)
{
    GStatus = Text;
    Redraw();
    UpdateWindow(GWindow);
}

// unpacks a zip with the tar that comes with Windows 10 and later
bool Unzip(const std::wstring& Zip, const std::wstring& To)
{
    CreateDirectoryW(To.c_str(), nullptr);
    std::wstring Command = L"tar.exe -xf \"" + Zip + L"\" -C \"" + To + L"\"";
    std::vector<wchar_t> Mutable(Command.begin(), Command.end());
    Mutable.push_back(L'\0');
    STARTUPINFOW Startup = {};
    Startup.cb = sizeof(Startup);
    PROCESS_INFORMATION Process = {};
    if (!CreateProcessW(nullptr, Mutable.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &Startup, &Process))
        return false;
    WaitForSingleObject(Process.hProcess, INFINITE);
    DWORD Code = 1;
    GetExitCodeProcess(Process.hProcess, &Code);
    CloseHandle(Process.hThread);
    CloseHandle(Process.hProcess);
    return Code == 0;
}

// installs a dropped folder or zip as game\Mods\<name>. the original is left where it was.
void InstallPath(const std::wstring& Path)
{
    if (GModsDir.empty())
    {
        GStatus = L"Game files not found, so there is nowhere to install a mod (game\\System\\WinPort.ini).";
        return;
    }
    CreateDirectoryW(GModsDir.c_str(), nullptr);
    const bool IsZip = !DirExists(Path) && Lower(Path).size() > 4 && Lower(Path).substr(Lower(Path).size() - 4) == L".zip";
    if (!DirExists(Path) && !IsZip)
    {
        GStatus = L"Drop a mod folder or a .zip file.";
        return;
    }
    std::wstring Name = Leaf(Path);
    if (IsZip)
        Name = Name.substr(0, Name.size() - 4);
    Name = Sanitize(Name);
    if (Name.empty() || Name[0] == L'_')
        Name = L"Mod" + Name;
    if (DirExists(GModsDir + Name))
    {
        GStatus = Name + L" is already installed. Delete its folder in game\\Mods first to install it again.";
        return;
    }

    ShowStatus(L"Installing " + Name + L" ...");
    const std::wstring Temp = GModsDir + L"_incoming";
    std::wstring Root;
    if (IsZip)
    {
        RemoveTree(Temp);
        if (!Unzip(Path, Temp))
        {
            RemoveTree(Temp);
            GStatus = L"The zip could not be unpacked (it needs Windows 10 or later).";
            return;
        }
        Root = FindModRoot(Temp);
    }
    else
        Root = FindModRoot(Path);
    if (Root.empty())
    {
        if (IsZip)
            RemoveTree(Temp);
        GStatus = Name + L" is not a mod: it has no folders like the game's (Textures, Maps, System ...) and no mod.ini.";
        return;
    }
    bool Ok;
    if (IsZip)
        Ok = MoveFileW(Root.c_str(), (GModsDir + Name).c_str()) != 0;
    else
        Ok = CopyTree(Root, GModsDir + Name);
    if (IsZip)
        RemoveTree(Temp);
    if (!Ok)
    {
        RemoveTree(GModsDir + Name);
        GStatus = Name + L" could not be installed (is the disk full?).";
        return;
    }
    ScanMods();
    SaveMods();
    GStatus = L"Installed " + Name + L". Tick it to use it.";
}

// ---- window ----------------------------------------------------------------------------------------------------------

std::unique_ptr<Gdiplus::Image> LoadArt(const wchar_t* Name)
{
    for (const wchar_t* Ext : {L".png", L".jpg", L".jpeg", L".bmp"})
    {
        const std::wstring Path = GExeDir + L"launcher\\" + Name + Ext;
        if (!FileExists(Path))
            continue;
        std::unique_ptr<Gdiplus::Image> Image(new Gdiplus::Image(Path.c_str()));
        if (Image->GetLastStatus() == Gdiplus::Ok)
            return Image;
    }
    return nullptr;
}

// the background used when there is no artwork: dark with soft blue light, made once
HBITMAP MakeGeneratedBackground()
{
    BITMAPINFO Info = {};
    Info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    Info.bmiHeader.biWidth = WindowW;
    Info.bmiHeader.biHeight = -WindowH;
    Info.bmiHeader.biPlanes = 1;
    Info.bmiHeader.biBitCount = 32;
    Info.bmiHeader.biCompression = BI_RGB;
    void* Bits = nullptr;
    HBITMAP Bitmap = CreateDIBSection(nullptr, &Info, DIB_RGB_COLORS, &Bits, nullptr, 0);
    if (!Bitmap || !Bits)
        return Bitmap;
    struct Glow { float X, Y, R, Strength; };
    const Glow Glows[] = {{150.f, 120.f, 230.f, 0.55f}, {40.f, 330.f, 200.f, 0.35f}, {620.f, 40.f, 160.f, 0.20f}};
    unsigned char* P = static_cast<unsigned char*>(Bits);
    for (int Y = 0; Y < WindowH; Y++)
    {
        for (int X = 0; X < WindowW; X++)
        {
            float Light = 0.f;
            for (const Glow& G : Glows)
            {
                const float DX = (X - G.X) / G.R, DY = (Y - G.Y) / G.R;
                Light += G.Strength * std::exp(-(DX * DX + DY * DY) * 1.6f);
            }
            const float Vignette = 1.f - 0.35f * (static_cast<float>(X) / WindowW);
            const float L = std::min(Light, 1.f) * Vignette;
            P[0] = static_cast<unsigned char>(14 + 170 * L);  // blue
            P[1] = static_cast<unsigned char>(8 + 110 * L);   // green
            P[2] = static_cast<unsigned char>(4 + 25 * L);    // red
            P[3] = 255;
            P += 4;
        }
    }
    return Bitmap;
}

void AddItem(const std::wstring& Text, const std::wstring& Describe, Action What, int Y, int Arg = 0, int X = ButtonX, int W = ButtonW, bool Left = false)
{
    Item I;
    I.Text = Text;
    I.Describe = Describe;
    I.What = What;
    I.Arg = Arg;
    I.Left = Left;
    I.Rect = {X, Y, X + W, Y + ButtonH};
    GItems.push_back(I);
}

void RebuildItems()
{
    GItems.clear();
    GHover = -1;
    if (GScreen == Screen::Main)
    {
        const int Y = 245, Pitch = 32;
        AddItem(L"Play", L"Play", ActPlay, Y);
        AddItem(L"Mods", L"Mods", ActMods, Y + Pitch);
        AddItem(L"Help", L"Help", ActHelp, Y + Pitch * 2);
        AddItem(L"Exit", L"Exit", ActExit, Y + Pitch * 3);
    }
    else if (GScreen == Screen::Mods)
    {
        const int Count = static_cast<int>(GMods.size());
        GModScroll = std::max(0, std::min(GModScroll, Count - ModRows));
        for (int Row = 0; Row < ModRows && GModScroll + Row < Count; Row++)
        {
            const int Index = GModScroll + Row;
            const Mod& M = GMods[Index];
            const int Y = ModTop + Row * ModPitch;
            AddItem((M.Enabled ? L"[x]   " : L"[   ]   ") + M.Name, M.Name, ActToggleMod, Y, Index, ButtonX, 248, true);
            AddItem(L"▲", L"Priority up", ActModUp, Y, Index, ButtonX + 252, 28);
            AddItem(L"▼", L"Priority down", ActModDown, Y, Index, ButtonX + 282, 28);
        }
        AddItem(L"Back", L"Mods", ActBack, 392);
    }
    else
    {
        AddItem(L"Back", L"Help", ActBack, 392);
    }
}

const wchar_t* const HelpLines[] = {
    L"Put your game files in a folder named \"game\" next to",
    L"this program (game\\System must hold WinPort.ini).",
    L"",
    L"Mods: drop a mod folder or .zip in the Mods list, or put a",
    L"folder in game\\Mods. A mod holds files laid out like the",
    L"game's own folders (Textures, Maps, System ...). Its files",
    L"are used instead of the originals; the game's own files",
    L"are never changed. The top of the list wins.",
    L"",
    L"Video and sound options are in the game's own menus.",
    L"Keyboard: WASD move, arrow keys or mouse look,",
    L"Return start, Esc back. Controllers work through SDL.",
    L"See docs\\windows-port.md for the full key list.",
};

RECT CloseRect() { return {WindowW - 30, 8, WindowW - 12, 26}; }
RECT MinRect() { return {WindowW - 54, 8, WindowW - 36, 26}; }

bool IsModItem(const Item& I)
{
    return I.What == ActToggleMod || I.What == ActModUp || I.What == ActModDown;
}

std::wstring HeadingText()
{
    if (GHover >= 0 && GHover < static_cast<int>(GItems.size()))
        return GItems[GHover].Describe;
    return GScreen == Screen::Main ? L"Delta Squad" : GScreen == Screen::Mods ? L"Mods" : L"Help";
}

void Paint(HDC Target)
{
    HDC Dc = CreateCompatibleDC(Target);
    HBITMAP Buffer = CreateCompatibleBitmap(Target, WindowW, WindowH);
    HGDIOBJ OldBuffer = SelectObject(Dc, Buffer);
    const int PlateY = GScreen == Screen::Main ? 168 : 70;
    {
        Gdiplus::Graphics G(Dc);
        G.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        G.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
        if (GBackground)
            G.DrawImage(GBackground.get(), 0, 0, WindowW, WindowH);
        else if (GGenerated)
        {
            HDC Source = CreateCompatibleDC(Dc);
            HGDIOBJ Old = SelectObject(Source, GGenerated);
            BitBlt(Dc, 0, 0, WindowW, WindowH, Source, 0, 0, SRCCOPY);
            SelectObject(Source, Old);
            DeleteDC(Source);
        }

        // the logo, scaled to fit the top right
        const int LogoX = 340, LogoY = 14, LogoW = 360, LogoH = 130;
        if (GLogo)
        {
            const float Scale = std::min(static_cast<float>(LogoW) / GLogo->GetWidth(), static_cast<float>(LogoH) / GLogo->GetHeight());
            const int W = static_cast<int>(GLogo->GetWidth() * Scale), H = static_cast<int>(GLogo->GetHeight() * Scale);
            G.DrawImage(GLogo.get(), LogoX + (LogoW - W) / 2, LogoY + (LogoH - H) / 2, W, H);
        }

        // the heading plate: the screen's name, or what the button under the pointer does
        Gdiplus::SolidBrush Plate(Gdiplus::Color(120, 60, 90, 130));
        FillBox(G, &Plate, ButtonX + 38, PlateY, 238, 26);

        for (size_t i = 0; i < GItems.size(); i++)
        {
            const RECT& R = GItems[i].Rect;
            const bool Hot = static_cast<int>(i) == GHover;
            const bool Down = Hot && static_cast<int>(i) == GPressed;
            const bool Off = GItems[i].What == ActToggleMod && !GMods[GItems[i].Arg].Enabled;
            Gdiplus::SolidBrush Fill(Gdiplus::Color(Down ? 210 : Hot ? 185 : Off ? 100 : 140, Hot ? 55 : 38, Hot ? 100 : 66, Hot ? 150 : 100));
            FillBox(G, &Fill, R.left, R.top, R.right - R.left, R.bottom - R.top);
            Gdiplus::Pen Edge(Gdiplus::Color(Hot ? 255 : 190, 110, 190, 255), 2.f);
            // the bracket ticks at both ends of each button
            Line(G, &Edge, R.left, R.top, R.left, R.bottom);
            Line(G, &Edge, R.right - 1, R.top, R.right - 1, R.bottom);
        }

        // window buttons
        for (int Which = 0; Which < 2; Which++)
        {
            const RECT R = Which == 0 ? MinRect() : CloseRect();
            Gdiplus::Pen Edge(Gdiplus::Color(255, 90, 190, 255), 2.f);
            Outline(G, &Edge, R.left, R.top, R.right - R.left, R.bottom - R.top);
            if (Which == 0)
                Line(G, &Edge, R.left + 4, R.bottom - 6, R.right - 4, R.bottom - 6);
            else
            {
                Line(G, &Edge, R.left + 4, R.top + 4, R.right - 4, R.bottom - 4);
                Line(G, &Edge, R.right - 4, R.top + 4, R.left + 4, R.bottom - 4);
            }
        }
        Gdiplus::Pen Border(Gdiplus::Color(255, 70, 80, 90), 1.f);
        Outline(G, &Border, 0, 0, WindowW - 1, WindowH - 1);
    }

    SetBkMode(Dc, TRANSPARENT);
    SetTextColor(Dc, RGB(150, 215, 255));
    {
        const std::wstring Heading = HeadingText();
        RECT R = {ButtonX + 38, PlateY, ButtonX + 38 + 238, PlateY + 26};
        SelectObject(Dc, GBigFont);
        DrawTextW(Dc, Heading.c_str(), -1, &R, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    }
    SelectObject(Dc, GFont);
    for (const Item& I : GItems)
    {
        RECT R = I.Rect;
        if (I.Left)
        {
            R.left += 12;
            DrawTextW(Dc, I.Text.c_str(), -1, &R, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        }
        else
            DrawTextW(Dc, I.Text.c_str(), -1, &R, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }
    if (!GLogo && GScreen == Screen::Main)
    {
        SelectObject(Dc, GBigFont);
        RECT R = {340, 50, 700, 100};
        DrawTextW(Dc, L"DELTA SQUAD", -1, &R, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        SelectObject(Dc, GSmallFont);
        R = {340, 100, 700, 124};
        DrawTextW(Dc, L"Windows port", -1, &R, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }
    if (GScreen == Screen::Help)
    {
        SelectObject(Dc, GSmallFont);
        int Y = 108;
        for (const wchar_t* Text : HelpLines)
        {
            RECT R = {ButtonX, Y, ButtonX + ButtonW + 60, Y + 20};
            DrawTextW(Dc, Text, -1, &R, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
            Y += 20;
        }
    }
    if (GScreen == Screen::Mods)
    {
        // what the mod under the pointer is, or how to add one
        SelectObject(Dc, GSmallFont);
        std::wstring Text;
        if (GMods.empty())
            Text = L"No mods installed. Drop a mod folder or a .zip on this window to install it.";
        else if (GHover >= 0 && GHover < static_cast<int>(GItems.size()) && IsModItem(GItems[GHover]))
        {
            const Mod& M = GMods[GItems[GHover].Arg];
            Text = M.Description.empty() ? M.Folder : M.Description;
        }
        else
            Text = L"Tick a mod to use it. The top of the list wins when two mods replace the same file. "
                   L"Drop a folder or .zip here to install one.";
        RECT R = {ButtonX, ModTop + ModRows * ModPitch + 4, ButtonX + ButtonW + 40, 388};
        DrawTextW(Dc, Text.c_str(), -1, &R, DT_LEFT | DT_TOP | DT_WORDBREAK | DT_END_ELLIPSIS);
    }
    if (!GStatus.empty())
    {
        SelectObject(Dc, GSmallFont);
        SetTextColor(Dc, RGB(255, 190, 120));
        RECT R = {20, WindowH - 34, WindowW - 20, WindowH - 10};
        DrawTextW(Dc, GStatus.c_str(), -1, &R, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    }

    BitBlt(Target, 0, 0, WindowW, WindowH, Dc, 0, 0, SRCCOPY);
    SelectObject(Dc, OldBuffer);
    DeleteObject(Buffer);
    DeleteDC(Dc);
}

bool Play()
{
    if (GSystemDir.empty())
    {
        GStatus = L"Game files not found: put them in a \"game\" folder next to this program (game\\System\\WinPort.ini).";
        Redraw();
        return false;
    }
    if (!FileExists(GGameExe))
    {
        GStatus = L"deltasquad.exe was not found next to the launcher.";
        Redraw();
        return false;
    }
    // BASEDIR is a windows path with forward slashes and a trailing slash, as the game wants it
    std::wstring Base = GSystemDir;
    std::replace(Base.begin(), Base.end(), L'\\', L'/');
    std::wstring Command = L"\"" + GGameExe + L"\" \"BASEDIR=" + Base + L"\"";
    // the ticked mods, the top of the list first (the dash keeps the game from reading it as the map)
    std::wstring Mods;
    for (const Mod& M : GMods)
        if (M.Enabled)
            Mods += (Mods.empty() ? L"" : L";") + M.Folder;
    if (!Mods.empty())
        Command += L" -MODS=" + Mods;
    std::vector<wchar_t> Mutable(Command.begin(), Command.end());
    Mutable.push_back(L'\0');
    STARTUPINFOW Startup = {};
    Startup.cb = sizeof(Startup);
    PROCESS_INFORMATION Process = {};
    if (!CreateProcessW(nullptr, Mutable.data(), nullptr, nullptr, FALSE, 0, nullptr, GExeDir.c_str(), &Startup, &Process))
    {
        GStatus = L"The game could not be started (error " + std::to_wstring(GetLastError()) + L").";
        Redraw();
        return false;
    }
    CloseHandle(Process.hThread);
    CloseHandle(Process.hProcess);
    return true;
}

void Activate(const Item Clicked)
{
    const int Hover = GHover;
    bool StayOnScreen = false;
    switch (Clicked.What)
    {
    case ActPlay:
        if (Play())
            PostQuitMessage(0);
        return;
    case ActMods:
        ScanMods();
        GScreen = Screen::Mods;
        break;
    case ActHelp:
        GScreen = Screen::Help;
        break;
    case ActExit:
        PostQuitMessage(0);
        return;
    case ActBack:
        GScreen = Screen::Main;
        break;
    case ActToggleMod:
        GMods[Clicked.Arg].Enabled = !GMods[Clicked.Arg].Enabled;
        SaveMods();
        StayOnScreen = true;
        break;
    case ActModUp:
        if (Clicked.Arg > 0)
            std::swap(GMods[Clicked.Arg], GMods[Clicked.Arg - 1]);
        SaveMods();
        StayOnScreen = true;
        break;
    case ActModDown:
        if (Clicked.Arg + 1 < static_cast<int>(GMods.size()))
            std::swap(GMods[Clicked.Arg], GMods[Clicked.Arg + 1]);
        SaveMods();
        StayOnScreen = true;
        break;
    }
    RebuildItems();
    // the layout is the same after a tick or a move, so the button under the pointer stays lit
    if (StayOnScreen)
        GHover = Hover;
    Redraw();
}

int HitItem(int X, int Y)
{
    for (size_t i = 0; i < GItems.size(); i++)
    {
        const RECT& R = GItems[i].Rect;
        if (X >= R.left && X < R.right && Y >= R.top && Y < R.bottom)
            return static_cast<int>(i);
    }
    return -1;
}

bool InRect(const RECT& R, int X, int Y)
{
    return X >= R.left && X < R.right && Y >= R.top && Y < R.bottom;
}

LRESULT CALLBACK WindowProc(HWND Window, UINT Message, WPARAM WParam, LPARAM LParam)
{
    const int X = static_cast<short>(LOWORD(LParam)), Y = static_cast<short>(HIWORD(LParam));
    switch (Message)
    {
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT:
    {
        PAINTSTRUCT Ps;
        HDC Dc = BeginPaint(Window, &Ps);
        Paint(Dc);
        EndPaint(Window, &Ps);
        return 0;
    }
    case WM_MOUSEMOVE:
    {
        if (!GTracking)
        {
            TRACKMOUSEEVENT Track = {sizeof(Track), TME_LEAVE, Window, 0};
            TrackMouseEvent(&Track);
            GTracking = true;
        }
        const int Hit = HitItem(X, Y);
        if (Hit != GHover)
        {
            GHover = Hit;
            Redraw();
        }
        return 0;
    }
    case WM_MOUSELEAVE:
        GTracking = false;
        GHover = -1;
        GPressed = -1;
        Redraw();
        return 0;
    case WM_MOUSEWHEEL:
        if (GScreen == Screen::Mods)
        {
            GModScroll -= GET_WHEEL_DELTA_WPARAM(WParam) > 0 ? 1 : -1;
            RebuildItems();
            Redraw();
        }
        return 0;
    case WM_LBUTTONDOWN:
    {
        if (InRect(CloseRect(), X, Y))
        {
            PostQuitMessage(0);
            return 0;
        }
        if (InRect(MinRect(), X, Y))
        {
            ShowWindow(Window, SW_MINIMIZE);
            return 0;
        }
        const int Hit = HitItem(X, Y);
        if (Hit >= 0)
        {
            GPressed = Hit;
            SetCapture(Window);
            Redraw();
        }
        else
        {
            // dragging anywhere else moves the window
            ReleaseCapture();
            SendMessageW(Window, WM_NCLBUTTONDOWN, HTCAPTION, 0);
        }
        return 0;
    }
    case WM_LBUTTONUP:
    {
        const int Pressed = GPressed;
        GPressed = -1;
        if (GetCapture() == Window)
            ReleaseCapture();
        if (Pressed >= 0 && Pressed == HitItem(X, Y))
            Activate(GItems[Pressed]);
        else
            Redraw();
        return 0;
    }
    case WM_DROPFILES:
    {
        HDROP Drop = reinterpret_cast<HDROP>(WParam);
        const UINT Count = DragQueryFileW(Drop, 0xFFFFFFFF, nullptr, 0);
        GStatus.clear();
        for (UINT i = 0; i < Count; i++)
        {
            wchar_t Path[MAX_PATH * 2];
            DragQueryFileW(Drop, i, Path, static_cast<UINT>(sizeof(Path) / sizeof(Path[0])));
            InstallPath(Path);
        }
        DragFinish(Drop);
        GScreen = Screen::Mods;
        RebuildItems();
        Redraw();
        return 0;
    }
    case WM_KEYDOWN:
        if (WParam == VK_ESCAPE)
        {
            if (GScreen == Screen::Main)
                PostQuitMessage(0);
            else
                Activate(Item());
        }
        else if (WParam == VK_DOWN || WParam == VK_UP)
        {
            const int Count = static_cast<int>(GItems.size());
            if (Count)
                GHover = GHover < 0 ? 0 : (GHover + (WParam == VK_DOWN ? 1 : Count - 1)) % Count;
            Redraw();
        }
        else if ((WParam == VK_RETURN || WParam == VK_SPACE) && GHover >= 0)
            Activate(GItems[GHover]);
        return 0;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(Window, Message, WParam, LParam);
}

HFONT MakeFont(int Height, int Weight)
{
    return CreateFontW(Height, 0, 0, 0, Weight, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
        CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
}

}

int WINAPI WinMain(HINSTANCE Instance, HINSTANCE, LPSTR, int)
{
    Gdiplus::GdiplusStartupInput StartupInput;
    ULONG_PTR Token = 0;
    Gdiplus::GdiplusStartup(&Token, &StartupInput, nullptr);

    FindPaths();
    ScanMods();
    GBackground = LoadArt(L"background");
    GLogo = LoadArt(L"logo");
    if (!GBackground)
        GGenerated = MakeGeneratedBackground();
    GFont = MakeFont(-15, FW_SEMIBOLD);
    GBigFont = MakeFont(-22, FW_BOLD);
    GSmallFont = MakeFont(-14, FW_NORMAL);
    if (GSystemDir.empty())
        GStatus = L"Game files not found: put them in a \"game\" folder next to this program.";
    RebuildItems();

    WNDCLASSW Class = {};
    Class.lpfnWndProc = WindowProc;
    Class.hInstance = Instance;
    Class.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    Class.lpszClassName = L"DeltaSquadLauncher";
    Class.hIcon = LoadIconW(Instance, MAKEINTRESOURCEW(1));
    RegisterClassW(&Class);

    const int ScreenW = GetSystemMetrics(SM_CXSCREEN), ScreenH = GetSystemMetrics(SM_CYSCREEN);
    GWindow = CreateWindowExW(WS_EX_APPWINDOW | WS_EX_ACCEPTFILES, Class.lpszClassName, L"Delta Squad",
        WS_POPUP | WS_MINIMIZEBOX | WS_SYSMENU, (ScreenW - WindowW) / 2, (ScreenH - WindowH) / 2, WindowW, WindowH,
        nullptr, nullptr, Instance, nullptr);
    DragAcceptFiles(GWindow, TRUE);
    ShowWindow(GWindow, SW_SHOW);
    SetForegroundWindow(GWindow);

    MSG Message;
    while (GetMessageW(&Message, nullptr, 0, 0) > 0)
    {
        TranslateMessage(&Message);
        DispatchMessageW(&Message);
    }

    GBackground.reset();
    GLogo.reset();
    Gdiplus::GdiplusShutdown(Token);
    return 0;
}
