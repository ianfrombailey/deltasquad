// the port viewport manager: one window, split between up to four views as the xbox splits its screen.
#include "EngineClasses.h"
#include "UnRender.h"
#include "UnEngineGlobals.h"
#include "PortApp.h"
#include "PortGfx.h"
#include "UnMovie.h"
#include <cmath>

bool PortHeadphonesAvailable();
bool PortHeadphonesOn();
void PortHeadphonesSet(bool bOn);
#include <map>
#include <cstdlib>
#include <string>
#include <utility>
#include <vector>
extern UBOOL GPortControlsOnly;
extern INT GPortHelmetForce;

FMovie* NewPortMovie(const FString& Filename, UBOOL bUseSound);
void PortDrawFullscreen(UViewport* Viewport, const BYTE* Pixels, INT Width, INT Height);

class UPortClient : public UClient
{
    DECLARE_CLASS(UPortClient, UClient, 0xc, UObject)
public:
    // each pad's buttons and sticks: read by the viewport that owns the pad, else by Tick, as the xbox does
    struct FPad
    {
        BYTE Buttons[16];
        FVector LeftStick;
        FVector RightStick;
        // port: host mouse buttons last sent, only on pad 0, and the pad key a click on a menu hint is holding
        INT MouseButtons;
        INT HintKey;
        // port: whether each stick sent a nonzero value last frame
        UBOOL bLeftSent;
        UBOOL bRightSent;
        // port: rumble as the xbox client keeps it: each motor's strength (0 to 1) and the seconds it has left, and what the
        // host was last given (0 to 65535 each) and when
        FLOAT LeftIntensity;
        FLOAT RightIntensity;
        FLOAT LeftTime;
        FLOAT RightTime;
        DWORD SentLeft;
        DWORD SentRight;
        DOUBLE SentAt;
    };
    FPad Pads[4];
    // -1 for the split layout, else the one view shown over the whole window
    INT FullscreenViewport = -1;
    UBOOL bDrawingFullscreenMenu = 0;
    FMovie* FullscreenMovie = nullptr;
    std::vector<BYTE> MoviePixels;
    // port: frames per second the main loop keeps to, 0 for no limit, and when the last frame ended
    INT FrameLimit = 0;
    DOUBLE LastFrameEnd = 0.0;
    // port: whether pads rumble (the RUMBLE and TOGGLERUMBLE commands), and when TickRumble last ran
    UBOOL bRumbleOn = 1;
    DOUBLE LastRumbleTime = 0.0;

    UPortClient() { memset(static_cast<void*>(Pads), 0, sizeof(Pads)); }
    void Destroy() override
    {
        StopMovie();
        UObject::Destroy();
    }

    void Init(UEngine* InEngine) override
    {
        Engine = InEngine;

        // textures loaded before any client existed left all their mips lazy, and Draw's ResetLoaders would drop them
        for (INT i = 0; i < GObjObjects.Num(); i++)
        {
            UTexture* Texture = Cast<UTexture>(GObjObjects[i]);
            if (!Texture || Texture->bParametric)
                continue;
            for (INT Mip = Texture->DefaultLOD(); Mip < Texture->Mips.Num(); Mip++)
                Texture->Mips[Mip].DataArray.Load();
        }
    }
    void ShowViewportWindows(DWORD ShowFlags, INT DoShow) override {}
    void EnableViewportWindows(DWORD ShowFlags, INT DoEnable) override {}
    void Tick() override;
    UViewport* NewViewport(const FName Name) override;
    void MakeCurrent(UViewport* NewViewport) override {}
    UViewport* GetLastCurrent() override { return Viewports[0]; }
    // the xbox's player interface is not used: fullscreen movies are the same player the textures use
    BaseMovie* CreateMoviePlayer() override { return nullptr; }
    UBOOL StartMovie(FString Filename, UBOOL bLoop) override;
    void StopMovie() override;
    UBOOL IsMoviePlaying() override { return FullscreenMovie && FullscreenMovie->IsPlaying(); }
    UBOOL UpdateMovie() override;
    UBOOL CreateSaveContainer(FString Name, FString& Container) override;
    UBOOL GetSaveContainer(FString Name, FString& Container) override;
    UBOOL GetSavesAndContainers(FString Path, TArray<FString>& Saves, TArray<FString>& Containers) override;
    UBOOL DeleteSaveAndContainer(FString Name) override;
    UBOOL VerifyFile(FString Name) override { return GFileManager->FileSize(*Name) >= 0; }
    QWORD GetFreeDiscSpace(FString Path) override { return QWORD(1) << 32; }
    QWORD GetProfileDiscSpaceRequired() override { return 0xc000; }
    QWORD GetXboxLiveDiscSpaceRequired() override { return 0x64000; }
    DWORD GetSaveGamePadSize() const override { return 0xeffd8; }
    UBOOL CheckPad(BYTE Pad) override { return port::PadConnected(Pad); }
    void DisassociateViewportPads() override;
    void GetPadState(BYTE Pad, TArray<BYTE>& Buttons, FVector& LeftStick, FVector& RightStick) override;
    UBOOL Exec(const TCHAR* Cmd, FOutputDevice& Ar) override;
    void SetRumbleFX(BYTE Pad, FLOAT LeftIntensity, FLOAT LeftTime, FLOAT RightIntensity, FLOAT RightTime) override;
    void StopRumble(INT Pad);
    void TickRumble();

    void OpenNewViewport(const FURL& URL);
    void LayoutSplitScreen(UBOOL bSideBySide);
    void UpdateViewports();

    // port: the video options menu's settings
    void LoadVideoSettings();
    FString GetVideoSetting(const FString& Key);
    void SetVideoSetting(const FString& Key, const FString& Value);
    FString DefaultFovText();
    void SetResolution(INT X, INT Y);
};

class UPortViewport : public UViewport
{
    DECLARE_CLASS(UPortViewport, UViewport, 0x8, UPortClient)
public:
    BYTE bIgnoreInput = 0;

    UPortViewport() {}
    void Destroy() override;
    bool CheckPad() override { return true; }
    UBOOL IsFullscreen() override { return 1; }
    void ResizeViewport(DWORD BlitFlags, INT NewX, INT NewY, INT NewFullscreen) override;
    void OpenWindow(DWORD ParentWindow, UBOOL Temporary, INT NewX, INT NewY, INT OpenX, INT OpenY) override;
    void Serialize(const TCHAR* Data, EName MsgType) override { GLog->Serialize(Data, MsgType); }
    void UpdateInput(UBOOL Reset, FLOAT DeltaSeconds) override;
    void UpdateMouse(UPortClient::FPad* State, FLOAT DeltaSeconds);
    void IgnoreInput(bool Ignore) override { bIgnoreInput = Ignore; }
    bool IgnoringInput() override { return bIgnoreInput != 0; }
    const TCHAR* GetLocalizedKeyName(BYTE Key) override;
};

// as 0x0023828b, except a pad key the host names itself (the vita's L, R, START...) takes that name
const TCHAR* UPortViewport::GetLocalizedKeyName(BYTE Key)
{
    TCHAR* Result = appStaticString1024();
    appStrncpy(Result, TEXT(""), 1024);
    if (const char* HostName = port::ButtonKeyName(Key))
    {
        INT i = 0;
        for (; HostName[i] && i < 1023; i++)
            Result[i] = static_cast<TCHAR>(HostName[i]);
        Result[i] = 0;
        return Result;
    }
    UGameEngine* GameEngine = Cast<UGameEngine>(GEngine);
    if (!GameEngine)
        return Result;
    // the xbox reads entry Key + 55, which for the 16 pad keys runs on into the button names that follow the table
    const FString& Name = (Key >= 0xc8 && Key <= 0xd7) ? GameEngine->LocalizedXboxButtonNames[Key - 0xc8] : GameEngine->LocalizedKeyNames[Key];
    appStrncpy(Result, *Name, 1024);
    return Result;
}

IMPLEMENT_CLASS(UPortClient, PortDrv)
IMPLEMENT_CLASS(UPortViewport, PortDrv)

// follows 0x0023787e's path handling: .avi names were shipped as .xmv
UBOOL UPortClient::StartMovie(FString Filename, UBOOL bLoop)
{
    StopMovie();
    FString Path = FString(appBaseDir()) + TEXT("../Movies/") + Filename;
    // the xbox shipped its movies as .xmv under their .avi names; a pc game folder has them as .avi (or .mpg), which the
    // movie player opens with ffmpeg. whichever extension the game asks for, the first of these that exists is played.
    const FString Ext = Path.Right(4).Caps();
    const FString Stem = (Ext == TEXT(".AVI") || Ext == TEXT(".XMV") || Ext == TEXT(".MPG")) ? Path.Left(Path.Len() - 4) : Path;
    const TCHAR* Extensions[] = { TEXT(".xmv"), TEXT(".avi"), TEXT(".mpg") };
    bool bFound = false;
    for (const TCHAR* Extension : Extensions)
    {
        if (GFileManager->FileSize(*(Stem + Extension)) > 0)
        {
            Path = Stem + Extension;
            bFound = true;
            break;
        }
    }
    if (!bFound)
    {
        GLog->Logf(NAME_Warning, TEXT("Couldn't open movie file: %s"), *Path);
        return 0;
    }
    GLog->Logf(TEXT("PortMovie: starting %s"), *Path);
    FullscreenMovie = NewPortMovie(Path, 1);
    return FullscreenMovie->Play(bLoop);
}

void UPortClient::StopMovie()
{
    if (!FullscreenMovie)
        return;
    FullscreenMovie->StopNow();
    delete FullscreenMovie;
    FullscreenMovie = nullptr;
}

// false once the movie is over; the engine presents the frame after a true
UBOOL UPortClient::UpdateMovie()
{
    if (!FullscreenMovie || !Viewports.Num())
        return 0;
    const INT Width = FullscreenMovie->GetWidth(), Height = FullscreenMovie->GetHeight();
    MoviePixels.resize(Width * Height * 4);
    FullscreenMovie->RenderToRGBAArray(MoviePixels.data());
    if (!FullscreenMovie->IsPlaying())
        return 0;
    UViewport* Viewport = Viewports[0];
    const DOUBLE DrawStart = appSeconds();
    if (!Viewport->Lock())
        return 0;
    PortDrawFullscreen(Viewport, MoviePixels.data(), Width, Height);
    Viewport->Unlock();
    // port: the upload and draw share of a slow movie, every two seconds
    static DOUBLE DrawTime = 0.0, Since = 0.0;
    static INT Draws = 0;
    DrawTime += appSeconds() - DrawStart;
    Draws++;
    if (Since == 0.0)
        Since = DrawStart;
    if (DrawStart - Since >= 2.0)
    {
        GLog->Logf(TEXT("PortMovie: fullscreen upload and draw %.1f ms/frame"), DrawTime * 1000.0 / Draws);
        DrawTime = 0.0;
        Draws = 0;
        Since = DrawStart;
    }
    return 1;
}

void RunAutoTest(UEngine* Engine, UViewport* Viewport);
void RunAiTrace(UViewport* Viewport);

// dev aid: with DELTASQUAD_LIGHTDEBUG set, four times a second the static mesh in the line of sight is picked (LIGHTDEBUG AUTO in
// UGameEngine::Exec), and each time the pick changes its lighting is logged once, to the log and to stderr
static void RunLightDebugAuto(UEngine* Engine)
{
    static const bool bOn = getenv("DELTASQUAD_LIGHTDEBUG") != nullptr;
    if (!bOn)
        return;
    static DOUBLE Next = 0.0;
    const DOUBLE Now = appSeconds();
    if (Now < Next)
        return;
    Next = Now + 0.25;
    Engine->Exec(TEXT("LIGHTDEBUG AUTO"), *GLog);
}

// dev aid: DELTASQUAD_EXEC_SEQ="SAVEGAME a@20,OPEN ?load=a@40" runs console commands at times in seconds
static void RunExecSequence(UEngine* Engine)
{
    static const std::vector<std::pair<double, std::string>> Items = [] {
        std::vector<std::pair<double, std::string>> Out;
        const char* Text = getenv("DELTASQUAD_EXEC_SEQ");
        std::string Rest = Text ? Text : "";
        while (!Rest.empty())
        {
            const size_t Comma = Rest.find(',');
            const std::string Item = Rest.substr(0, Comma);
            Rest = Comma == std::string::npos ? "" : Rest.substr(Comma + 1);
            const size_t At = Item.rfind('@');
            if (At != std::string::npos)
                Out.emplace_back(atof(Item.c_str() + At + 1), Item.substr(0, At));
        }
        return Out;
    }();
    static const double Start = appSeconds();
    static size_t Next = 0;
    while (Next < Items.size() && appSeconds() - Start >= Items[Next].first)
    {
        GLog->Logf(TEXT("ExecSeq: %s"), Items[Next].second.c_str());
        // "EVENT <tag>" triggers the event from the first player, as a scripted trigger would
        if (Items[Next].second.compare(0, 6, "EVENT ") == 0 && Engine->Client && Engine->Client->Viewports.Num() && Engine->Client->Viewports[0]->Actor)
        {
            APlayerController* PC = Engine->Client->Viewports[0]->Actor;
            PC->eventTriggerEvent(FName(Items[Next].second.c_str() + 6), PC, PC->Pawn);
        }
        else
            Engine->Exec(Items[Next].second.c_str(), *GLog);
        Next++;
    }
}

