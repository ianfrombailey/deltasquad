#include "XboxDrv.h"
#include "UnEngineGlobals.h"

IMPLEMENT_CLASS(UXboxClient, XboxDrv)

// 0x000353ae, in UnPendingLevel.cpp
UBOOL ParseDword(const TCHAR* Stream, const TCHAR* Match, DWORD& Value);

// 0x0045a730, 2 on a dedicated host. nothing sets it yet.
static INT GUnknown45a730 = 0;

// a viewport's console, or null
static inline UConsole* ViewportConsole(UViewport* Viewport)
{
    return Viewport ? Cast<UConsole>(Viewport->Console) : nullptr;
}

// the menu a viewport's console has open, or null
static inline AMenu* ViewportMenu(UViewport* Viewport)
{
    UConsole* Console = ViewportConsole(Viewport);
    return Console ? Console->CurMenu : nullptr;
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

// 0x00235148
void UXboxClient::Serialize(FArchive& Ar)
{
    // 0x7d246 is UClient's: UObject then the viewports
    UObject::Serialize(Ar);
    Ar << Viewports;
    if (!Ar.IsCountingMem())
        return;
    if (Live)
        Live->Serialize(Ar);
    if (MoviePlayer)
        MoviePlayer->Serialize(Ar);
}

// 0x002350b0, the base's 0x7d1cf: clamps gamma, passes it on and recaches every texture.
void UXboxClient::PostEditChange()
{
    UObject::PostEditChange();
    // the upper bound at 0x3d11b0 was not read; 2.5 is a guess
    Gamma = Clamp(Gamma, 0.5f, 2.5f);
    Engine->UpdateGamma();
    for (INT i = 0; i < GObjObjects.Num(); i++)
    {
        if (UTexture* Texture = Cast<UTexture>(GObjObjects[i]))
            Texture->bRealtimeChanged = 1;
    }
    SaveConfig(0x4000);
}

// 0x002350ea
void UXboxClient::PendingToBeDestroyed(UPendingLevel* Pending)
{
    if (Live)
        Live->PendingToBeDestroyed();
}

// 0x00235065
UBOOL UXboxClient::CheckPad(BYTE Pad)
{
    return Pad < 4 ? Pads[Pad].Handle != nullptr : 1;
}

// 0x0023508c
UViewport* UXboxClient::NewViewport(const FName Name)
{
    return Cast<UXboxViewport>(StaticConstructObject(UXboxViewport::StaticClass(), this, Name));
}

// 0x002350b5
void UXboxClient::StopMovie()
{
    if (MoviePlayer)
        MoviePlayer->Stop(1, 1);
}

// 0x002350cc
UBOOL UXboxClient::IsMoviePlaying()
{
    return MoviePlayer ? MoviePlayer->GetState() == 1 : 0;
}

// 0x00235c7d
UBOOL UXboxClient::UpdateMovie()
{
    if (!MoviePlayer || !MoviePlayer->GetState())
        return 0;
    // the xbox casts to UD3DRenderDevice here, a class the repo does not have yet
    void* Device = XboxD3DDevice(Engine->GRenDev);
    if (!Device)
        return 0;
    return MoviePlayer->Update(Device, nullptr) != 0;
}

// 0x00235cdd
UViewport* UXboxClient::GetLastCurrent()
{
    return Viewports[0];
}

// 0x00235ce3
void UXboxClient::SetRumbleFX(BYTE Pad, FLOAT InLeftIntensity, FLOAT InLeftTime, FLOAT InRightIntensity, FLOAT InRightTime)
{
    if (Pad >= 4)
        return;
    for (INT i = 0; i < Viewports.Num(); i++)
    {
        if (Viewports[i])
        {
            UViewport* Viewport = Viewports[i];
            if (Viewport->Actor && !Viewport->Actor->bGlobalRumbleActive)
                return;
            break;
        }
    }
    FXboxPadState& State = Pads[Pad];
    State.LeftIntensity = InLeftIntensity;
    State.RightIntensity = InRightIntensity;
    State.LeftTime = InLeftTime;
    State.RightTime = InRightTime;
}

// 0x00235d6e
void UXboxClient::StopRumble(INT Pad)
{
    for (INT i = 0; i < Viewports.Num(); i++)
    {
        if (Viewports[i])
        {
            UViewport* Viewport = Viewports[i];
            if (Viewport->Actor && !Viewport->Actor->bGlobalRumbleActive)
                return;
            break;
        }
    }
    FXboxPadState& State = Pads[Pad];
    if (State.Handle)
    {
        State.Feedback.LeftMotor = 0;
        State.Feedback.RightMotor = 0;
        State.LeftIntensity = 0.f;
        State.RightIntensity = 0.f;
        State.LeftTime = 0.f;
        State.RightTime = 0.f;
        DWORD Error = XboxInputSetState(State.Handle, &State.Feedback);
        if (Error != XBOX_ERROR_IO_PENDING && Error != 0)
            GLog->Logf(TEXT("XInputSetState Error: %d"), Error);
    }
}

// 0x00235e23. decays the running rumble timers and sends any change to the pad.
void UXboxClient::TickRumble()
{
    FLOAT Now = (FLOAT)appSeconds();
    FLOAT Delta = Now - LastRumbleTime;
    LastRumbleTime = Now;
    if (!(Delta > 0.f))
        Delta = 0.f;

    for (DWORD PadIndex = 0; PadIndex < 4; PadIndex++)
    {
        FXboxPadState& State = Pads[PadIndex];
        if (!State.Handle)
            continue;

        UViewport* Viewport = nullptr;
        for (INT i = 0; i < Viewports.Num(); i++)
        {
            if (Viewports[i]->GamePadIndex == PadIndex)
            {
                Viewport = Viewports[i];
                break;
            }
        }
        if (!Viewport)
        {
            for (INT i = 0; i < Viewports.Num(); i++)
            {
                if (Viewports[i])
                {
                    Viewport = Viewports[i];
                    break;
                }
            }
        }

        APlayerController* Actor = Viewport ? Viewport->Actor : nullptr;
        if (!Actor || !Actor->Player || !Actor->bRumbleActive || Actor->GetViewTarget()->XLevel->IsPaused())
        {
            State.LeftIntensity = 0.f;
            State.RightIntensity = 0.f;
        }

        State.LeftTime -= Delta;
        if (!(State.LeftTime > 0.f))
            State.LeftTime = 0.f;
        State.RightTime -= Delta;
        if (!(State.RightTime > 0.f))
            State.RightTime = 0.f;

        if (State.Feedback.Status != XBOX_ERROR_IO_PENDING)
        {
            if (State.LeftTime == 0.f)
                State.LeftIntensity = 0.f;
            if (State.RightTime == 0.f)
                State.RightIntensity = 0.f;

            const SWORD Left = (SWORD)(INT)(State.LeftIntensity * 65535.f);
            const SWORD Right = (SWORD)(INT)(State.RightIntensity * 65535.f);
            if ((SWORD)State.Feedback.LeftMotor != Left || (SWORD)State.Feedback.RightMotor != Right)
            {
                State.Feedback.RightMotor = (_WORD)Right;
                State.Feedback.LeftMotor = (_WORD)Left;
                DWORD Error = XboxInputSetState(State.Handle, &State.Feedback);
                if (Error != XBOX_ERROR_IO_PENDING && Error != 0)
                    GLog->Logf(TEXT("XInputSetState Error: %d"), Error);
            }
        }
    }
}

// 0x00235c22. frees the controllers that viewports claim, for pad selection to run again.
void UXboxClient::DisassociateViewportPads()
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

// 0x00236032
UXboxClient::UXboxClient()
{
    Live = nullptr;
    MoviePlayer = nullptr;
    for (INT i = 0; i < 4; i++)
    {
        memset(static_cast<void*>(&Pads[i]), 0, sizeof(FXboxPadState));
        Unknown324[i] = 0;
    }
}

// 0x0023622f
void UXboxClient::Init(UEngine* InEngine)
{
    // 0x7bffd is UClient::Init, which only stores the engine
    Engine = InEngine;
    PostEditChange();

    for (INT i = 0; i < GObjObjects.Num(); i++)
    {
        if (UTexture* Texture = Cast<UTexture>(GObjObjects[i]))
            Texture->LoadMips();
    }

    XboxInitDevices(4, &XboxGamepadDeviceTable);
    for (INT i = 0; i < 4; i++)
    {
        Pads[i].Handle = nullptr;
        Unknown324[i] = 0;
    }

    Live = new FXboxLive(this);
    if (Live)
        Live->Init();
    if (!MoviePlayer)
        MoviePlayer = CreateMoviePlayer();

    FullscreenViewport = -1;
    LastRumbleTime = (FLOAT)appSeconds();
    for (INT i = 0; i < 4; i++)
        StopRumble(i);
    GLog->Logf(NAME_Init, TEXT("Client initialized"));
}

// 0x00236336
void UXboxClient::GetPadState(BYTE Pad, TArray<BYTE>& Buttons, FVector& LeftStick, FVector& RightStick)
{
    if (Pad >= 4 || !Pads[Pad].Handle)
        return;
    if (Buttons.Num() < 16)
        Buttons.AddZeroed(16 - Buttons.Num());
    for (INT i = 0; i < 16; i++)
        Buttons[i] = Pads[Pad].Buttons[i];
    LeftStick = Pads[Pad].LeftStick;
    RightStick = Pads[Pad].RightStick;
}

// 0x002360ee
UBOOL UXboxClient::DeleteSaveAndContainer(FString Name)
{
    const TCHAR* Root = GSys->SavePath.Len() ? *GSys->SavePath : TEXT("");
    return XboxDeleteSaveGame(Root, *Name) == 0;
}

// 0x0023613a
UBOOL UXboxClient::VerifyFile(FString Name)
{
    FArchive* Reader = GFileManager->CreateFileReader(*Name, 0);
    if (Reader)
    {
        Reader->Close();
        delete Reader;
    }
    return Reader != nullptr;
}

// 0x00236189
QWORD UXboxClient::GetFreeDiscSpace(FString Path)
{
    QWORD Free;
    if (!XboxGetDiskFreeSpace(*Path, &Free, nullptr, nullptr))
        Free = 0;
    return Free;
}

// 0x0023609a
QWORD UXboxClient::GetSaveGameDiscSpaceRequired()
{
    return GetSaveGamePadSize() + 0x8028;
}

// 0x002363c1
UBOOL UXboxClient::CreateSaveContainer(FString Name, FString& Container)
{
    const TCHAR* Root = GSys->SavePath.Len() ? *GSys->SavePath : TEXT("");
    TCHAR Path[1024];
    DWORD Error = XboxCreateSaveGame(Root, *Name, 4, 1, Path, 1024);
    Container = Path;
    return Error == 0;
}

// 0x0023642e
UBOOL UXboxClient::GetSaveContainer(FString Name, FString& Container)
{
    const TCHAR* Root = GSys->SavePath.Len() ? *GSys->SavePath : TEXT("");
    FXboxFindData Found;
    void* Handle = XboxFindFirstSaveGame(Root, &Found);
    if (Handle != (void*)-1)
    {
        for (;;)
        {
            FString Candidate(Found.Name);
            if (appStricmp(*Candidate, *Name) == 0)
            {
                Container = Found.Directory;
                XboxFindClose(Handle);
                return 1;
            }
            if (!XboxFindNextSaveGame(Handle, &Found))
            {
                XboxFindClose(Handle);
                break;
            }
        }
    }
    return 0;
}

// 0x00237c47
UBOOL UXboxClient::GetSavesAndContainers(FString Path, TArray<FString>& Saves, TArray<FString>& Containers)
{
    const TCHAR* Root = GSys->SavePath.Len() ? *GSys->SavePath : TEXT("");
    FXboxFindData Found;
    void* Handle = XboxFindFirstSaveGame(Root, &Found);
    if (Handle != (void*)-1)
    {
        const INT PrefixLen = Path.Len();
        for (;;)
        {
            FString Candidate(Found.Name);
            if (appStrnicmp(*Candidate, *Path, PrefixLen) == 0)
            {
                Saves.AddItem(Candidate);
                Containers.AddItem(FString(Found.Directory));
            }
            if (!XboxFindNextSaveGame(Handle, &Found))
            {
                XboxFindClose(Handle);
                break;
            }
        }
    }
    return 1;
}

// 0x00237a57. the file must exist in the save directory for its name.
UBOOL UXboxClient::VerifySave(FString Name)
{
    FString Container;
    if (!GetSaveContainer(Name, Container))
        return 0;
    FString FileName = FString(*GSys->SavePath) * *Container;
    FileName = FileName * *Name;
    FileName += TEXT(".cts");
    return VerifyFile(FileName);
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

// 0x00235181
void UXboxClient::LayoutSplitScreen(UBOOL bSideBySide)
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
    for (INT i = 0; i < Viewports.Num(); i++)
    {
        if (Viewports[i]->UnknownD8 == 0)
            Active[ActiveCount++] = i;
    }
    if (MenuIndex >= 0)
    {
        // faithful: indexes the active list by viewport number, not by its position in that list
        Active[0] = Active[MenuIndex];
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

// not written yet: analyzed in run 40, see S/ai/NOTES.txt

// 0x00235ae1
void UXboxClient::UpdateViewports()
{
    if (GIsRunning && Viewports[0]->Actor)
    {
        INT Count = Viewports.Num();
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
            Viewport->Unknown88 = 0;
            Viewport->Unknown8C = 0;
            Viewport->UnknownDC = 1;
        }
        else
        {
            Viewport->SizeX = 0;
            Viewport->SizeY = 0;
            Viewport->Unknown88 = 0;
            Viewport->Unknown8C = 0;
            Viewport->UnknownDC = 0;
        }
        Viewport->UnknownD0 = 0.f;
        Viewport->UnknownD4 = 0.f;
    }
}

// 0x00237dd8
void UXboxClient::ShutdownAfterError()
{
    GLog->Logf(NAME_Exit, TEXT("Executing UXboxClient::ShutdownAfterError"));
    for (INT i = 0; i < 4; i++)
    {
        if (Pads[i].Handle)
            XboxInputClose(Pads[i].Handle);
    }
    if (Live)
    {
        Live->Shutdown();
        delete Live;
        Live = nullptr;
    }
    if (Engine && Engine->Audio)
        Engine->Audio->ConditionalShutdownAfterError();
    for (INT i = Viewports.Num() - 1; i >= 0; i--)
        Viewports[i]->ConditionalShutdownAfterError();
    UClient::ShutdownAfterError();
}

// 0x00237e72
void UXboxClient::Destroy()
{
    GLog->Logf(NAME_Exit, TEXT("Xbox client shut down"));
    for (INT i = 0; i < 4; i++)
    {
        StopRumble(i);
        if (Pads[i].Handle)
            XboxInputClose(Pads[i].Handle);
    }
    if (Live)
    {
        Live->Shutdown();
        delete Live;
        Live = nullptr;
    }
    if (MoviePlayer)
    {
        delete MoviePlayer;
        MoviePlayer = nullptr;
    }
    GLog->Logf(NAME_Exit, TEXT("Xbox client shut down"));
    UObject::Destroy();
}

// 0x00238c8e
UXboxViewport::UXboxViewport()
{
    bIgnoreInput = 0;
}

// 0x00237f14, which is only a jump to the base's 0xaf97d. UViewport::Destroy is not a member, its logic is here.
void UXboxViewport::Destroy()
{
    UClient* Client = static_cast<UClient*>(GetOuter());
    UAudioSubsystem* Audio = Client->Engine->Audio;
    if (Audio && Audio->Viewport == this)
    {
        Audio->SetViewport(nullptr);
        Client->Engine->Audio->Stop();
    }
    // slot 0xa4, the base's CloseWindow, is empty on the xbox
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
            if (RenDev)
                delete RenDev;
        }
        RenDev = nullptr;
    }
    Client->Viewports.RemoveItem(this);
    // 0x000a90ae, UPlayer::Destroy
    if (GIsRunning && Actor)
    {
        Actor->Player = nullptr;
        if (Actor->RendMap != 20 && Actor->RendMap != 21 && Actor->RendMap != 35)
            Actor->XLevel->DestroyActor(Actor, 1);
        Actor = nullptr;
    }
    UObject::Destroy();
}

