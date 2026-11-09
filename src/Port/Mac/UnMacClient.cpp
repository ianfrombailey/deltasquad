// the mac viewport manager. single viewport, no window or input yet.
#include "EngineClasses.h"
#include "UnRender.h"
#include "UnEngineGlobals.h"
#include "PortApp.h"
#include "UnMovie.h"
#include <cmath>
#include <cstdlib>
#include <string>
#include <utility>
#include <vector>

FMovie* NewMacMovie(const FString& Filename, UBOOL bUseSound);
void MacDrawFullscreen(UViewport* Viewport, const BYTE* Pixels, INT Width, INT Height);

class UMacClient : public UClient
{
    DECLARE_CLASS(UMacClient, UClient, 0xc, UObject)
public:
    BYTE PadButtons[16];
    FVector PadLeftStick;
    FVector PadRightStick;
    FMovie* FullscreenMovie = nullptr;
    std::vector<BYTE> MoviePixels;

    UMacClient() { memset(PadButtons, 0, sizeof(PadButtons)); }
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
    UBOOL CheckPad(BYTE Pad) override { return Pad == 0; }
    void GetPadState(BYTE Pad, TArray<BYTE>& Buttons, FVector& LeftStick, FVector& RightStick) override;
};

class UMacViewport : public UViewport
{
    DECLARE_CLASS(UMacViewport, UViewport, 0x8, UMacClient)
public:
    BYTE bIgnoreInput = 0;

    UMacViewport() {}
    void Destroy() override;
    bool CheckPad() override { return true; }
    UBOOL IsFullscreen() override { return 1; }
    void ResizeViewport(DWORD BlitFlags, INT NewX, INT NewY, INT NewFullscreen) override;
    void OpenWindow(DWORD ParentWindow, UBOOL Temporary, INT NewX, INT NewY, INT OpenX, INT OpenY) override;
    void Serialize(const TCHAR* Data, EName MsgType) override { GLog->Serialize(Data, MsgType); }
    void UpdateInput(UBOOL Reset, FLOAT DeltaSeconds) override;
    void IgnoreInput(bool Ignore) override { bIgnoreInput = Ignore; }
    bool IgnoringInput() override { return bIgnoreInput != 0; }
    const TCHAR* GetLocalizedKeyName(BYTE Key) override { return TEXT(""); }
};

IMPLEMENT_CLASS(UMacClient, MacDrv)
IMPLEMENT_CLASS(UMacViewport, MacDrv)

// follows 0x0023787e's path handling: .avi names were shipped as .xmv
UBOOL UMacClient::StartMovie(FString Filename, UBOOL bLoop)
{
    StopMovie();
    FString Path = FString(appBaseDir()) + TEXT("../Movies/") + Filename;
    if (Path.Right(4).Caps() == TEXT(".AVI"))
        Path = Path.Left(Path.Len() - 4) + TEXT(".xmv");
    if (GFileManager->FileSize(*Path) < 1)
    {
        GLog->Logf(NAME_Warning, TEXT("Couldn't open movie file: %s"), *Path);
        return 0;
    }
    FullscreenMovie = NewMacMovie(Path, 1);
    return FullscreenMovie->Play(bLoop);
}

void UMacClient::StopMovie()
{
    if (!FullscreenMovie)
        return;
    FullscreenMovie->StopNow();
    delete FullscreenMovie;
    FullscreenMovie = nullptr;
}

// false once the movie is over; the engine presents the frame after a true
UBOOL UMacClient::UpdateMovie()
{
    if (!FullscreenMovie || !Viewports.Num())
        return 0;
    const INT Width = FullscreenMovie->GetWidth(), Height = FullscreenMovie->GetHeight();
    MoviePixels.resize(Width * Height * 4);
    FullscreenMovie->RenderToRGBAArray(MoviePixels.data());
    if (!FullscreenMovie->IsPlaying())
        return 0;
    UViewport* Viewport = Viewports[0];
    if (!Viewport->Lock())
        return 0;
    MacDrawFullscreen(Viewport, MoviePixels.data(), Width, Height);
    Viewport->Unlock();
    return 1;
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
        Engine->Exec(Items[Next].second.c_str(), *GLog);
        Next++;
    }
}

void UMacClient::Tick()
{
    if (port::QuitRequested() && !GIsRequestingExit)
        appRequestExit(0);
    for (INT i = 0; i < Viewports.Num(); i++)
    {
        UViewport* Viewport = Viewports[i];
        if (Viewport->Actor && Viewport->SizeX && Viewport->SizeY)
            Engine->Draw(Viewport, 1, nullptr, nullptr);
    }
    RunExecSequence(Engine);
}

UViewport* UMacClient::NewViewport(const FName Name)
{
    return Cast<UMacViewport>(StaticConstructObject(UMacViewport::StaticClass(), this, Name));
}

// same steps as the xbox viewport, since the base has no Destroy of its own
void UMacViewport::Destroy()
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

UBOOL UMacClient::CreateSaveContainer(FString Name, FString& Container)
{
    Container = SaveContainer(SaveFolderName(Name));
    return GFileManager->MakeDirectory(*SaveHostPath(Container), 1);
}

UBOOL UMacClient::GetSaveContainer(FString Name, FString& Container)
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

UBOOL UMacClient::GetSavesAndContainers(FString Path, TArray<FString>& Saves, TArray<FString>& Containers)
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