// 0x002350fc, eventHandleInputBack
static void MenuHandleInputBack(AMenu* Menu)
{
    Menu->ProcessEvent(Menu->FindFunctionChecked(NAME_HandleInputBack), nullptr);
}

// 0x00234f29, eventRemoveInteraction
static void RemoveInteraction(UInteractionMaster* Master, UConsole* Console)
{
    static FName NAME_RemoveInteraction(TEXT("RemoveInteraction"), FNAME_Intrinsic);
    struct { UConsole* Interaction; } Parms{Console};
    Master->ProcessEvent(Master->FindFunctionChecked(NAME_RemoveInteraction), &Parms);
}

// 0x00234ff8. name invented. detail settings for one player.
static void SetFullScreenDetail(UViewport* Viewport)
{
    GLog->Logf(TEXT("SetFullScreenDetail!"));
    UClient* Client = static_cast<UClient*>(Viewport->GetOuter());
    Client->DropLODBy = 1;
    Client->NoDynamicLights = 0;
    Client->Coronas = 1;
    Client->Decals = 1;
    Viewport->RenDev->DetailTextures = 1;
    Client->DecoLayers = 1;
    // a test for actors that pop in and out: DELTASQUAD_NOHWCULL=1 turns the occlusion query culling off
    if (getenv("DELTASQUAD_NOHWCULL"))
        Client->HWCull = 0;
}

// 0x0023502e. name invented. detail settings for split screen.
static void SetSplitScreenDetail(UViewport* Viewport)
{
    GLog->Logf(TEXT("SetSplitScreenDetail!"));
    UClient* Client = static_cast<UClient*>(Viewport->GetOuter());
    Client->DropLODBy = 1;
    Client->Coronas = 0;
    Client->NoDynamicLights = 1;
    Client->Decals = 0;
    Viewport->RenDev->DetailTextures = 0;
    Client->DecoLayers = 0;
}

// screen area and text inset of one split view
static void SetSplitView(UViewport* Viewport, BYTE Region, INT SizeX, INT SizeY, INT OriginX, INT OriginY, FLOAT InsetX, FLOAT InsetY)
{
    Viewport->UnknownDC = Region;
    Viewport->SizeX = SizeX;
    Viewport->SizeY = SizeY;
    Viewport->Unknown88 = OriginX;
    Viewport->Unknown8C = OriginY;
    Viewport->UnknownD0 = SizeX * InsetX;
    Viewport->UnknownD4 = SizeY * InsetY;
}

// as the xbox's 0x00235181
void UPortClient::LayoutSplitScreen(UBOOL bSideBySide)
{
    const FLOAT Near = 0.075f;
    const FLOAT Far = -0.075f;
    const FLOAT Side = 0.05f;
    const FLOAT OtherSide = -0.05f;

    INT Active[4] = { 0, 1, 2, 3 };
    INT ActiveCount = 0;
    INT MenuIndex = -1;
    for (INT i = 0; i < Viewports.Num(); i++)
    {
        Viewports[i]->UnknownDC = 0;
        UConsole* Console = Cast<UConsole>(Viewports[i]->Console);
        if (Console && Console->CurMenu && Console->CurMenu->bFullscreenOnly)
            MenuIndex = i;
    }
    for (INT i = 0; i < Viewports.Num() && ActiveCount < 4; i++)
    {
        if (Viewports[i]->UnknownD8 == 0)
            Active[ActiveCount++] = i;
    }
    if (MenuIndex >= 0)
    {
        // faithful: indexes the active list by viewport number, not by its position in that list
        Active[0] = Active[Min(MenuIndex, 3)];
        ActiveCount = 1;
    }

    const INT W = WindowedViewportX;
    const INT H = WindowedViewportY;
    UViewport* A = ActiveCount > 0 ? Viewports[Active[0]] : nullptr;
    UViewport* B = ActiveCount > 1 ? Viewports[Active[1]] : nullptr;
    UViewport* C = ActiveCount > 2 ? Viewports[Active[2]] : nullptr;
    UViewport* D = ActiveCount > 3 ? Viewports[Active[3]] : nullptr;

    if (ActiveCount == 1)
    {
        SetSplitView(A, 1, W, H, 0, 0, 0.f, 0.f);
    }
    else if (ActiveCount == 2)
    {
        if (!bSideBySide)
        {
            SetSplitView(A, 2, W, H / 2, 0, 0, 0.f, Near);
            SetSplitView(B, 5, W, H / 2, 0, H / 2, 0.f, Far);
        }
        else
        {
            SetSplitView(A, 8, W / 2, H, 0, 0, 0.f, Near);
            SetSplitView(B, 9, W / 2, H, W / 2, 0, 0.f, Far);
        }
    }
    else if (ActiveCount == 3)
    {
        if (!bSideBySide)
        {
            SetSplitView(A, 2, W, H / 2, 0, 0, 0.f, Near);
            SetSplitView(B, 6, W / 2, H / 2, 0, H / 2, Side, Far);
            SetSplitView(C, 7, W / 2, H / 2, W / 2, H / 2, OtherSide, Far);
        }
        else
        {
            SetSplitView(A, 8, W / 2, H, 0, 0, 0.f, Near);
            SetSplitView(B, 7, W / 2, H / 2, W / 2, H / 2, Side, Far);
            SetSplitView(C, 4, W / 2, H / 2, W / 2, 0, OtherSide, Far);
        }
    }
    else if (ActiveCount == 4)
    {
        SetSplitView(A, 3, W / 2, H / 2, 0, 0, Side, Near);
        SetSplitView(D, 4, W / 2, H / 2, W / 2, 0, OtherSide, Near);
        SetSplitView(B, 6, W / 2, H / 2, 0, H / 2, Side, Far);
        SetSplitView(C, 7, W / 2, H / 2, W / 2, H / 2, OtherSide, Far);
    }
}

// as the xbox's 0x00235ae1
void UPortClient::UpdateViewports()
{
    if (GIsRunning && Viewports[0]->Actor)
    {
        const INT Count = Viewports.Num();
        if (Count == 1 && Coronas != 1)
            SetFullScreenDetail(Viewports[0]);
        else if (Count > 1 && Coronas != 0)
            SetSplitScreenDetail(Viewports[0]);
    }
    if (FullscreenViewport == -1)
    {
        LayoutSplitScreen((FLOAT)WindowedViewportX > 640.f);
        return;
    }
    for (INT i = 0; i < Viewports.Num(); i++)
    {
        UViewport* Viewport = Viewports[i];
        if (i == FullscreenViewport)
        {
            Viewport->SizeX = WindowedViewportX;
            Viewport->SizeY = WindowedViewportY;
            Viewport->UnknownDC = 1;
        }
        else
        {
            Viewport->SizeX = 0;
            Viewport->SizeY = 0;
            Viewport->UnknownDC = 0;
        }
        Viewport->Unknown88 = 0;
        Viewport->Unknown8C = 0;
        Viewport->UnknownD0 = 0.f;
        Viewport->UnknownD4 = 0.f;
    }
}

// as the xbox's 0x002366fe
void UPortClient::OpenNewViewport(const FURL& URL)
{
    UGameEngine* GameEngine = Cast<UGameEngine>(Engine);
    if (GameEngine->GLevel->GetLevelInfo()->NetMode == 3 /* NM_Client */)
    {
        GLog->Logf(TEXT("UXboxClient::OpenNewViewport with NM_Client!"));
        UViewport* Client2 = NewViewport(NAME_None);
        Client2->RenDev = Viewports[0]->RenDev;
        return;
    }
    UViewport* Viewport = NewViewport(NAME_None);
    Viewport->RenDev = Viewports[0]->RenDev;
    FString Error;
    if (!GameEngine->GLevel->SpawnPlayActor(Viewport, 2, URL, Error))
        GError->Logf(TEXT("%s"), *Error);
    Viewport->Input->Init(Viewport);
    Viewport->OpenWindow(1, 0, -1, -1, -1, -1);
    UInteraction* Console = InteractionMaster->eventAddInteraction(TEXT("ini:Engine.Engine.Console"), Viewport);
    if (Console)
    {
        Viewport->Console = Cast<UConsole>(Console);
        Console->ViewportOwner = Viewport;
    }
}

// the split screen commands of the xbox's 0x0023712e; the rest go to the base
// port: the video settings, kept in the host's settings file beside the game's ini files
static const TCHAR* const GVideoSection = TEXT("Video");

static FString Trimmed(const TCHAR* Str)
{
    while (*Str == ' ')
        Str++;
    FString Result(Str);
    while (Result.Len() && Result.Right(1) == TEXT(" "))
        Result = Result.Left(Result.Len() - 1);
    return Result;
}

// the file is made before the config cache first reads it: a missing file is cached as one never to save
static FString VideoIni()
{
    const FString Path = FString(appBaseDir()) + port::SettingsName();
    if (GFileManager->FileSize(*Path) < 0)
        appSaveStringToFile(FString(TEXT("[Video]\r\n")), *Path);
    return Path;
}

// the resolutions the options menu offers for each aspect ratio
static const struct
{
    const TCHAR* Aspect;
    INT Sizes[8][2];
} GVideoModes[] = {
    {TEXT("4:3"), {{640, 480}, {800, 600}, {1024, 768}, {1280, 960}, {1440, 1080}, {1600, 1200}, {1920, 1440}, {2048, 1536}}},
    {TEXT("16:10"), {{1280, 800}, {1440, 900}, {1680, 1050}, {1920, 1200}, {2560, 1600}, {2880, 1800}}},
    {TEXT("16:9"), {{1280, 720}, {1366, 768}, {1600, 900}, {1920, 1080}, {2560, 1440}, {3200, 1800}, {3840, 2160}}},
    {TEXT("21:9"), {{2560, 1080}, {3440, 1440}, {5120, 2160}}},
    {TEXT("32:9"), {{3840, 1080}, {5120, 1440}}},
};

static FString DefaultAspectText()
{
    FString Text;
    for (const char* C = port::DefaultAspect(); *C; C++)
        Text += FString::Printf(TEXT("%c"), static_cast<TCHAR>(*C));
    return Text;
}

static FString DefaultResolutionText()
{
    int X, Y;
    port::DefaultResolution(X, Y);
    return FString::Printf(TEXT("%d X %d"), X, Y);
}

// the host's own size leads its aspect's list when the table lacks it (the vita's 960 x 544)
static FString VideoResolutions(const FString& Aspect)
{
    FString List;
    const FString Own = DefaultResolutionText();
    if (Aspect == DefaultAspectText())
        List = Own;
    for (const auto& Mode : GVideoModes)
    {
        if (Aspect != Mode.Aspect)
            continue;
        for (const auto& Size : Mode.Sizes)
        {
            if (!Size[0])
                break;
            const FString Text = FString::Printf(TEXT("%d X %d"), Size[0], Size[1]);
            if (Text == Own && List == Own)
                continue;
            List += FString::Printf(TEXT("%s%s"), List.Len() ? TEXT(",") : TEXT(""), *Text);
        }
    }
    return List;
}

static FString ReadVideoSetting(const TCHAR* Key, const TCHAR* Default)
{
    FString Value;
    if (!GConfig->GetString(GVideoSection, Key, Value, *VideoIni()))
        Value = Default;
    return Value;
}

// port: how hard the pads shake, 0 to 1. Rumble in the video ini is OFF or a percent (the game menu's rumble row); the
// DELTASQUAD_RUMBLE environment variable (a percent) overrides it. The menu clears the value when it changes it.
static FLOAT GRumbleScale = -1.f;
static FLOAT RumbleScale()
{
    if (GRumbleScale < 0.f)
    {
        FString Text = ReadVideoSetting(TEXT("Rumble"), TEXT("100%"));
        if (const char* Env = getenv("DELTASQUAD_RUMBLE"))
            Text = FString(Env);
        // OFF reads as 0, "50%" as 50
        GRumbleScale = Clamp(appAtof(*Text), 0.f, 100.f) / 100.f;
    }
    return GRumbleScale;
}