// 0x00237f19, the empty base
void UXboxViewport::ShutdownAfterError()
{
}

// 0x000af626. the xbox viewport has no override; the slot is the base's.
bool UXboxViewport::CheckPad()
{
    if (GamePadIndex > 3)
        return true;
    return static_cast<UClient*>(GetOuter())->CheckPad(GamePadIndex) != 0;
}

// 0x002381a5. returns 1 on the xbox.
void UXboxViewport::ResizeViewport(DWORD BlitFlags, INT NewX, INT NewY, INT NewFullscreen)
{
    UClient* Client = static_cast<UClient*>(GetOuter());
    SizeX = NewX;
    SizeY = NewY;
    Client->WindowedViewportY = NewY;
    Client->FullscreenViewportY = NewY;
    Client->WindowedViewportX = NewX;
    Client->FullscreenViewportX = NewX;
    Client->UnknownB0 = NewX == 720;
}

// 0x002381ed
void UXboxViewport::Repaint(UBOOL Blit)
{
    static_cast<UClient*>(GetOuter())->Engine->Draw(this, Blit, nullptr, nullptr);
}

// 0x00238216, slot 0xd4. name invented. calls the retail d3d marker, which is empty.
void UXboxViewport::SetRenderMarker(const TCHAR* Name, BYTE R, BYTE G, BYTE B, BYTE A)
{
}