UBOOL UMacClient::DeleteSaveAndContainer(FString Name)
{
    const FString Host = SaveHostPath(SaveContainer(SaveFolderName(Name)));
    TArray<FString> Files = GFileManager->FindFiles(*(Host * TEXT("*")), 1, 0);
    for (INT i = 0; i < Files.Num(); i++)
        GFileManager->Delete(*(Host * *Files[i]), 0, 1);
    return GFileManager->DeleteDirectory(*Host);
}

void UMacClient::GetPadState(BYTE Pad, TArray<BYTE>& Buttons, FVector& LeftStick, FVector& RightStick)
{
    if (Pad != 0)
        return;
    if (Buttons.Num() < 16)
        Buttons.AddZeroed(16 - Buttons.Num());
    for (INT i = 0; i < 16; i++)
        Buttons[i] = PadButtons[i];
    LeftStick = PadLeftStick;
    RightStick = PadRightStick;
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

// the xbox pad read at 0x2384b7, for one pad and without the claim-a-pad step
void UMacViewport::UpdateInput(UBOOL Reset, FLOAT DeltaSeconds)
{
    if (!Input->Viewport || !Actor || !Actor->PlayerInput)
        return;
    UMacClient* Client = static_cast<UMacClient*>(GetOuter());
    UPlayerInput* Player = Actor->PlayerInput;

    port::PadState Pad;
    port::ReadPad(&Pad);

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

        BYTE& Previous = Client->PadButtons[Key];
        if (!Previous)
        {
            if (!bDown)
                continue;
            // only one dpad direction at a time
            if (Key >= 8 && Key < 12 && (Client->PadButtons[8] || Client->PadButtons[9] || Client->PadButtons[10] || Client->PadButtons[11]))
                continue;
            if (!bIgnoreInput)
                Client->Engine->InputEvent(this, 200 + Key, 1, DeltaSeconds);
            Previous = 1;
        }
        else if (!bDown)
        {
            if (!bIgnoreInput)
                Client->Engine->InputEvent(this, 200 + Key, 5, DeltaSeconds);
            Previous = 0;
        }
    }

    const FLOAT Scale = 1.f / 32768.f;
    Client->PadLeftStick = FVector(Pad.LeftX * Scale, Pad.LeftY * Scale, 0.f);
    Client->PadRightStick = FVector(Pad.RightX * Scale, Pad.RightY * Scale, 0.f);

    Player->JoyMaxTimerX += DeltaSeconds;
    Player->JoyMaxTimerY += DeltaSeconds;
    Player->JoyMaxTimerU += DeltaSeconds;
    Player->JoyMaxTimerV += DeltaSeconds;

    FVector Left = Client->PadLeftStick;
    FVector Direction = FVector(Left.X, Left.Y, 0.f).SafeNormal();
    FLOAT X = Left.X, Y = Left.Y;
    ApplyStickCurve(X, Direction.X, Player->JoyResponseCurveX, Player->JoyDeadZone, Player->JoyTimeToMaxX, &Player->JoyMaxTimerX, Player->JoyAccelX, Player->JoySensitivityXY);
    ApplyStickCurve(Y, Direction.Y, Player->JoyResponseCurveY, Player->JoyDeadZone, Player->JoyTimeToMaxY, &Player->JoyMaxTimerY, Player->JoyAccelY, Player->JoySensitivityXY);
    if ((X != 0.f || Y != 0.f) && !bIgnoreInput)
    {
        Client->Engine->InputEvent(this, 0xf0, 8, X);
        Client->Engine->InputEvent(this, 0xf1, 8, Y);
    }

    FVector Right = Client->PadRightStick;
    Direction = FVector(Right.X, Right.Y, 0.f).SafeNormal();
    FLOAT U = Right.X, V = Right.Y;
    ApplyStickCurve(U, Direction.X, Player->JoyResponseCurveU, Player->JoyDeadZone, Player->JoyTimeToMaxU, &Player->JoyMaxTimerU, Player->JoyAccelU, Player->JoySensitivityUV);
    ApplyStickCurve(V, Direction.Y, Player->JoyResponseCurveV, Player->JoyDeadZone, Player->JoyTimeToMaxV, &Player->JoyMaxTimerV, Player->JoyAccelV, Player->JoySensitivityUV);
    if ((U != 0.f || V != 0.f) && !bIgnoreInput)
    {
        Client->Engine->InputEvent(this, 0xe8, 8, U);
        Client->Engine->InputEvent(this, 0xe9, 8, V);
    }
}

void UMacViewport::ResizeViewport(DWORD BlitFlags, INT NewX, INT NewY, INT NewFullscreen)
{
    UClient* Client = static_cast<UClient*>(GetOuter());
    SizeX = NewX;
    SizeY = NewY;
    Client->WindowedViewportX = NewX;
    Client->WindowedViewportY = NewY;
    Client->FullscreenViewportX = NewX;
    Client->FullscreenViewportY = NewY;
}

void UMacViewport::OpenWindow(DWORD ParentWindow, UBOOL Temporary, INT NewX, INT NewY, INT OpenX, INT OpenY)
{
    UClient* Client = static_cast<UClient*>(GetOuter());
    RenDev = Client->Engine->GRenDev;
    if (ParentWindow == 1)
        return;
    if (!RenDev->Init() || !RenDev->SetRes(this, 640, 480, 1, 0, 1))
        GError->Logf(TEXT("Couldn't create render device!"));
    else if (GIsRunning)
        Actor->XLevel->DetailChange(RenDev->SuperHighDetailActors ? 2 : (RenDev->HighDetailActors != 0));
    GamePadIndex = 0;
}

// InternalConstruct skips abstract classes without a word
static_assert(!std::is_abstract_v<UMacClient> && !std::is_abstract_v<UMacViewport>);