// the config cache would write a changed ini to the xbox's override directory, so the file is written here
static void WriteVideoSetting(const TCHAR* Key, const FString& Value)
{
    const FString Path = VideoIni();
    // the cache keeps an old value that reads as the same number ("16:9" and "16:10" both read as 16), so it is
    // cleared first
    GConfig->SetString(GVideoSection, Key, TEXT(""), *Path);
    GConfig->SetString(GVideoSection, Key, *Value, *Path);
    FString Text = FString::Printf(TEXT("[%s]\r\n"), GVideoSection);
    for (const TCHAR* Name : {TEXT("DisplayMode"), TEXT("AspectRatio"), TEXT("ResX"), TEXT("ResY"), TEXT("FrameLimit"), TEXT("VSync"),
             TEXT("FramesAhead"), TEXT("HDR"), TEXT("HDRPaperWhite"), TEXT("HDRPeak"), TEXT("AA"), TEXT("Upscaler"), TEXT("FSRSharpness"), TEXT("SSAA"), TEXT("Anisotropy"), TEXT("RenderDevice"), TEXT("FOV"), TEXT("CrosshairSize"), TEXT("Rumble")})
    {
        FString Saved;
        if (GConfig->GetString(GVideoSection, Name, Saved, *Path))
            Text += FString::Printf(TEXT("%s=%s\r\n"), Name, *Saved);
    }
    appSaveStringToFile(Text, *Path);
}

// hdr output (windows only). HDRPaperWhite is the nits diffuse white is shown at and HDRPeak the nits the brightest
// highlights reach (0 for what the display reports); both are only read from the ini.
static void ApplyHDR()
{
#ifdef _WIN32
    port::gfx::SetHDR(ReadVideoSetting(TEXT("HDR"), TEXT("OFF")) == TEXT("ON"), appAtof(*ReadVideoSetting(TEXT("HDRPaperWhite"), TEXT("203"))),
        appAtof(*ReadVideoSetting(TEXT("HDRPeak"), TEXT("0"))));
#endif
}

// anti-aliasing and upscaling (windows only). AA is OFF, FXAA, SMAA or TAA; Upscaler is OFF, FSR 1.0 (which takes the game's image, the
// resolution setting being the render resolution, up to the window) or, on Vulkan with AMD's DLLs, FSR 3.1 or FSR 4 with a preset (NATIVE,
// QUALITY, BALANCED, PERFORMANCE or ULTRA PERF), which draw the world smaller than the resolution setting and make the setting's size from it. FSRSharpness is RCAS's, in stops (0 sharpest, 2 softest,
// 3 or more none); it is only read from the ini.
// FSR 1.0 alone upscales from the resolution setting. the quality modes instead draw the game at the window's size divided by
// the mode's factor (FSR's own: ultra quality 1.3, quality 1.5, balanced 1.7, performance 2.0), which Tick keeps following.
static FLOAT GFsrFactor = 1.f;

// anisotropic filtering of the world's textures: Anisotropy is OFF, 2X, 4X, 8X or 16X (16X when the ini has none), as the number of samples it filters along
// the slanted direction
static INT AnisotropyLevel()
{
    const FString Text = ReadVideoSetting(TEXT("Anisotropy"), TEXT("16X")).Caps();
    if (Text == TEXT("OFF"))
        return 1;
    return Clamp(appAtoi(*Text), 1, 16);
}

static void ApplyAntiAliasing()
{
#ifdef _WIN32
    const FString Mode = ReadVideoSetting(TEXT("AA"), TEXT("OFF"));
    const INT AA = Mode == TEXT("FXAA") ? 1 : Mode == TEXT("SMAA") ? 2 : Mode == TEXT("TAA") ? 3 : 0;
    const FString Scaler = ReadVideoSetting(TEXT("Upscaler"), TEXT("OFF"));
    INT Upscaler = Scaler.Left(3) == TEXT("FSR") ? 1 : 0;
    const FString Caps = Scaler.Caps();
    const INT Generation = Caps.Left(7) == TEXT("FSR 3.1") ? 0 : Caps.Left(5) == TEXT("FSR 4") ? 1 : -1;
    if (Generation >= 0)
    {
        // 2 to 6 are FSR 3.1 and 7 to 11 FSR 4, as native AA, quality, balanced, performance and ultra performance
        const INT Preset = Caps.InStr(TEXT("NATIVE")) >= 0 ? 0 : Caps.InStr(TEXT("ULTRA")) >= 0 ? 4 : Caps.InStr(TEXT("PERF")) >= 0 ? 3
            : Caps.InStr(TEXT("BALANCED")) >= 0 ? 2 : 1;
        Upscaler = 2 + Generation * 5 + Preset;
    }
    GFsrFactor = Scaler == TEXT("FSR ULTRA QUALITY") ? 1.3f : Scaler == TEXT("FSR QUALITY") ? 1.5f
        : Scaler == TEXT("FSR BALANCED") ? 1.7f : Scaler == TEXT("FSR PERFORMANCE") ? 2.f : 1.f;
    port::gfx::SetPostAntiAliasing(AA, Upscaler, appAtof(*ReadVideoSetting(TEXT("FSRSharpness"), TEXT("0.2"))));
    // SSAA draws the game at this many times the resolution in each direction (OFF, 1.5X, 2X or 3X) and brings it back down
    const FString Super = ReadVideoSetting(TEXT("SSAA"), TEXT("OFF"));
    port::gfx::SetSupersampling(Super == TEXT("1.5X") ? 1.5f : Super == TEXT("2X") ? 2.f : Super == TEXT("3X") ? 3.f : 1.f);
    port::gfx::SetAnisotropy(AnisotropyLevel());
#endif
}

void UPortClient::SetResolution(INT X, INT Y)
{
    if (X < 320 || Y < 240 || !Viewports.Num() || !Engine->GRenDev)
        return;
    Engine->GRenDev->SetRes(Viewports[0], X, Y, 1, 0, 1);
    UpdateViewports();
}

// the field of view and crosshair size the video options saved (none saved: the game's own)
static void ApplyViewSettings()
{
    const FString Fov = ReadVideoSetting(TEXT("FOV"), TEXT(""));
    GPortFov = Fov.Len() ? Clamp(appAtof(*Fov), 50.f, 150.f) : 0.f;
    const FString Size = ReadVideoSetting(TEXT("CrosshairSize"), TEXT(""));
    GPortCrosshairScale = Size.Len() ? Clamp(appAtof(*Size) / 100.f, 0.25f, 4.f) : 1.f;
}

// the game's own field of view as the menu's list has it (every 5 degrees)
FString UPortClient::DefaultFovText()
{
    FLOAT Base = 90.f;
    if (Viewports.Num() && Viewports[0]->Actor && Viewports[0]->Actor->DefaultFOV >= 60.f)
        Base = Viewports[0]->Actor->DefaultFOV;
    return FString::Printf(TEXT("%d"), Clamp(static_cast<INT>(Base / 5.f + 0.5f) * 5, 70, 120));
}

// applies what the last session saved. the window opens at the saved size, so only the rest is set here.
void UPortClient::LoadVideoSettings()
{
    ApplyViewSettings();
    FrameLimit = appAtoi(*ReadVideoSetting(TEXT("FrameLimit"), TEXT("0")));
    port::gfx::SetFramesAhead(appAtoi(*ReadVideoSetting(TEXT("FramesAhead"), TEXT("1"))));
#ifdef __vita__
    // the vita has no video options menu and always runs without vsync
    port::gfx::SetVSync(false);
    return;
#endif
    port::gfx::SetVSync(ReadVideoSetting(TEXT("VSync"), TEXT("ON")) == TEXT("ON"));
    ApplyHDR();
    ApplyAntiAliasing();
#ifdef _WIN32
    port::gfx::SetGamma(Gamma);
#endif
#ifdef _WIN32
    // the world's draws are done and the hud is next: the anti-aliasing runs here, so the hud stays sharp
    GPortSceneDone = port::gfx::SceneDone;
    GPortSceneBegin = port::gfx::SetSceneCamera;
#endif
    if (ReadVideoSetting(TEXT("DisplayMode"), TEXT("WINDOWED")) == TEXT("FULLSCREEN"))
        port::gfx::SetFullscreen(true);
}

FString UPortClient::GetVideoSetting(const FString& Key)
{
    if (Key == TEXT("DisplayMode"))
        return port::gfx::IsFullscreen() ? TEXT("FULLSCREEN") : TEXT("WINDOWED");
    if (Key == TEXT("AspectRatio"))
        return ReadVideoSetting(TEXT("AspectRatio"), *DefaultAspectText());
    if (Key == TEXT("Resolution"))
        return FString::Printf(TEXT("%d X %d"), WindowedViewportX, WindowedViewportY);
    if (Key == TEXT("FrameLimit"))
        return FrameLimit ? FString::Printf(TEXT("%d"), FrameLimit) : FString(TEXT("UNLIMITED"));
    if (Key == TEXT("VSync"))
        return ReadVideoSetting(TEXT("VSync"), TEXT("ON"));
    if (Key == TEXT("FramesAhead"))
        return ReadVideoSetting(TEXT("FramesAhead"), TEXT("1"));
    if (Key == TEXT("HDR"))
        return ReadVideoSetting(TEXT("HDR"), TEXT("OFF"));
    if (Key == TEXT("AA"))
        return ReadVideoSetting(TEXT("AA"), TEXT("OFF"));
    if (Key == TEXT("Upscaler"))
        return ReadVideoSetting(TEXT("Upscaler"), TEXT("OFF"));
    if (Key == TEXT("SSAA"))
        return ReadVideoSetting(TEXT("SSAA"), TEXT("OFF"));
    if (Key == TEXT("Anisotropy"))
        return AnisotropyLevel() > 1 ? FString::Printf(TEXT("%dX"), AnisotropyLevel()) : FString(TEXT("OFF"));
    // the device in use stays until the next start; this is the one the next start uses
    if (Key == TEXT("RenderDevice"))
        return ReadVideoSetting(TEXT("RenderDevice"), TEXT("VULKAN"));
    if (Key == TEXT("FOV"))
        return ReadVideoSetting(TEXT("FOV"), *DefaultFovText());
    if (Key == TEXT("CrosshairSize"))
        return ReadVideoSetting(TEXT("CrosshairSize"), TEXT("100%"));
    if (Key == TEXT("Rumble"))
        return ReadVideoSetting(TEXT("Rumble"), TEXT("100%"));
    return TEXT("");
}

void UPortClient::SetVideoSetting(const FString& Key, const FString& Value)
{
    if (Key == TEXT("DisplayMode"))
    {
        port::gfx::SetFullscreen(Value == TEXT("FULLSCREEN"));
        WriteVideoSetting(TEXT("DisplayMode"), Value);
    }
    else if (Key == TEXT("AspectRatio"))
    {
        WriteVideoSetting(TEXT("AspectRatio"), Value);
    }
    else if (Key == TEXT("Resolution"))
    {
        const INT X = appAtoi(*Value);
        const INT Split = Value.InStr(TEXT("X"));
        const INT Y = Split >= 0 ? appAtoi(*Value.Mid(Split + 1)) : 0;
        SetResolution(X, Y);
        WriteVideoSetting(TEXT("ResX"), FString::Printf(TEXT("%d"), X));
        WriteVideoSetting(TEXT("ResY"), FString::Printf(TEXT("%d"), Y));
    }
    else if (Key == TEXT("FrameLimit"))
    {
        FrameLimit = appAtoi(*Value);
        WriteVideoSetting(TEXT("FrameLimit"), FString::Printf(TEXT("%d"), FrameLimit));
    }
    else if (Key == TEXT("VSync"))
    {
        port::gfx::SetVSync(Value == TEXT("ON"));
        WriteVideoSetting(TEXT("VSync"), Value);
    }
    else if (Key == TEXT("HDR"))
    {
        WriteVideoSetting(TEXT("HDR"), Value);
        ApplyHDR();
    }
    else if (Key == TEXT("AA") || Key == TEXT("Upscaler") || Key == TEXT("SSAA") || Key == TEXT("Anisotropy"))
    {
        WriteVideoSetting(*Key, Value);
        ApplyAntiAliasing();
    }
    else if (Key == TEXT("RenderDevice"))
    {
        // read at the next start, before the window opens
        WriteVideoSetting(TEXT("RenderDevice"), Value);
    }
    else if (Key == TEXT("FramesAhead"))
    {
        port::gfx::SetFramesAhead(appAtoi(*Value));
        WriteVideoSetting(TEXT("FramesAhead"), Value);
    }
    else if (Key == TEXT("FOV") || Key == TEXT("CrosshairSize"))
    {
        WriteVideoSetting(*Key, Value);
        ApplyViewSettings();
    }
    else if (Key == TEXT("Rumble"))
    {
        WriteVideoSetting(TEXT("Rumble"), Value);
        GRumbleScale = -1.f;
        // a pad running an effect at the old strength follows the new one at once; OFF stops it
        if (RumbleScale() <= 0.f)
            for (INT i = 0; i < 4; i++)
                StopRumble(i);
    }
}