// 0x0023824e, slot 0xd8. calls the retail d3d event start, which is empty.
void UXboxViewport::BeginRenderEvent(const TCHAR* Name, BYTE R, BYTE G, BYTE B, BYTE A)
{
}

// 0x00238286, slot 0xdc. the retail d3d event end, which is empty.
void UXboxViewport::EndRenderEvent()
{
}

// 0x0023828b
const TCHAR* UXboxViewport::GetLocalizedKeyName(BYTE Key)
{
    TCHAR* Result = appStaticString1024();
    appStrncpy(Result, TEXT(""), 1024);
    UGameEngine* GameEngine = Cast<UGameEngine>(GEngine);
    // the 16 pad keys keep their names further up the table
    INT Index = (Key >= 0xc8 && Key <= 0xd7) ? Key + 55 : Key;
    appStrncpy(Result, *GameEngine->LocalizedKeyNames[Index], 1024);
    return Result;
}

// 0x00238d01
void UXboxViewport::UpdateInput(UBOOL Reset, FLOAT DeltaSeconds)
{
    if (Input->Viewport)
        ReadPad(static_cast<UXboxClient*>(GetOuter()), DeltaSeconds);
}

// 0x00238b71
void UXboxViewport::OpenWindow(DWORD ParentWindow, UBOOL Temporary, INT NewX, INT NewY, INT OpenX, INT OpenY)
{
    UClient* Client = static_cast<UClient*>(GetOuter());
    RenDev = Client->Engine->GRenDev;
    if (ParentWindow == 1)
        return;
    DWORD VideoFlags = XboxGetVideoFlags();
    UBOOL bLetterbox = (VideoFlags & 8) && !(VideoFlags & 6);
    INT Width = (!(VideoFlags & 1) || bLetterbox) ? 640 : 720;
    if (!RenDev->Init() || !RenDev->SetRes(this, Width, 480, 1, 0, 1))
        GError->Logf(TEXT("Couldn't create render device!"));
    else if (GIsRunning)
        Actor->XLevel->DetailChange(RenDev->SuperHighDetailActors ? 2 : (RenDev->HighDetailActors != 0));
    INT Index = INDEX_NONE;
    Client->Viewports.FindItem(this, Index);
    GamePadIndex = 0xff;
    INT Pad = 0;
    if (Parse(appCmdLine(), *FString::Printf(TEXT("VP%d="), Index), Pad))
        GamePadIndex = (BYTE)Pad;
}

// 0x002365bb
void UXboxClient::DialogMenu(FString Menu, FString Args, UViewport* Viewport, UBOOL bOnlyIfNotOpen)
{
    UViewport* Target = Viewport ? Viewport : Viewports[0];
    if (!Target->Actor || !Target->Actor->Player)
        return;
    UConsole* Console = Cast<UConsole>(Target->Actor->Player->Console);
    if (!Console || !Console->CurMenu)
    {
        UClass* MenuClass = StaticLoadClass(AMenu::StaticClass(), nullptr, *Menu, nullptr, 0, nullptr);
        // 0x00236551, eventMenuOpen
        static FName NAME_MenuOpen(TEXT("MenuOpen"), FNAME_Intrinsic);
        struct { UClass* MenuClass; FString Args; } Parms{MenuClass, Args};
        Target->Actor->ProcessEvent(Target->Actor->FindFunctionChecked(NAME_MenuOpen), &Parms);
        return;
    }
    AMenu* CurMenu = Console->CurMenu;
    if (bOnlyIfNotOpen && appStrstr(*Menu, CurMenu->GetName()))
        return;
    UFunction* Function = CurMenu->FindFunction(FName(TEXT("CallMenuClass"), FNAME_Add));
    if (Function)
    {
        struct { FString Menu; FString Args; } Parms{Menu, Args};
        CurMenu->ProcessEvent(Function, &Parms, nullptr);
    }
}