// port: PORTMATINFO. a material and everything under it, with each setting that differs from its class's default, for
// finding which material a wrongly drawn surface uses
static void PortDumpMaterial(UObject* Object, INT Depth, TArray<UObject*>& Seen)
{
    FString Indent;
    for (INT i = 0; i < Depth; i++)
        Indent += TEXT("  ");
    if (!Object)
        return;
    INT SeenAt;
    if (Seen.FindItem(Object, SeenAt) || Depth > 12)
    {
        GLog->Logf(TEXT("PortMat: %s%s %s (above)"), *Indent, Object->GetClass()->GetName(), Object->GetPathName());
        return;
    }
    Seen.AddItem(Object);
    GLog->Logf(TEXT("PortMat: %s%s %s"), *Indent, Object->GetClass()->GetName(), Object->GetPathName());
    UClass* Class = Object->GetClass();
    BYTE* Data = reinterpret_cast<BYTE*>(Object);
    BYTE* Defaults = Class->Defaults.Num() ? Class->Defaults.GetData() : nullptr;
    static TCHAR Buffer[4096];
    TArray<UObject*> Children;
    for (TFieldIterator<UProperty> It(Class); It; ++It)
    {
        UProperty* P = *It;
        // the object and material bookkeeping says nothing about how it draws
        if (P->GetOuter() == UObject::StaticClass())
            continue;
        for (INT i = 0; i < P->ArrayDim; i++)
        {
            const INT Offset = P->Offset + i * P->GetElementSize();
            if (Cast<UObjectProperty>(P))
            {
                UObject* Value = *reinterpret_cast<UObject**>(Data + Offset);
                if (Value && Value->IsA(UMaterial::StaticClass()))
                {
                    GLog->Logf(TEXT("PortMat: %s  %s%s ="), *Indent, P->GetName(), P->ArrayDim > 1 ? *FString::Printf(TEXT("[%d]"), i) : TEXT(""));
                    PortDumpMaterial(Value, Depth + 2, Seen);
                    continue;
                }
            }
            Buffer[0] = 0;
            const UBOOL bDefaultsFit = Defaults && Offset + P->GetElementSize() <= Class->Defaults.Num();
            if (!P->ExportText(i, Buffer, Data, bDefaultsFit ? Defaults : nullptr, 0))
                continue;
            Buffer[ARRAY_COUNT(Buffer) - 1] = 0;
            GLog->Logf(TEXT("PortMat: %s  %s%s=%s"), *Indent, P->GetName(), P->ArrayDim > 1 ? *FString::Printf(TEXT("[%d]"), i) : TEXT(""), Buffer);
        }
    }
}

// port: PORTMATINFO. what the view looks at: the actor, its mesh and the material hit, each dumped
static void PortMatInfo(UViewport* Viewport)
{
    APlayerController* PC = Viewport ? Viewport->Actor : nullptr;
    if (!PC || !PC->XLevel)
    {
        GLog->Logf(TEXT("PortMat: no player"));
        return;
    }
    FVector Eye = PC->Location;
    if (PC->Pawn)
        Eye = PC->Pawn->Location + FVector(0.f, 0.f, PC->Pawn->EyeHeight);
    const FVector End = Eye + PC->Rotation.Vector() * 4000.f;
    FCheckResult Hit(1.f);
    // as script Trace with actors (0xbf | 0x1000) but not pawns, so a squadmate in the way is not the answer. not 0x100:
    // with it SingleLineCheck drops some level surfaces after asking for a single result, so the hit was lost.
    PC->XLevel->SingleLineCheck(Hit, PC->Pawn ? static_cast<AActor*>(PC->Pawn) : static_cast<AActor*>(PC), End, Eye, 0xbe | 0x1000,
        FVector(0.f, 0.f, 0.f));
    if (!Hit.Actor)
    {
        GLog->Logf(TEXT("PortMat: nothing within 4000 units of %.0f %.0f %.0f looking %d %d"), Eye.X, Eye.Y, Eye.Z, PC->Rotation.Pitch & 0xffff,
            PC->Rotation.Yaw & 0xffff);
        return;
    }
    GLog->Logf(TEXT("PortMat: ---- hit %s (%s) at %.0f %.0f %.0f, item %d"), Hit.Actor->GetName(), Hit.Actor->GetClass()->GetName(), Hit.Location.X,
        Hit.Location.Y, Hit.Location.Z, Hit.Item);
    TArray<UObject*> Seen;
    if (Hit.Material)
    {
        GLog->Logf(TEXT("PortMat: material hit:"));
        PortDumpMaterial(Hit.Material, 1, Seen);
    }
    if (Hit.Actor->StaticMesh)
    {
        UStaticMesh* Mesh = Hit.Actor->StaticMesh;
        GLog->Logf(TEXT("PortMat: static mesh %s, %d materials"), Mesh->GetPathName(), Mesh->Materials.Num());
        for (INT i = 0; i < Mesh->Materials.Num(); i++)
        {
            UMaterial* Material = Hit.Actor->GetSkin(i);
            if (!Material)
                Material = Mesh->Materials[i].Material;
            GLog->Logf(TEXT("PortMat: section %d:"), i);
            PortDumpMaterial(Material, 1, Seen);
        }
    }
    for (INT i = 0; i < Hit.Actor->Skins.Num(); i++)
    {
        INT SeenAt;
        if (Hit.Actor->Skins[i] && !Seen.FindItem(Hit.Actor->Skins[i], SeenAt))
        {
            GLog->Logf(TEXT("PortMat: skin %d:"), i);
            PortDumpMaterial(Hit.Actor->Skins[i], 1, Seen);
        }
    }
    GLog->Logf(TEXT("PortMat: ----"));
}

// port: PORTSKYINFO. each sky zone's fog and light, and every actor in it with how it is lit and what it draws with
static void PortSkyInfo(UViewport* Viewport)
{
    APlayerController* PC = Viewport ? Viewport->Actor : nullptr;
    if (!PC || !PC->XLevel)
    {
        GLog->Logf(TEXT("PortSky: no player"));
        return;
    }
    ULevel* Level = PC->XLevel;
    TArray<UObject*> Seen;
    INT Found = 0;
    for (INT i = 0; i < Level->Actors.Num(); i++)
    {
        ASkyZoneInfo* Sky = Cast<ASkyZoneInfo>(Level->Actors[i]);
        if (!Sky)
            continue;
        Found++;
        const INT Zone = Sky->Region.ZoneNumber;
        GLog->Logf(TEXT("PortSky: ---- %s (%s) zone %d at %.0f %.0f %.0f"), Sky->GetName(), Sky->GetClass()->GetName(), Zone, Sky->Location.X,
            Sky->Location.Y, Sky->Location.Z);
        AZoneInfo* ZoneActor = Cast<AZoneInfo>(Level->GetZoneActor(Zone));
        if (ZoneActor)
            GLog->Logf(TEXT("PortSky: zone actor %s fog %d clear %d colour R%d G%d B%d A%d from %.0f to %.0f ambient bright %d hue %d sat %d"),
                ZoneActor->GetName(), ZoneActor->bDistanceFog ? 1 : 0, ZoneActor->bClearToFogColor ? 1 : 0, ZoneActor->DistanceFogColor.R,
                ZoneActor->DistanceFogColor.G, ZoneActor->DistanceFogColor.B, ZoneActor->DistanceFogColor.A, ZoneActor->DistanceFogStart,
                ZoneActor->DistanceFogEnd, ZoneActor->AmbientBrightness, ZoneActor->AmbientHue, ZoneActor->AmbientSaturation);
        PortDumpMaterial(Sky, 1, Seen);
        // the level's own surfaces in the sky zone, each material once, with the surface flags it is drawn with
        if (Level->Model)
        {
            TArray<UMaterial*> SurfMaterials;
            for (INT n = 0; n < Level->Model->Nodes.Num(); n++)
            {
                const FBspNode& Node = Level->Model->Nodes[n];
                if (Node.iZone[0] != Zone && Node.iZone[1] != Zone)
                    continue;
                const FBspSurf& Surf = Level->Model->Surfs[Node.iSurf];
                INT At;
                if (!Surf.Material || SurfMaterials.FindItem(Surf.Material, At))
                    continue;
                SurfMaterials.AddItem(Surf.Material);
                GLog->Logf(TEXT("PortSky: bsp surface flags %08x:"), Surf.PolyFlags);
                PortDumpMaterial(Surf.Material, 2, Seen);
            }
        }
        for (INT j = 0; j < Level->Actors.Num(); j++)
        {
            AActor* Actor = Level->Actors[j];
            if (!Actor || Actor == Sky || Actor->Region.ZoneNumber != Zone || Actor->bHidden || Actor->DrawType == 0)
                continue;
            GLog->Logf(TEXT("PortSky: actor %s (%s) drawtype %d style %d unlit %d ambientglow %d scaleglow %.2f mesh %s"), Actor->GetName(),
                Actor->GetClass()->GetName(), Actor->DrawType, Actor->Style, Actor->bUnlit ? 1 : 0, Actor->AmbientGlow, Actor->ScaleGlow,
                Actor->StaticMesh ? Actor->StaticMesh->GetPathName() : TEXT("-"));
            if (Actor->StaticMesh)
            {
                for (INT k = 0; k < Actor->StaticMesh->Materials.Num(); k++)
                {
                    UMaterial* Material = Actor->GetSkin(k);
                    if (!Material)
                        Material = Actor->StaticMesh->Materials[k].Material;
                    GLog->Logf(TEXT("PortSky:  section %d:"), k);
                    PortDumpMaterial(Material, 2, Seen);
                }
            }
            for (INT k = 0; k < Actor->Skins.Num(); k++)
            {
                INT SeenAt;
                if (Actor->Skins[k] && !Seen.FindItem(Actor->Skins[k], SeenAt))
                {
                    GLog->Logf(TEXT("PortSky:  skin %d:"), k);
                    PortDumpMaterial(Actor->Skins[k], 2, Seen);
                }
            }
        }
    }
    GLog->Logf(TEXT("PortSky: ---- %d sky zones"), Found);
}