// 0x002366fe
void UXboxClient::OpenNewViewport(const FURL& URL)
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
    if (!Cast<UGameEngine>(Engine)->GLevel->SpawnPlayActor(Viewport, 2, URL, Error))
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

// 0x00234fbf. name invented. true when a menu or anything behind it needs the ethernet link.
static bool MenuNeedsLink(AMenu* Menu)
{
    if (!Menu)
        return false;
    return Menu->bRequiresEthernetLink || MenuNeedsLink(Menu->UnderlayMenu) || MenuNeedsLink(Menu->PreviousMenu);
}

// 0x0023689a
void UXboxClient::ShowLostLinkWarning()
{
    if (Live->IsSignedIn() || IsLostLinkMenuOpen() || Viewports.Num() == 0 || !Viewports[0]->Actor)
        return;
    UGameEngine* GameEngine = static_cast<UGameEngine*>(Engine);
    ALevelInfo* Info = GameEngine->GLevel->GetLevelInfo();
    bool bShow = false;
    if (GameEngine->GLevel->NetDriver)
        bShow = true;
    if (GameEngine->GPendingLevel && GameEngine->GPendingLevel->NetDriver)
        bShow = true;
    if (Live->Unknown1BBC != 0 && Live->Unknown1BBC != 4)
        bShow = true;
    UConsole* Console = nullptr;
    if (!bShow)
    {
        for (INT i = 0; i < Viewports.Num() && !bShow; i++)
        {
            Console = Cast<UConsole>(Viewports[i]->Console);
            if (Console && MenuNeedsLink(Console->CurMenu))
                bShow = true;
        }
        if (!bShow)
            return;
    }
    if (Info->NetMode == 0 /* NM_Standalone */ || Info->IsSystemLink() || Viewports.Num() > 1)
        Live->ReportLostLink();
    if ((Info->NetMode != 0 /* NM_Standalone */ && Viewports.Num() == 1) || (Console && MenuNeedsLink(Console->CurMenu)))
    {
        GLog->Logf(TEXT("Showing lost link warning."));
        DialogMenu(TEXT("XInterfaceCommon.MenuLostLink"), TEXT(""), nullptr, 0);
    }
}

// 0x00236a4e
UBOOL UXboxClient::Exec(const TCHAR* Cmd, FOutputDevice& Ar)
{
    if (UClient::Exec(Cmd, Ar))
        return 1;
    if (ParseCommand(&Cmd, TEXT("DASHBOARD")))
    {
        DWORD LaunchData[0x300] = {};
        if (ParseCommand(&Cmd, TEXT("XLD_LAUNCH_DASHBOARD_MAIN_MENU")))
            LaunchData[0] = 0;
        else if (ParseCommand(&Cmd, TEXT("XLD_LAUNCH_DASHBOARD_ERROR")))
            LaunchData[0] = 1;
        else if (ParseCommand(&Cmd, TEXT("XLD_LAUNCH_DASHBOARD_MEMORY")))
        {
            LaunchData[0] = 2;
            TCHAR Drive[2] = {'X', 0};
            if (!Parse(Cmd, TEXT("DRIVE="), Drive, 2))
                return 0;
            LaunchData[2] = (DWORD)(INT)(ANSICHAR)Drive[0];
            if (!ParseDword(Cmd, TEXT("BLOCKS="), LaunchData[3]))
                return 0;
        }
        else if (ParseCommand(&Cmd, TEXT("XLD_LAUNCH_DASHBOARD_SETTINGS")))
            LaunchData[0] = 3;
        else if (ParseCommand(&Cmd, TEXT("XLD_LAUNCH_DASHBOARD_MUSIC")))
            LaunchData[0] = 4;
        else if (ParseCommand(&Cmd, TEXT("XLD_LAUNCH_DASHBOARD_NETWORK_CONFIGURATION")))
            LaunchData[0] = 6;
        else if (ParseCommand(&Cmd, TEXT("XLD_LAUNCH_DASHBOARD_NEW_ACCOUNT_SIGNUP")))
            LaunchData[0] = 7;
        else if (ParseCommand(&Cmd, TEXT("XLD_LAUNCH_DASHBOARD_ACCOUNT_MANAGEMENT")))
            LaunchData[0] = 8;
        else if (ParseCommand(&Cmd, TEXT("XLD_LAUNCH_DASHBOARD_ONLINE_MENU")))
            LaunchData[0] = 9;
        else
            LaunchData[0] = 1;
        if (ParseCommand(&Cmd, TEXT("CONTEXT=")))
            LaunchData[1] = appAtoi(Cmd);
        Engine->GRenDev->Exec(TEXT("PERSISTDISPLAY"), *GLog);
        XboxLaunchNewImage(nullptr, LaunchData);
        return 1;
    }
    if (ParseCommand(&Cmd, TEXT("XLIVE")))
        return Live ? Live->Exec(Cmd, Ar) : 1;
    if (ParseCommand(&Cmd, TEXT("NOTIFY_LEVEL_CHANGE")))
    {
        for (INT i = 0; i < 4; i++)
            StopRumble(i);
        return 1;
    }
    if (ParseCommand(&Cmd, TEXT("RUMBLE")))
    {
        for (INT i = 0; i < Viewports.Num(); i++)
        {
            if (Viewports[i])
            {
                if (Viewports[i]->Actor)
                    Viewports[i]->Actor->bGlobalRumbleActive = appAtoi(Cmd) == 1;
                return 0;
            }
        }
        return 0;
    }
    if (ParseCommand(&Cmd, TEXT("TOGGLERUMBLE")))
    {
        for (INT i = 0; i < Viewports.Num(); i++)
        {
            if (Viewports[i])
            {
                if (Viewports[i]->Actor)
                    Viewports[i]->Actor->bGlobalRumbleActive = !Viewports[i]->Actor->bGlobalRumbleActive;
                return 0;
            }
        }
        return 0;
    }
    if (ParseCommand(&Cmd, TEXT("SetRumbleFX")))
    {
        INT Pad = appAtoi(Cmd);
        FLOAT LeftIntensity = 0.f, LeftTime = 0.f, RightIntensity = 0.f, RightTime = 0.f;
        Parse(Cmd, TEXT("PAD="), Pad);
        Parse(Cmd, TEXT("LI="), LeftIntensity);
        Parse(Cmd, TEXT("LT="), LeftTime);
        Parse(Cmd, TEXT("RI="), RightIntensity);
        Parse(Cmd, TEXT("RT="), RightTime);
        SetRumbleFX(Pad % 4, LeftIntensity, LeftTime, RightIntensity, RightTime);
        return 0;
    }
    if (ParseCommand(&Cmd, TEXT("ADDSPLIT")))
    {
        INT Index = 0;
        if (!Parse(Cmd, TEXT("INDEX="), Index))
        {
            GLog->Logf(TEXT("ADDSPLIT failed, gamepad index not specified!"));
            return 1;
        }
        ULevel* Level = Cast<UGameEngine>(Engine)->GLevel;
        if (GUnknown45a730 == 2)
        {
            GLog->Logf(TEXT("ADDSPLIT failed, dedicated host mode."));
            return 1;
        }
        if (Level->GetLevelInfo()->NetMode == 3 /* NM_Client */)
        {
            GLog->Logf(TEXT("UXboxClient::OpenNewViewport with NM_Client!"));
            Level->Exec(*FString::Printf(TEXT("NETSPLIT GAMEPAD=%d"), Index), *GLog);
            return 1;
        }
        FURL DefaultURL(nullptr);
        DefaultURL.LoadURLConfig(TEXT("DefaultPlayer"), TEXT("User"));
        FURL URL(&DefaultURL, Cmd, TRAVEL_Partial);
        URL.AddOption(TEXT("WasInvited=true"));
        OpenNewViewport(URL);
        Cast<UXboxViewport>(Viewports[Viewports.Num() - 1])->GamePadIndex = (BYTE)Index;
        UpdateViewports();
        return 1;
    }
    if (ParseCommand(&Cmd, TEXT("CLEARSPLIT")))
    {
        FullscreenViewport = -1;
        // the xbox also keeps each viewport in the int at +0xdc for the length of the loop; not 64-bit safe
        for (INT i = 1; i < Viewports.Num(); i++)
            Viewports[i]->UnknownD8 = 1;
        return 1;
    }
    if (ParseCommand(&Cmd, TEXT("DEFAULTGAMEPAD")))
    {
        Ar.Logf(TEXT("%u"), (DWORD)Viewports[0]->GamePadIndex);
        return 1;
    }
    if (ParseCommand(&Cmd, TEXT("FULLSCREENVIEWPORT")))
    {
        FullscreenViewport = appAtoi(Cmd);
        UpdateViewports();
        return 1;
    }
    if (ParseCommand(&Cmd, TEXT("NUMVIEWPORTS")))
    {
        Ar.Logf(TEXT("%u"), (DWORD)Viewports.Num());
        return 1;
    }
    if (ParseCommand(&Cmd, TEXT("SETLOD")))
    {
        INT Level = 0;
        if (!Parse(Cmd, TEXT("LEVEL="), Level))
        {
            GLog->Logf(TEXT("SETLOD failed, LOD value not specified!"));
            return 1;
        }
        for (INT i = 0; i < Viewports.Num(); i++)
        {
            if (Viewports[i]->UnknownD8 == 0)
                static_cast<UClient*>(Viewports[i]->GetOuter())->DropLODBy = Level;
        }
        return 0;
    }
    return 0;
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

// 0x0023712e
void UXboxClient::Tick()
{
    ShowLostLinkWarning();
    if (Live)
        Live->Tick();

    DWORD Inserted = 0, Removed = 0;
    XboxGetDeviceChanges(XboxGamepadDeviceTable, &Inserted, &Removed);
    for (INT Pad = 0; Pad < 4; Pad++)
    {
        FXboxPadState& State = Pads[Pad];
        if (State.Handle && (Removed & (1 << Pad)))
        {
            XboxInputClose(State.Handle);
            State.Handle = nullptr;
        }
        if (!State.Handle && (Inserted & (1 << Pad)))
            State.Handle = XboxInputOpen(XboxGamepadDeviceTable, Pad, 0, nullptr);
        if (State.Handle)
            State.bDisconnected = 0;

        // pads a viewport owns are read by that viewport
        bool bOwned = false;
        for (INT i = 0; i < Viewports.Num(); i++)
        {
            UXboxViewport* Viewport = Cast<UXboxViewport>(Viewports[i]);
            if (Pad == Viewport->GamePadIndex)
            {
                if (Viewports[i] && !State.Handle && !State.bDisconnected)
                    State.bDisconnected = 1;
                bOwned = true;
                break;
            }
        }
        if (bOwned)
            continue;

        FXboxInputState Input;
        if (State.Handle && XboxInputGetState(State.Handle, &Input) == 0)
        {
            const FLOAT Scale = 1.f / 32768.f;
            State.LeftStick = FVector((FLOAT)Input.ThumbLX * Scale, (FLOAT)Input.ThumbLY * Scale, 0.f);
            State.RightStick = FVector((FLOAT)Input.ThumbRX * Scale, (FLOAT)Input.ThumbRY * Scale, 0.f);
            for (INT i = 0; i < 8; i++)
                State.Buttons[i] = Input.AnalogButtons[i];
            for (INT i = 0; i < 8; i++)
                State.Buttons[8 + i] = (Input.Buttons & (1 << i)) ? 0xff : 0;
        }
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
            }
            else if (!bDrawingFullscreenMenu && Viewport->SizeX == WindowedViewportX
                && Viewport->SizeY == WindowedViewportY && Viewports.Num() > 1)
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

    // fullscreen menus are ordered by priority and draw over the plain views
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
        // slot 0xb8
        static_cast<UXboxViewport*>(Viewport)->Repaint(i == DrawList.Num() - 1);
    }

    if (Engine)
    {
        ULevel* Level = static_cast<UGameEngine*>(Engine)->GLevel;
        if (Level && Level->GetLevelInfo() && !Level->GetLevelInfo()->IsSplitScreen())
            TickRumble();
    }
}