UBOOL UPortClient::Exec(const TCHAR* Cmd, FOutputDevice& Ar)
{
    const TCHAR* Str = Cmd;
    if (ParseCommand(&Str, TEXT("PORTMATINFO")))
    {
        PortMatInfo(Viewports.Num() ? Viewports[0] : nullptr);
        return 1;
    }
    if (ParseCommand(&Str, TEXT("PORTSKYINFO")))
    {
        PortSkyInfo(Viewports.Num() ? Viewports[0] : nullptr);
        return 1;
    }
    if (ParseCommand(&Str, TEXT("ADDSPLIT")))
    {
        INT Index = 0;
        if (!Parse(Str, TEXT("INDEX="), Index))
        {
            GLog->Logf(TEXT("ADDSPLIT failed, gamepad index not specified!"));
            return 1;
        }
        ULevel* Level = Cast<UGameEngine>(Engine)->GLevel;
        if (Level->GetLevelInfo()->NetMode == 3 /* NM_Client */)
        {
            GLog->Logf(TEXT("UXboxClient::OpenNewViewport with NM_Client!"));
            Level->Exec(*FString::Printf(TEXT("NETSPLIT GAMEPAD=%d"), Index), *GLog);
            return 1;
        }
        FURL DefaultURL(nullptr);
        DefaultURL.LoadURLConfig(TEXT("DefaultPlayer"), TEXT("User"));
        FURL URL(&DefaultURL, Str, TRAVEL_Partial);
        URL.AddOption(TEXT("WasInvited=true"));
        OpenNewViewport(URL);
        Viewports[Viewports.Num() - 1]->GamePadIndex = (BYTE)Index;
        UpdateViewports();
        return 1;
    }
    if (ParseCommand(&Str, TEXT("CLEARSPLIT")))
    {
        FullscreenViewport = -1;
        for (INT i = 1; i < Viewports.Num(); i++)
            Viewports[i]->UnknownD8 = 1;
        return 1;
    }
    if (ParseCommand(&Str, TEXT("DEFAULTGAMEPAD")))
    {
        Ar.Logf(TEXT("%u"), (DWORD)Viewports[0]->GamePadIndex);
        return 1;
    }
    if (ParseCommand(&Str, TEXT("FULLSCREENVIEWPORT")))
    {
        FullscreenViewport = appAtoi(Str);
        UpdateViewports();
        return 1;
    }
    if (ParseCommand(&Str, TEXT("NUMVIEWPORTS")))
    {
        Ar.Logf(TEXT("%u"), (DWORD)Viewports.Num());
        return 1;
    }
    // port: the size the game draws at, as "SETRES 1280x720"; the window scales the image to fit
    if (ParseCommand(&Str, TEXT("SETRES")))
    {
        const INT X = appAtoi(Str);
        const TCHAR* Text = appStrchr(Str, 'x');
        if (!Text)
            Text = appStrchr(Str, 'X');
        const INT Y = Text ? appAtoi(Text + 1) : 0;
        SetResolution(X, Y);
        return 1;
    }
    // port: the sound options' headphones setting. HRTF answers whether the transfer function file was found, GET HEADPHONES
    // whether the option is on, and HEADPHONES 1 or 0 turns it on or off at once.
    if (ParseCommand(&Str, TEXT("PORTAUDIO")))
    {
        if (ParseCommand(&Str, TEXT("HRTF")))
        {
            Ar.Log(PortHeadphonesAvailable() ? TEXT("1") : TEXT("0"));
            return 1;
        }
        if (ParseCommand(&Str, TEXT("GET")))
        {
            Ar.Log(PortHeadphonesOn() ? TEXT("1") : TEXT("0"));
            return 1;
        }
        if (ParseCommand(&Str, TEXT("HEADPHONES")))
        {
            PortHeadphonesSet(appAtoi(Str) != 0);
            return 1;
        }
        return 1;
    }
    // port: the main menu's options list asks for the controls page without its tabs
    if (ParseCommand(&Str, TEXT("PORTHELMET")))
    {
        GPortHelmetForce = appAtoi(Str);
        return 1;
    }
    if (ParseCommand(&Str, TEXT("PORTUI")))
    {
        if (ParseCommand(&Str, TEXT("CONTROLSONLY")))
            GPortControlsOnly = appAtoi(Str) != 0;
        return 1;
    }
    // port: what the video options menu reads and changes. GET answers with the value as the menu shows it.
    if (ParseCommand(&Str, TEXT("PORTVIDEO")))
    {
        if (ParseCommand(&Str, TEXT("GET")))
        {
            Ar.Log(*GetVideoSetting(Trimmed(Str)));
            return 1;
        }
        if (ParseCommand(&Str, TEXT("SET")))
        {
            FString Key;
            if (ParseToken(Str, Key, 0))
                SetVideoSetting(Key, Trimmed(Str));
            return 1;
        }
        // whether the options menu offers video options at all
        if (ParseCommand(&Str, TEXT("AVAILABLE")))
        {
#ifdef __vita__
            Ar.Log(TEXT("0"));
#else
            Ar.Log(TEXT("1"));
#endif
            return 1;
        }
        // whether the game options menu offers the frames ahead setting
        if (ParseCommand(&Str, TEXT("FRAMESAHEAD")))
        {
            Ar.Log(port::gfx::FramesAheadAvailable() ? TEXT("1") : TEXT("0"));
            return 1;
        }
        if (ParseCommand(&Str, TEXT("RESOLUTIONS")))
        {
            Ar.Log(*VideoResolutions(Trimmed(Str)));
            return 1;
        }
        // the upscalers this card runs, one comma separated line: FSR 3.1 and FSR 4 are left out where they cannot run
        if (ParseCommand(&Str, TEXT("UPSCALERS")))
        {
            FString List = TEXT("OFF,FSR 1.0");
#ifdef _WIN32
            static const TCHAR* Generations[2] = {TEXT("FSR 3.1"), TEXT("FSR 4")};
            static const TCHAR* Presets[5] = {TEXT("NATIVE"), TEXT("QUALITY"), TEXT("BALANCED"), TEXT("PERFORMANCE"), TEXT("ULTRA PERF")};
            for (INT Generation = 0; Generation < 2; Generation++)
            {
                for (INT Preset = 0; Preset < 5; Preset++)
                {
                    if (port::gfx::UpscalerAvailable(2 + Generation * 5 + Preset))
                        List += FString::Printf(TEXT(",%s %s"), Generations[Generation], Presets[Preset]);
                }
            }
#endif
            Ar.Log(*List);
            return 1;
        }
        // the value restore defaults picks, which follows the host's screen
        if (ParseCommand(&Str, TEXT("DEFAULT")))
        {
            const FString Key = Trimmed(Str);
            if (Key == TEXT("DisplayMode"))
                Ar.Log(TEXT("WINDOWED"));
            else if (Key == TEXT("AspectRatio"))
                Ar.Log(*DefaultAspectText());
            else if (Key == TEXT("Resolution"))
                Ar.Log(*DefaultResolutionText());
            else if (Key == TEXT("FrameLimit"))
                Ar.Log(TEXT("UNLIMITED"));
            else if (Key == TEXT("VSync"))
                Ar.Log(TEXT("ON"));
            else if (Key == TEXT("HDR") || Key == TEXT("AA") || Key == TEXT("Upscaler") || Key == TEXT("SSAA"))
                Ar.Log(TEXT("OFF"));
            else if (Key == TEXT("Anisotropy"))
                Ar.Log(TEXT("16X"));
            else if (Key == TEXT("FramesAhead"))
                Ar.Log(TEXT("1"));
            else if (Key == TEXT("RenderDevice"))
                Ar.Log(TEXT("VULKAN"));
            else if (Key == TEXT("FOV"))
                Ar.Log(*DefaultFovText());
            else if (Key == TEXT("CrosshairSize"))
                Ar.Log(TEXT("100%"));
            else if (Key == TEXT("Rumble"))
                Ar.Log(TEXT("100%"));
            return 1;
        }
        return 0;
    }
    if (ParseCommand(&Str, TEXT("TOGGLEFULLSCREEN")))
    {
        port::gfx::SetFullscreen(!port::gfx::IsFullscreen());
        return 1;
    }
    // port: the xbox client's rumble commands. The game's scripts and menus send them.
    if (ParseCommand(&Str, TEXT("NOTIFY_LEVEL_CHANGE")))
    {
        for (INT i = 0; i < 4; i++)
            StopRumble(i);
        return 1;
    }
    if (ParseCommand(&Str, TEXT("RUMBLE")))
    {
        bRumbleOn = appAtoi(Str) == 1;
        if (!bRumbleOn)
            for (INT i = 0; i < 4; i++)
                StopRumble(i);
        return 1;
    }
    if (ParseCommand(&Str, TEXT("TOGGLERUMBLE")))
    {
        bRumbleOn = !bRumbleOn;
        if (!bRumbleOn)
            for (INT i = 0; i < 4; i++)
                StopRumble(i);
        return 1;
    }
    if (ParseCommand(&Str, TEXT("SetRumbleFX")))
    {
        INT Pad = appAtoi(Str);
        FLOAT LeftIntensity = 0.f, LeftTime = 0.f, RightIntensity = 0.f, RightTime = 0.f;
        Parse(Str, TEXT("PAD="), Pad);
        Parse(Str, TEXT("LI="), LeftIntensity);
        Parse(Str, TEXT("LT="), LeftTime);
        Parse(Str, TEXT("RI="), RightIntensity);
        Parse(Str, TEXT("RT="), RightTime);
        SetRumbleFX(static_cast<BYTE>(Pad & 3), LeftIntensity, LeftTime, RightIntensity, RightTime);
        return 1;
    }
    return UClient::Exec(Cmd, Ar);
}

// as the xbox's 0x00237dd8: pads no view owns are read here, views marked for removal go, and the views draw
// with fullscreen menus over the plain ones, presenting after the last
// as the xbox's 0x00235ce3, except that the pc's own switch decides whether pads rumble, not the player's flag (the pc game never
// sets it), and a weaker effect does not cut a stronger one short. A strength of 0 (or no time) takes the motor's effect away.
void UPortClient::SetRumbleFX(BYTE Pad, FLOAT LeftIntensity, FLOAT LeftTime, FLOAT RightIntensity, FLOAT RightTime)
{
    if (Pad >= 4 || !bRumbleOn)
        return;
    FPad& State = Pads[Pad];
    if (!(LeftIntensity > 0.f) || !(LeftTime > 0.f) || State.LeftTime <= 0.f || LeftIntensity >= State.LeftIntensity)
    {
        State.LeftIntensity = Clamp(LeftIntensity, 0.f, 1.f);
        State.LeftTime = Max(LeftTime, 0.f);
    }
    if (!(RightIntensity > 0.f) || !(RightTime > 0.f) || State.RightTime <= 0.f || RightIntensity >= State.RightIntensity)
    {
        State.RightIntensity = Clamp(RightIntensity, 0.f, 1.f);
        State.RightTime = Max(RightTime, 0.f);
    }
}

// as the xbox's 0x00235d6e: both motors off now
void UPortClient::StopRumble(INT Pad)
{
    if (Pad < 0 || Pad >= 4)
        return;
    FPad& State = Pads[Pad];
    State.LeftIntensity = State.RightIntensity = 0.f;
    State.LeftTime = State.RightTime = 0.f;
    if (State.SentLeft || State.SentRight)
    {
        State.SentLeft = State.SentRight = 0;
        port::SetRumble(Pad, 0, 0, 0);
    }
}

// as the xbox's 0x00235e23: the running effects count down and the pad is told when they change. The host stops a motor by
// itself a quarter second after it was last told, so the pad is told again every tenth of a second while it runs.
void UPortClient::TickRumble()
{
    const DOUBLE Now = appSeconds();
    FLOAT Delta = LastRumbleTime > 0.0 ? static_cast<FLOAT>(Now - LastRumbleTime) : 0.f;
    LastRumbleTime = Now;
    if (!(Delta > 0.f) || Delta > 0.5f)
        Delta = 0.f;
    const FLOAT Scale = RumbleScale();

    for (INT PadIndex = 0; PadIndex < 4; PadIndex++)
    {
        FPad& State = Pads[PadIndex];
        if (!State.SentLeft && !State.SentRight && State.LeftTime <= 0.f && State.RightTime <= 0.f)
            continue;

        // the view that owns the pad, else the first, to know whether the game is running or paused
        UViewport* Viewport = nullptr;
        for (INT i = 0; i < Viewports.Num() && !Viewport; i++)
            if (Viewports[i] && Viewports[i]->GamePadIndex == PadIndex)
                Viewport = Viewports[i];
        for (INT i = 0; i < Viewports.Num() && !Viewport; i++)
            Viewport = Viewports[i];
        APlayerController* Actor = Viewport ? Viewport->Actor : nullptr;
        AActor* Target = Actor ? Actor->GetViewTarget() : nullptr;
        // pad 0 shares the player with the keyboard and mouse: while they were the last thing used (GPortPadInput clear) the pad is
        // not in the player's hands, so it stays still. other pads belong to other players, with no keyboard.
        const UBOOL bPadIdle = PadIndex == 0 && !GPortPadInput;
        if (!bRumbleOn || bPadIdle || !Actor || !Actor->Player || (Target && Target->XLevel && Target->XLevel->IsPaused()))
        {
            State.LeftIntensity = 0.f;
            State.RightIntensity = 0.f;
        }

        State.LeftTime = Max(State.LeftTime - Delta, 0.f);
        State.RightTime = Max(State.RightTime - Delta, 0.f);
        if (State.LeftTime <= 0.f)
            State.LeftIntensity = 0.f;
        if (State.RightTime <= 0.f)
            State.RightIntensity = 0.f;

        // the xbox's left motor is the heavy one, as SDL's low frequency motor
        const DWORD Left = static_cast<DWORD>(Clamp(State.LeftIntensity * Scale, 0.f, 1.f) * 65535.f + 0.5f);
        const DWORD Right = static_cast<DWORD>(Clamp(State.RightIntensity * Scale, 0.f, 1.f) * 65535.f + 0.5f);
        const UBOOL bChanged = Left != State.SentLeft || Right != State.SentRight;
        if (bChanged || ((Left || Right) && Now - State.SentAt >= 0.1))
        {
            State.SentLeft = Left;
            State.SentRight = Right;
            State.SentAt = Now;
            port::SetRumble(PadIndex, Left, Right, (Left || Right) ? 250 : 0);
        }
    }
}