// 0x0023787e
UBOOL UXboxClient::StartMovie(FString Filename, UBOOL bLoop)
{
    if (!MoviePlayer)
        return 0;
    FString Path = appBaseDir();
    Path *= TEXT("..\\Movies\\");
    Path += Filename;
    if (Path.Right(4).Caps() == TEXT(".AVI"))
    {
        Path = Path.Left(Path.Len() - 4);
        Path += TEXT(".xmv");
    }
    void* Device = XboxD3DDevice(Engine->GRenDev);
    if (!Device)
        return 0;
    MoviePlayer->Attach(Device, nullptr);
    MoviePlayer->Stop(1, 0);
    // the asm pushes nine values after the name; the last argument here has no push
    return MoviePlayer->Open(Path, 0x00ffffff, 1, bLoop, 1, 0, 0, WindowedViewportX, WindowedViewportY, 0) == 1;
}

// 0x00237f1e
UBOOL UXboxViewport::Exec(const TCHAR* Cmd, FOutputDevice& Ar)
{
    if (UViewport::Exec(Cmd, Ar))
        return 1;
    if (ParseCommand(&Cmd, TEXT("GETCURRENTRES")))
    {
        Ar.Logf(TEXT("%ix%i"), Unknown1C4, Unknown1C8);
        return 1;
    }
    if (ParseCommand(&Cmd, TEXT("GETCURRENTCOLORDEPTH")))
    {
        Ar.Logf(TEXT("32"));
        return 1;
    }
    if (ParseCommand(&Cmd, TEXT("GETCOLORDEPTHS")))
    {
        Ar.Log(TEXT("32"));
        return 1;
    }
    if (ParseCommand(&Cmd, TEXT("GETCURRENTRENDERDEVICE")))
    {
        Ar.Log(RenDev->GetClass()->GetPathName());
        return 1;
    }
    if (ParseCommand(&Cmd, TEXT("SETRES")))
    {
        INT X = appAtoi(Cmd);
        const TCHAR* Text = appStrchr(Cmd, 'x');
        if (!Text)
            Text = appStrchr(Cmd, 'X');
        Text = Text ? Text + 1 : TEXT("");
        INT Y = appAtoi(Text);
        if (X && Y && !RenDev->SetRes(this, X, Y, 1, 0, 1))
            GLog->Logf(TEXT("SetRes failed"));
        return 1;
    }
    if (ParseCommand(&Cmd, TEXT("XBOXMEM")))
    {
        FXboxMemoryStatus Status;
        XboxGlobalMemoryStatus(&Status);
        GLog->Logf(TEXT("Memory Statistics\n"));
        GLog->Logf(TEXT("%8d total KByte of virtual memory"), Status.TotalVirtual >> 10);
        GLog->Logf(TEXT("%8d  free KByte of virtual memory."), Status.AvailVirtual >> 10);
        GLog->Logf(TEXT("%8d total KByte of physical memory."), Status.TotalPhys >> 10);
        GLog->Logf(TEXT("%8d  free KByte of physical memory."), Status.AvailPhys >> 10);
        GLog->Logf(TEXT("%8d total KByte of paging file."), Status.TotalPageFile >> 10);
        GLog->Logf(TEXT("%8d  free KByte of paging file."), Status.AvailPageFile >> 10);
        GLog->Logf(TEXT("%8d percent of memory is in use."), Status.MemoryLoad);
        GLog->Logf(TEXT("\n"));
        return 1;
    }
    return 0;
}