void UPortClient::Tick()
{
    if (port::QuitRequested() && !GIsRequestingExit)
        appRequestExit(0);
#ifdef _WIN32
    // the FSR quality modes draw at the window's size over the mode's factor; once the window has stayed one size for a moment
    // the game's resolution follows it. leaving them puts back the resolution the options saved.
    {
        static INT WantX, WantY, Stable;
        static UBOOL bWasActive = 0;
        if (GFsrFactor > 1.f)
        {
            INT OutW = 0, OutH = 0;
            port::gfx::GetOutputSize(&OutW, &OutH);
            if (OutW > 0 && OutH > 0)
            {
                const INT X = Max(320, (static_cast<INT>(OutW / GFsrFactor + 0.5f) + 1) & ~1);
                const INT Y = Max(240, (static_cast<INT>(OutH / GFsrFactor + 0.5f) + 1) & ~1);
                if (X != WantX || Y != WantY)
                {
                    WantX = X;
                    WantY = Y;
                    Stable = 0;
                }
                else if (Stable < 1000)
                    Stable++;
                if (Stable == 12 && (X != WindowedViewportX || Y != WindowedViewportY))
                {
                    port::gfx::SetKeepWindowSize(true);
                    SetResolution(X, Y);
                }
                bWasActive = 1;
            }
        }
        else if (bWasActive)
        {
            bWasActive = 0;
            WantX = WantY = Stable = 0;
            port::gfx::SetKeepWindowSize(false);
            int DefaultX, DefaultY;
            port::DefaultResolution(DefaultX, DefaultY);
            SetResolution(Max(320, appAtoi(*ReadVideoSetting(TEXT("ResX"), *FString::Printf(TEXT("%d"), DefaultX)))),
                Max(240, appAtoi(*ReadVideoSetting(TEXT("ResY"), *FString::Printf(TEXT("%d"), DefaultY)))));
        }
    }
    // the temporal anti-aliasing and the early resolve need one view
    port::gfx::SetSplitScreen(Viewports.Num() > 1);
#endif

    for (INT Pad = 0; Pad < 4; Pad++)
    {
        UBOOL bOwned = 0;
        for (INT i = 0; i < Viewports.Num(); i++)
        {
            if (Viewports[i]->GamePadIndex == Pad)
                bOwned = 1;
        }
        if (bOwned)
            continue;
        port::PadState State;
        port::ReadPad(Pad, &State);
        const FLOAT Scale = 1.f / 32768.f;
        Pads[Pad].LeftStick = FVector(State.LeftX * Scale, State.LeftY * Scale, 0.f);
        Pads[Pad].RightStick = FVector(State.RightX * Scale, State.RightY * Scale, 0.f);
        for (INT i = 0; i < 8; i++)
            Pads[Pad].Buttons[i] = State.Analog[i];
        for (INT i = 0; i < 8; i++)
            Pads[Pad].Buttons[8 + i] = (State.Digital & (1 << i)) ? 0xff : 0;
    }

    if (Viewports.Num() > 1)
    {
        UBOOL bFullscreenMenu = 0;
        for (INT i = 0; i < Viewports.Num(); i++)
        {
            UViewport* Viewport = Viewports[i];
            if (i != 0 && Viewport->UnknownD8 == 1)
            {
                Viewport->RenDev = nullptr;
                GLog->Logf(TEXT("!! Destroying viewport %d !!"), i);
                if (Viewport->Console)
                {
                    AMenu* Menu = Viewport->Console->CurMenu;
                    if (Menu)
                        Menu->XLevel->DestroyActor(Menu, 0);
                    RemoveInteraction(InteractionMaster, Viewport->Console);
                }
                delete Viewport;
                i--;
                UpdateViewports();
                if (Viewports.Num() > 0 && Viewports[0]->Actor && Viewports[0]->Actor->PlayerReplicationInfo)
                {
                    UGameEngine* GameEngine = CastChecked<UGameEngine>(Engine);
                    APlayerReplicationInfo* PRI = Viewports[0]->Actor->PlayerReplicationInfo;
                    GameEngine->LastURL.AddOption(*FString::Printf(TEXT("Character=%s"), *PRI->CharacterName));
                    GLog->Logf(TEXT("Updating LASTURL with new character: %s"), *PRI->CharacterName);
                }
                continue;
            }
            if (!bDrawingFullscreenMenu && Viewport->SizeX == WindowedViewportX && Viewport->SizeY == WindowedViewportY && Viewports.Num() > 1)
            {
                GLog->Logf(TEXT("*** Doh!  Lost a switch to mbDrawingFullscreenMenu!"));
                bDrawingFullscreenMenu = 1;
            }
            UConsole* Console = Viewports[i]->Console;
            if (bFullscreenMenu || (Console && Console->CurMenu && Console->CurMenu->bFullscreenOnly))
                bFullscreenMenu = 1;
        }
        if (bFullscreenMenu != bDrawingFullscreenMenu)
        {
            UpdateViewports();
            bDrawingFullscreenMenu = bFullscreenMenu;
        }
    }

    TArray<UViewport*> DrawList;
    for (INT i = 0; i < Viewports.Num(); i++)
    {
        UViewport* Viewport = Viewports[i];
        if (!Viewport->Actor || !Viewport->SizeX || !Viewport->SizeY || Viewport->UnknownD8 == 1)
            continue;
        UConsole* Console = Cast<UConsole>(Viewport->Console);
        AMenu* Menu = Console ? Console->CurMenu : nullptr;
        if (!Menu || !Menu->bFullscreenOnly)
        {
            DrawList.Insert(0, 1, sizeof(UViewport*));
            DrawList[0] = Viewport;
            continue;
        }
        INT Slot = 0;
        for (; Slot < DrawList.Num(); Slot++)
        {
            UConsole* OtherConsole = Cast<UConsole>(DrawList[Slot]->Console);
            AMenu* Other = OtherConsole ? OtherConsole->CurMenu : nullptr;
            if (!Other || !Other->bFullscreenOnly)
                continue;
            if (Other->FullscreenPriority == Menu->FullscreenPriority && Other->FullscreenPriority < 0)
            {
                if (Other->FullScreenOnlyTime > Menu->FullScreenOnlyTime)
                {
                    MenuHandleInputBack(Menu);
                    DrawList.Insert(0, 1, sizeof(UViewport*));
                    DrawList[0] = Viewport;
                }
                else
                {
                    MenuHandleInputBack(Other);
                    DrawList.AddItem(Viewport);
                }
                break;
            }
            if (Other->FullscreenPriority > Menu->FullscreenPriority)
            {
                DrawList.Insert(Slot, 1, sizeof(UViewport*));
                DrawList[Slot] = Viewport;
                break;
            }
        }
        if (Slot == DrawList.Num())
            DrawList.AddItem(Viewport);
    }

    for (INT i = 0; i < DrawList.Num(); i++)
    {
        UViewport* Viewport = DrawList[i];
        Viewport->UnknownDD = 0;
        if (i == 0)
            Viewport->UnknownDD = 1;
        if (i == DrawList.Num() - 1)
            Viewport->UnknownDD |= 4;
        Engine->Draw(Viewport, i == DrawList.Num() - 1, nullptr, nullptr);
    }
    // as the xbox: the rumble runs on the game's time and is left alone in a split screen
    {
        ULevel* Level = Cast<UGameEngine>(Engine) ? static_cast<UGameEngine*>(Engine)->GLevel : nullptr;
        if (Level && Level->GetLevelInfo() && !Level->GetLevelInfo()->IsSplitScreen())
            TickRumble();
    }
    RunExecSequence(Engine);
    RunLightDebugAuto(Engine);
    RunAutoTest(Engine, Viewports.Num() ? Viewports[0] : nullptr);
    RunAiTrace(Viewports.Num() ? Viewports[0] : nullptr);

    // port: the frame rate limit sleeps out the rest of each frame's time
    if (FrameLimit > 0)
    {
        const DOUBLE Period = 1.0 / FrameLimit;
        const DOUBLE Target = LastFrameEnd + Period;
        // sleep most of the wait and spin the last two milliseconds, since a sleep ends late by up to a millisecond or more
        for (;;)
        {
            const DOUBLE Left = Target - appSeconds();
            if (Left <= 0.0)
                break;
#ifdef _WIN32
            if (Left > 0.002)
                port::gfx::SleepPrecise(static_cast<FLOAT>(Left - 0.0015));
#else
            if (Left > 0.002)
                appSleep(static_cast<FLOAT>(Left - 0.0015));
#endif
        }
        // the next frame counts from when this one was due, so the lateness of one does not slow all after it; a frame
        // that ran more than a whole period over starts afresh
        const DOUBLE End = appSeconds();
        LastFrameEnd = End - Target > Period ? End : Target;
        return;
    }
    LastFrameEnd = appSeconds();
}

UViewport* UPortClient::NewViewport(const FName Name)
{
    return Cast<UPortViewport>(StaticConstructObject(UPortViewport::StaticClass(), this, Name));
}

// same steps as the xbox viewport, since the base has no Destroy of its own
void UPortViewport::Destroy()
{
    UClient* Client = static_cast<UClient*>(GetOuter());
    UAudioSubsystem* Audio = Client->Engine->Audio;
    if (Audio && Audio->Viewport == this)
    {
        Audio->SetViewport(nullptr);
        Client->Engine->Audio->Stop();
    }
    if (Input)
        delete Input;
    if (Console)
        delete Console;
    if (Canvas)
        delete Canvas;
    if (RenDev)
    {
        if (RenDev == Client->Engine->GRenDev)
            RenDev->Flush(this);
        else
        {
            RenDev->Exit(this);
            delete RenDev;
        }
        RenDev = nullptr;
    }
    Client->Viewports.RemoveItem(this);
    if (GIsRunning && Actor)
    {
        Actor->Player = nullptr;
        if (Actor->RendMap != 20 && Actor->RendMap != 21 && Actor->RendMap != 35)
            Actor->XLevel->DestroyActor(Actor, 1);
        Actor = nullptr;
    }
    UObject::Destroy();
}

// each save is a folder under UDATA in the save root; its name is hex so any save name is a legal folder name
static FString SaveFolderName(const FString& Name)
{
    FString Out;
    for (const TCHAR* C = *Name; *C; C++)
        Out += FString::Printf(TEXT("%02x"), static_cast<BYTE>(*C));
    return Out;
}

static FString SaveNameFromFolder(const FString& Folder)
{
    FString Out;
    const TCHAR* C = *Folder;
    while (C[0] && C[1])
    {
        const TCHAR Pair[3] = {C[0], C[1], 0};
        const TCHAR Char[2] = {static_cast<TCHAR>(strtol(Pair, nullptr, 16)), 0};
        Out += Char;
        C += 2;
    }
    return Out;
}

static const TCHAR* const GSaveFolder = TEXT("UDATA");

// containers are relative to the save root, as the game's callers expect
static FString SaveContainer(const FString& Folder)
{
    return FString(GSaveFolder) * *Folder;
}

static FString SaveHostPath(const FString& Container)
{
    return FString(*GSys->SavePath) * *Container;
}

static TArray<FString> FindSaveFolders()
{
    return GFileManager->FindFiles(*(SaveHostPath(GSaveFolder) * TEXT("*")), 0, 1);
}

UBOOL UPortClient::CreateSaveContainer(FString Name, FString& Container)
{
    Container = SaveContainer(SaveFolderName(Name));
    return GFileManager->MakeDirectory(*SaveHostPath(Container), 1);
}

UBOOL UPortClient::GetSaveContainer(FString Name, FString& Container)
{
    const FString Folder = SaveFolderName(Name);
    TArray<FString> Found = FindSaveFolders();
    for (INT i = 0; i < Found.Num(); i++)
    {
        if (appStricmp(*Found[i], *Folder) == 0)
        {
            Container = SaveContainer(Folder);
            return 1;
        }
    }
    return 0;
}

UBOOL UPortClient::GetSavesAndContainers(FString Path, TArray<FString>& Saves, TArray<FString>& Containers)
{
    TArray<FString> Found = FindSaveFolders();
    for (INT i = 0; i < Found.Num(); i++)
    {
        const FString Name = SaveNameFromFolder(Found[i]);
        if (appStrnicmp(*Name, *Path, Path.Len()) == 0)
        {
            Saves.AddItem(Name);
            Containers.AddItem(SaveContainer(Found[i]));
        }
    }
    return 1;
}

UBOOL UPortClient::DeleteSaveAndContainer(FString Name)
{
    const FString Host = SaveHostPath(SaveContainer(SaveFolderName(Name)));
    TArray<FString> Files = GFileManager->FindFiles(*(Host * TEXT("*")), 1, 0);
    for (INT i = 0; i < Files.Num(); i++)
        GFileManager->Delete(*(Host * *Files[i]), 0, 1);
    return GFileManager->DeleteDirectory(*Host);
}

void UPortClient::GetPadState(BYTE Pad, TArray<BYTE>& Buttons, FVector& LeftStick, FVector& RightStick)
{
    if (Pad >= 4 || !port::PadConnected(Pad))
        return;
    if (Buttons.Num() < 16)
        Buttons.AddZeroed(16 - Buttons.Num());
    for (INT i = 0; i < 16; i++)
        Buttons[i] = Pads[Pad].Buttons[i];
    LeftStick = Pads[Pad].LeftStick;
    RightStick = Pads[Pad].RightStick;
}

// port: the pc game's input ini has no controller bindings, so every pad key starts empty. a pad key with no binding gets
// one of these, which keeps the keyboard and mouse bindings as they are. keys 200 to 215 are the pad buttons (A, B, X, Y,
// black, white, left and right trigger, d-pad up, down, left and right, start, back, the two stick clicks); 240 and 241 are
// the left stick, 232 and 233 the right one, as the sticks are sent below.
static void InstallPadBindings(UInput* Input)
{
    // the d-pad selects weapons; with A held in the game it sends keys 244 to 247 (up, down, left, right) instead, which give
    // the squad orders
    static const struct { INT Key; const TCHAR* Command; } Defaults[] = {
        {200, TEXT("Jump")},
        {201, TEXT("Duck")},
        {202, TEXT("ForceReload")},
        {203, TEXT("Use | onrelease StopUse")},
        {204, TEXT("ThrowGrenade")},
        {205, TEXT("SwitchGrenade 6")},
        {206, TEXT("fov 0")},
        {207, TEXT("Fire | onrelease StopFire")},
        {208, TEXT("SwitchWeapon 4")},
        {209, TEXT("SwitchWeapon 1")},
        {210, TEXT("SwitchWeapon 2")},
        {211, TEXT("SwitchWeapon 3")},
        {212, TEXT("ShowMenu")},
        {213, TEXT("ShowGameStats")},
        {214, TEXT("ToggleHeadlamp")},
        {215, TEXT("AltFire")},
        {244, TEXT("SquadEngage")},
        {245, TEXT("CancelAllMarkers")},
        {246, TEXT("SetStanceOffensive")},
        {247, TEXT("SetStanceDefensive")},
        {240, TEXT("Axis aStrafe Speed=1200")},
        {241, TEXT("Axis aBaseY Speed=1200")},
        {232, TEXT("Axis aTurn Speed=700")},
        {233, TEXT("Axis aLookUp Speed=500")},
    };
    // the earlier layouts' defaults, which got saved into the user's input ini; a key still holding one of them moves to
    // the new default, while a binding the player made themselves is kept
    static const struct { INT Key; const TCHAR* Command; } Old[] = {
        {200, TEXT("Use | onrelease StopUse")},
        {201, TEXT("AltFire")}, {201, TEXT("Duck")},
        {202, TEXT("Use | onrelease StopUse")},
        {203, TEXT("Jump")}, {203, TEXT("ForceReload")}, {203, TEXT("NextWeapon")},
        {204, TEXT("SwitchGrenade 6")},
        {205, TEXT("AltFire")}, {205, TEXT("ToggleHeadlamp")},
        {206, TEXT("ThrowGrenade")},
        {208, TEXT("SetStanceOffensive")}, {208, TEXT("SquadEngage")},
        {209, TEXT("CancelAllMarkers")},
        {210, TEXT("SetStanceDefensive")}, {210, TEXT("SetStanceOffensive")},
        {211, TEXT("SquadEngage")}, {211, TEXT("SetStanceDefensive")},
        {214, TEXT("Walking")}, {214, TEXT("Duck")},
        {215, TEXT("ToggleHeadlamp")}, {215, TEXT("SwitchGrenade 6")},
        {244, TEXT("SwitchWeapon 4")}, {245, TEXT("SwitchWeapon 1")}, {246, TEXT("SwitchWeapon 2")}, {247, TEXT("SwitchWeapon 3")},
    };
    for (const auto& Binding : Defaults)
    {
        FString& Current = Input->Bindings[Binding.Key];
        UBOOL bReplace = !Current.Len();
        for (const auto& Previous : Old)
        {
            if (Previous.Key == Binding.Key && Current == Previous.Command)
                bReplace = 1;
        }
        if (bReplace)
            Current = Binding.Command;
    }
}

// the xbox stick response at 0x23830d: dead zone, then eight (x, y) pairs, then exponent and scale
static void ApplyStickCurve(FLOAT& Value, FLOAT Direction, const FLOAT* Points, FLOAT DeadZone, FLOAT Ramp, FLOAT* Timer, FLOAT Exponent, FLOAT Scale)
{
    const FLOAT Sign = Value >= 0.f ? 1.f : -1.f;
    FLOAT Magnitude = Value * Sign;
    FLOAT Dir = fabsf(Direction);
    if (Dir != 0.f)
        Magnitude /= Dir;
    if (!(DeadZone < Magnitude))
    {
        Value = 0.f;
        return;
    }
    FLOAT PrevX = 0.f, PrevY = 0.f;
    for (INT i = 0; i < 8; i++)
    {
        const FLOAT X = Points[i * 2];
        FLOAT Y = Points[i * 2 + 1];
        if (Magnitude <= X || 1.f <= X)
        {
            if (1.f <= X && X < Magnitude)
                Magnitude = X;
            if (X != PrevX)
            {
                if (Dir == 0.f)
                    Dir = 1.f;
                const FLOAT T = (Magnitude - PrevX) / (X - PrevX);
                Y = (1.f - T) * PrevY + T * Y;
                if (X < 1.f || Ramp <= 0.f)
                {
                    if (Timer)
                        *Timer = 0.f;
                }
                else if (Timer && *Timer < Ramp)
                {
                    Y = *Timer / Ramp * (Y - PrevY) + PrevY;
                }
                if (Exponent != 1.f)
                    Y = powf(Y, Exponent);
                Value = Y * Sign * Dir * Scale;
                return;
            }
        }
        PrevX = X;
        PrevY = Y;
    }
    if (Exponent != 1.f)
        Magnitude = powf(Magnitude, Exponent);
    Value = Magnitude * Sign * Dir * Scale;
}

// as the xbox's 0x00235c22: frees the controllers that viewports claim, for pad selection to run again
void UPortClient::DisassociateViewportPads()
{
    for (INT i = 0; i < Viewports.Num(); i++)
    {
        UViewport* Viewport = Viewports[i];
        if (Viewport->GamePadIndex < 0xfb)
        {
            for (INT j = 0; j < 16; j++)
                Pads[Viewport->GamePadIndex].Buttons[j] = 0;
            Viewport->GamePadIndex -= 5;
        }
        else
        {
            Viewport->GamePadIndex = 0xff;
        }
    }
}

// port: the host pointer in this view's canvas pixels. a view no pad holds yet gets only the position, so the menu
// under it is in step before the click that claims it.
void UPortViewport::UpdateMouse(UPortClient::FPad* State, FLOAT DeltaSeconds)
{
    UPortClient* Client = static_cast<UPortClient*>(GetOuter());
    port::MouseState Mouse;
    port::ReadMouse(&Mouse);
    if (bIgnoreInput)
        return;
    if (Mouse.Inside)
    {
        FLOAT X = Mouse.X * Client->WindowedViewportX - Unknown88;
        const FLOAT Y = Mouse.Y * Client->WindowedViewportY - Unknown8C;
        // the 2D is laid out in a 4:3 width and re-anchored on a wide screen
        if (Canvas && Canvas->pCanvasUtil)
            X = Canvas->pCanvasUtil->PortScreenToLayoutX(X, Y);
        // port: a real move of the pointer (not the menu putting it back) makes the menus show for a mouse
        static FLOAT LastRawX = -1.f, LastRawY = -1.f;
        if (fabsf(Mouse.X * Client->WindowedViewportX - LastRawX) > 3.f || fabsf(Mouse.Y * Client->WindowedViewportY - LastRawY) > 3.f)
        {
            LastRawX = Mouse.X * Client->WindowedViewportX;
            LastRawY = Mouse.Y * Client->WindowedViewportY;
            GPortPadInput = 0;
        }
        // port: while a controller is in use the pointer does not move the menu focus, so a pointer left over the list
        // does not take it back while the list scrolls
        if ((X != WindowsMouseX || Y != WindowsMouseY) && !GPortPadInput)
            Client->Engine->MousePosition(this, Mouse.Buttons, X, Y);
    }
    if (!State)
        return;
    // keys 1, 2 and 4 are the left, right and middle buttons; 236 and 237 the wheel. 1 presses, 5 releases.
    static const struct { INT Bit; BYTE Key; } Buttons[] = {
        {port::MOUSE_Left, 1}, {port::MOUSE_Right, 2}, {port::MOUSE_Middle, 4},
    };
    for (const auto& Button : Buttons)
    {
        const UBOOL bDown = (Mouse.Buttons & Button.Bit) != 0;
        if (bDown == ((State->MouseButtons & Button.Bit) != 0))
            continue;
        State->MouseButtons ^= Button.Bit;
        if (bDown)
            GPortPadInput = 0;
        // a left click on a menu's A, B, X or Y hint is that pad button
        INT PadKey = 0;
        if (Button.Bit == port::MOUSE_Left && bDown && GMenuPadHintAt && GMenuPadHintAt(this, WindowsMouseX, WindowsMouseY, PadKey))
            State->HintKey = PadKey;
        if (Button.Bit == port::MOUSE_Left && State->HintKey)
        {
            Client->Engine->InputEvent(this, State->HintKey, bDown ? 1 : 5, DeltaSeconds);
            if (!bDown)
                State->HintKey = 0;
            continue;
        }
        Client->Engine->InputEvent(this, Button.Key, bDown ? 1 : 5, DeltaSeconds);
    }
    for (INT i = 0; i < abs(Mouse.Wheel); i++)
    {
        const BYTE Key = Mouse.Wheel > 0 ? 236 : 237;
        Client->Engine->InputEvent(this, Key, 1, DeltaSeconds);
        Client->Engine->InputEvent(this, Key, 5, DeltaSeconds);
    }
}