BaseMovie* NewXboxMoviePlayer();

// 0x00236014
BaseMovie* UXboxClient::CreateMoviePlayer() { return NewXboxMoviePlayer(); }

IMPLEMENT_CLASS(UXboxViewport, XboxDrv)

void UXboxViewport::ReadPad(UXboxClient* Client, FLOAT DeltaSeconds) { NOT_DECOMPILED(0x002384b7); }

// live session and d3d stand-ins, both in the range not written yet
FXboxLive::FXboxLive(UXboxClient* InClient) { NOT_DECOMPILED(0x0024bd30); }
void FXboxLive::Init() { NOT_DECOMPILED(0x0024bd30); }
void FXboxLive::Serialize(FArchive& Ar) { NOT_DECOMPILED(0x0024bd30); }
void FXboxLive::Tick() { NOT_DECOMPILED(0x0024bd30); }
void FXboxLive::Shutdown() { NOT_DECOMPILED(0x0024bc84); }
void FXboxLive::PendingToBeDestroyed() { NOT_DECOMPILED(0x0024ab6b); }
INT FXboxLive::IsSignedIn() { NOT_DECOMPILED(0x0024bf69); return 0; }
void FXboxLive::ReportLostLink() { NOT_DECOMPILED(0x0024b497); }
UBOOL FXboxLive::Exec(const TCHAR* Cmd, FOutputDevice& Ar) { NOT_DECOMPILED(0x0024b35f); return 0; }
void* XboxD3DDevice(URenderDevice* RenDev) { NOT_DECOMPILED(UD3DRenderDevice_0x46b4); return nullptr; }