// the xbox pad read at 0x2384b7. an unclaimed view (above 0xfa) is claimed by the first pad with a button down;
// a pad that was just let go (marked as its index minus 5) must release every button before it claims again.
void UPortViewport::UpdateInput(UBOOL Reset, FLOAT DeltaSeconds)
{
    // port: rear touches are easy to make by holding the vita, so menus (and the intro skip) ignore them
    port::SetMenuOpen(Console && Console->CurMenu);
    // port: a menu waiting for a key to bind takes the keyboard as real keys, not as pad buttons
    // (the pc controls menu keeps its own bRemapping flag while it waits for a key)
    UBOOL bRawKeys = Console && Console->CurMenu && Console->CurMenu->bRawKeyboardInput;
    // the key capture is its own menu laid over the controls menu (CTMapKeyMenu), which has no flag of its own that is known
    if (Console && Console->CurMenu && !bRawKeys && GMenuWantsRawKeys && GMenuWantsRawKeys(Console->CurMenu))
        bRawKeys = 1;
    if (Console && Console->CurMenu && !bRawKeys)
    {
        UBoolProperty* Remap = Cast<UBoolProperty>(FindField<UProperty>(Console->CurMenu->GetClass(), TEXT("bRemapping")));
        if (Remap)
            bRawKeys = (*reinterpret_cast<DWORD*>(reinterpret_cast<BYTE*>(Console->CurMenu) + Remap->Offset) & Remap->BitMask()) != 0;
    }
    port::SetRawKeys(bRawKeys);
    port::SetPointerHidden(GPortPadInput);
    // port: a pad key with no binding gets its default, at the start and when a menu closes (restoring the pc defaults
    // empties them again)
    {
        static std::map<UInput*, UBOOL> MenuWasOpen;
        const UBOOL bOpen = Console && Console->CurMenu;
        auto Found = MenuWasOpen.find(Input);
        if (Found == MenuWasOpen.end() || (Found->second && !bOpen))
            InstallPadBindings(Input);
        MenuWasOpen[Input] = bOpen;
    }
    {
        static INT LoggedRaw = -1;
        if (LoggedRaw != (INT)bRawKeys)
        {
            LoggedRaw = (INT)bRawKeys;
            GLog->Logf(TEXT("PortInput: raw keys %d (menu %s)"), (INT)bRawKeys, Console && Console->CurMenu ? Console->CurMenu->GetClass()->GetName() : TEXT("none"));
        }
    }
    if (!Input->Viewport || !Actor || !Actor->PlayerInput)
        return;
    UPortClient* Client = static_cast<UPortClient*>(GetOuter());
    if (GamePadIndex > 0xfa)
    {
        for (INT Index = 0; Index < 4; Index++)
        {
            const BYTE Released = static_cast<BYTE>(Index - 5);
            UBOOL bPressed = 0;
            if (port::PadConnected(Index))
            {
                port::PadState Probe;
                port::ReadPad(Index, &Probe);
                bPressed = Probe.Digital != 0;
                for (INT i = 0; i < 8 && !bPressed; i++)
                    bPressed = Probe.Analog[i] != 0;
                // port: a click or a key claims the view for pad 0, as a button would
                if (Index == 0 && !bPressed && port::KeyboardHeld())
                    bPressed = 1;
                if (Index == 0 && !bPressed)
                {
                    port::MouseState Mouse;
                    port::ReadMouse(&Mouse);
                    bPressed = Mouse.Buttons != 0;
                }
                if (bPressed && GamePadIndex != Released)
                    GamePadIndex = static_cast<BYTE>(Index);
            }
            if (GamePadIndex < 0xfb)
            {
                memset(Client->Pads[Index].Buttons, 0, sizeof(Client->Pads[Index].Buttons));
                break;
            }
            if (GamePadIndex == Released && !bPressed)
                GamePadIndex = 0xff;
        }
    }
    // port: the pc build's windows mouse path drives the menus. the pointer belongs to the view pad 0 plays, or to the
    // first view while no pad holds it. a host without a pointer has none, as on the xbox: otherwise the console puts
    // the menu's mouse back over the old item every tick and pad focus never moves.
    // port: while a controller is in use the menus get no pointer at all, as on the xbox, so a pointer resting over the list
    // cannot take the focus back while it scrolls. a click or a real move of the pointer gives it back.
    if (GPortPadInput && port::HasPointer() && !bIgnoreInput)
    {
        port::MouseState Probe;
        port::ReadMouse(&Probe);
        static FLOAT ProbeX = -1.f, ProbeY = -1.f;
        const FLOAT PX = Probe.X * Client->WindowedViewportX, PY = Probe.Y * Client->WindowedViewportY;
        if (Probe.Buttons != 0 || Probe.Wheel != 0 || fabsf(PX - ProbeX) > 3.f || fabsf(PY - ProbeY) > 3.f)
            GPortPadInput = 0;
        ProbeX = PX;
        ProbeY = PY;
    }
    bWindowsMouseAvailable = port::HasPointer() && !GPortPadInput && (GamePadIndex == 0 || (GamePadIndex >= 4 && Client->Viewports[0] == this));
    if (bWindowsMouseAvailable)
        UpdateMouse(GamePadIndex == 0 ? &Client->Pads[0] : nullptr, DeltaSeconds);
    // port: which pad the view listens to, for logs from hardware
    static BYTE LoggedPad = 0xfe;
    if (GamePadIndex != LoggedPad)
    {
        GLog->Logf(TEXT("PortInput: view pad index %u"), static_cast<unsigned>(GamePadIndex));
        LoggedPad = GamePadIndex;
    }
    // port: in play pad 0's view takes the keyboard as pc keys and the mouse as look, for the pc bindings
    {
        // typed characters: the console, name entry and the like take them through the engine's text path. the key that
        // opens the console is not text.
        {
            int Chars[64];
            int Typed;
            while ((Typed = port::ReadTextChars(Chars, 64)) > 0)
            {
                for (INT i = 0; i < Typed; i++)
                {
                    if (bIgnoreInput || Chars[i] == '`' || Chars[i] == '~')
                        continue;
                    // the on-screen keyboard (a profile's name) takes the typed text itself
                    if (GMenuTypeKey && Console && Console->CurMenu && (GamePadIndex == 0 || GamePadIndex >= 4) && GMenuTypeKey(Console->CurMenu, Chars[i], 1))
                        continue;
                    Client->Engine->Key(this, static_cast<BYTE>(Chars[i]), static_cast<TCHAR>(Chars[i]));
                }
            }
        }
        port::KeyEvent Keys[64];
        int Count;
        const UBOOL bPlay = GamePadIndex == 0 && !(Console && Console->CurMenu) && !bIgnoreInput;
        while ((Count = port::ReadKeyEvents(Keys, 64)) > 0)
        {
            for (INT i = 0; i < Count; i++)
            {
                if (Keys[i].Down && !bIgnoreInput)
                    GPortPadInput = 0;
                if (!bPlay && !bRawKeys && Keys[i].Down)
                    continue;
                if (GamePadIndex != 0 && GamePadIndex < 4)
                    continue;
                // backspace, enter and escape in the on-screen keyboard are its own (a release still goes, below)
                if (Keys[i].Down && !bIgnoreInput && (Keys[i].Key == 8 || Keys[i].Key == 13 || Keys[i].Key == 27)
                    && GMenuTypeKey && Console && Console->CurMenu && GMenuTypeKey(Console->CurMenu, Keys[i].Key, 0))
                    continue;
                // a release always goes, so no key stays held across a menu
                static INT Logged = 0;
                if (GamePadIndex == 0 && Logged++ < 12)
                    GLog->Logf(TEXT("PortInput: key %d %s"), Keys[i].Key, Keys[i].Down ? TEXT("down") : TEXT("up"));
                if (GamePadIndex == 0)
                    Client->Engine->InputEvent(this, Keys[i].Key, Keys[i].Down ? 1 : 5, DeltaSeconds);
            }
        }
        float MouseDX = 0.f, MouseDY = 0.f;
        port::ReadMouseDelta(&MouseDX, &MouseDY);
        port::SetMouseLook(bPlay);
        // port: why play input is or is not taken, logged when it changes
        {
            static INT LoggedPlay = -1;
            const INT Why = (GamePadIndex << 3) | ((Console && Console->CurMenu) ? 1 : 0) | (bIgnoreInput ? 2 : 0) | (bPlay ? 4 : 0);
            if (Why != LoggedPlay)
            {
                GLog->Logf(TEXT("PortInput: play %d (pad %u, menu %d, ignore %d)"), bPlay ? 1 : 0, (unsigned)GamePadIndex,
                    (Console && Console->CurMenu) ? 1 : 0, bIgnoreInput ? 1 : 0);
                LoggedPlay = Why;
            }
        }
        const UBOOL bMouseLook = bPlay && DeltaSeconds > 0.f && (MouseDX != 0.f || MouseDY != 0.f);
        // port: aiming with the mouse means the keyboard and mouse are the device in use, so the controller's button prompts and rumble
        // go quiet until the pad is touched again (a pixel of sensor noise does not count)
        if (bMouseLook && fabsf(MouseDX) + fabsf(MouseDY) >= 2.f)
            GPortPadInput = 0;
        if (GamePadIndex == 0)
            GPortMouseLook = bMouseLook ? Actor : nullptr;
        if (bMouseLook)
        {
            // the pc script does nothing with aMouseX here, so the mouse turns the view the way the stick does: aTurn and aLookUp
            // are rates, and the view moves 32 * seconds * rate, so a rate of pixels * K / seconds is K * 32 turn units a pixel.
            // the game's own MouseSensitivity scales K (3 is its default).
            static const TCHAR* TurnBinding = TEXT("Axis aTurn Speed=1.0");
            static const TCHAR* LookBinding = TEXT("Axis aLookUp Speed=1.0");
            if (appStrcmp(*Input->Bindings[0xe0], TurnBinding))
                Input->Bindings[0xe0] = TurnBinding;
            if (appStrcmp(*Input->Bindings[0xe1], LookBinding))
                Input->Bindings[0xe1] = LookBinding;
            const FLOAT Sensitivity = Actor->PlayerInput->MouseSensitivity > 0.f ? Actor->PlayerInput->MouseSensitivity : 3.f;
            const FLOAT K = 0.125f * Sensitivity / DeltaSeconds;
            Client->Engine->InputEvent(this, 0xe0, 8, MouseDX * K);
            Client->Engine->InputEvent(this, 0xe1, 8, -MouseDY * K);
            static INT LoggedMouse = 0;
            if (LoggedMouse++ < 6)
                GLog->Logf(TEXT("PortInput: mouse %.0f %.0f sens %.2f -> aTurn %.2f aLookUp %.2f"), MouseDX, MouseDY, Sensitivity, Actor->aTurn, Actor->aLookUp);
        }
    }
    if (GamePadIndex >= 4)
        return;
    UPortClient::FPad& State = Client->Pads[GamePadIndex];
    UPlayerInput* Player = Actor->PlayerInput;

    port::PadState Pad;
    port::ReadPad(GamePadIndex, &Pad);

    for (INT Key = 0; Key < 16; Key++)
    {
        UBOOL bDown;
        if (Key < 8)
        {
            const FLOAT DeadZone = Key < 6 ? Player->ButtonDeadZone : Player->TriggerDeadZone;
            bDown = static_cast<FLOAT>(Pad.Analog[Key]) > DeadZone * 255.f;
        }
        else
        {
            bDown = (Pad.Digital & (1 << (Key - 8))) != 0;
        }

        BYTE& Previous = State.Buttons[Key];
        if (!Previous)
        {
            if (!bDown)
                continue;
            // only one dpad direction at a time
            if (Key >= 8 && Key < 12 && (State.Buttons[8] || State.Buttons[9] || State.Buttons[10] || State.Buttons[11]))
                continue;
            // port: with A held in the game, the d-pad gives the squad orders (keys 244 to 247)
            INT SentKey = 200 + Key;
            if (Key >= 8 && Key < 12 && State.Buttons[0] && !(Console && Console->CurMenu))
                SentKey = 244 + (Key - 8);
            if (!bIgnoreInput)
            {
                if (port::ControllerActive(GamePadIndex))
                    GPortPadInput = 1;
                Client->Engine->InputEvent(this, SentKey, 1, DeltaSeconds);
            }
            Previous = SentKey == 200 + Key ? 1 : 2;
        }
        else if (!bDown)
        {
            if (!bIgnoreInput)
                Client->Engine->InputEvent(this, Previous == 2 ? 244 + (Key - 8) : 200 + Key, 5, DeltaSeconds);
            Previous = 0;
        }
    }

    if (!bIgnoreInput && port::ControllerActive(GamePadIndex))
        GPortPadInput = 1;

    const FLOAT Scale = 1.f / 32768.f;
    State.LeftStick = FVector(Pad.LeftX * Scale, Pad.LeftY * Scale, 0.f);
    State.RightStick = FVector(Pad.RightX * Scale, Pad.RightY * Scale, 0.f);

    Player->JoyMaxTimerX += DeltaSeconds;
    Player->JoyMaxTimerY += DeltaSeconds;
    Player->JoyMaxTimerU += DeltaSeconds;
    Player->JoyMaxTimerV += DeltaSeconds;

    FVector Left = State.LeftStick;
    FVector Direction = FVector(Left.X, Left.Y, 0.f).SafeNormal();
    FLOAT X = Left.X, Y = Left.Y;
    ApplyStickCurve(X, Direction.X, Player->JoyResponseCurveX, Player->JoyDeadZone, Player->JoyTimeToMaxX, &Player->JoyMaxTimerX, Player->JoyAccelX, Player->JoySensitivityXY);
    ApplyStickCurve(Y, Direction.Y, Player->JoyResponseCurveY, Player->JoyDeadZone, Player->JoyTimeToMaxY, &Player->JoyMaxTimerY, Player->JoyAccelY, Player->JoySensitivityXY);
    // port: a key drops the stick from full to zero in one frame, where a real stick passes through small values on
    // its way back; the menus need one of those to see the release, so a release sends one zero
    const UBOOL bLeftMoved = X != 0.f || Y != 0.f;
    if ((bLeftMoved || State.bLeftSent) && !bIgnoreInput)
    {
        Client->Engine->InputEvent(this, 0xf0, 8, X);
        Client->Engine->InputEvent(this, 0xf1, 8, Y);
    }
    State.bLeftSent = bLeftMoved;

    FVector Right = State.RightStick;
    Direction = FVector(Right.X, Right.Y, 0.f).SafeNormal();
    FLOAT U = Right.X, V = Right.Y;
    // port: the host can shape the look itself; the game's sensitivity still scales it
    float LookX, LookY;
    if (port::LookResponse(Right.X, Right.Y, DeltaSeconds, LookX, LookY))
    {
        U = LookX * Player->JoySensitivityUV;
        V = LookY * Player->JoySensitivityUV;
    }
    else
    {
        ApplyStickCurve(U, Direction.X, Player->JoyResponseCurveU, Player->JoyDeadZone, Player->JoyTimeToMaxU, &Player->JoyMaxTimerU, Player->JoyAccelU, Player->JoySensitivityUV);
        ApplyStickCurve(V, Direction.Y, Player->JoyResponseCurveV, Player->JoyDeadZone, Player->JoyTimeToMaxV, &Player->JoyMaxTimerV, Player->JoyAccelV, Player->JoySensitivityUV);
    }
    const UBOOL bRightMoved = U != 0.f || V != 0.f;
    if ((bRightMoved || State.bRightSent) && !bIgnoreInput)
    {
        Client->Engine->InputEvent(this, 0xe8, 8, U);
        Client->Engine->InputEvent(this, 0xe9, 8, V);
    }
    State.bRightSent = bRightMoved;
}

void UPortViewport::ResizeViewport(DWORD BlitFlags, INT NewX, INT NewY, INT NewFullscreen)
{
    UClient* Client = static_cast<UClient*>(GetOuter());
    SizeX = NewX;
    SizeY = NewY;
    Client->WindowedViewportX = NewX;
    Client->WindowedViewportY = NewY;
    Client->FullscreenViewportX = NewX;
    Client->FullscreenViewportY = NewY;
}

void UPortViewport::OpenWindow(DWORD ParentWindow, UBOOL Temporary, INT NewX, INT NewY, INT OpenX, INT OpenY)
{
    UPortClient* Client = static_cast<UPortClient*>(GetOuter());
    RenDev = Client->Engine->GRenDev;
    if (ParentWindow == 1)
        return;
    // port: the window opens at the size the video options saved
    int DefaultX, DefaultY;
    port::DefaultResolution(DefaultX, DefaultY);
    const INT ResX = Max(320, appAtoi(*ReadVideoSetting(TEXT("ResX"), *FString::Printf(TEXT("%d"), DefaultX))));
    const INT ResY = Max(240, appAtoi(*ReadVideoSetting(TEXT("ResY"), *FString::Printf(TEXT("%d"), DefaultY))));
#ifdef _WIN32
    // the render device the video options saved, Direct3D 11 or Vulkan, chosen before the window opens
    port::gfx::SelectBackend(*ReadVideoSetting(TEXT("RenderDevice"), TEXT("VULKAN")));
    GLog->Logf(TEXT("Render device: %s"), port::gfx::BackendName());
#endif
    if (!RenDev->Init() || !RenDev->SetRes(this, ResX, ResY, 1, 0, 1))
        GError->Logf(TEXT("Couldn't create render device!"));
    else
    {
        Client->LoadVideoSettings();
        if (GIsRunning)
            Actor->XLevel->DetailChange(RenDev->SuperHighDetailActors ? 2 : (RenDev->HighDetailActors != 0));
    }
    // as the xbox's 0x00238b71: the first pad pressed claims the view, unless the command line names one
    INT Index = INDEX_NONE;
    Client->Viewports.FindItem(this, Index);
    GamePadIndex = 0xff;
    INT Pad = 0;
    if (Parse(appCmdLine(), *FString::Printf(TEXT("VP%d="), Index), Pad))
        GamePadIndex = (BYTE)Pad;
}

// InternalConstruct skips abstract classes without a word
static_assert(!std::is_abstract_v<UPortClient> && !std::is_abstract_v<UPortViewport>);
