#pragma once

#include "Core.h"
#include "EngineClasses.h"
#include "XboxApi.h"

// the movie player's interface as the client sees it. names invented, slots from 0x3fb324.
class BaseMovie
{
public:
    virtual ~BaseMovie() {}
    virtual void Reserved04() {}                                // slot 0x04
    virtual void Attach(void* Device, void* Unused) = 0;        // slot 0x08
    virtual UBOOL Open(FString Filename, INT Fill, INT Unknown0, INT Unknown1, BYTE bFullscreen,
                       INT X, INT Y, INT W, INT H, INT Callback) = 0; // slot 0x0c
    virtual void Stop(BYTE bFlush, BYTE bCloseFile) = 0;        // slot 0x10
    virtual INT GetState() = 0;                                 // slot 0x14
    virtual UBOOL Update(void* Device, INT* OutTexture) = 0;    // slot 0x18
    virtual void Reserved1C() {}                                // slot 0x1c
    virtual void Reserved20() {}                                // slot 0x20
    virtual void Serialize(FArchive& Ar) {}                     // slot 0x24
};

// the xbox live session (0x2dcc bytes). its code is above 0x24a000 and not written yet.
class FXboxLive final
{
public:
    INT Unknown1BBC = 0;        // 0x1bbc, the session state

    explicit FXboxLive(class UXboxClient* InClient);    // 0x0024bd30
    virtual void Init();                                // slot 0
    virtual void Serialize(FArchive& Ar);               // slot 4
    virtual void Tick();                                // slot 8
    void Shutdown();                                    // 0x0024bc84
    void PendingToBeDestroyed();                        // 0x0024ab6b
    INT IsSignedIn();                                   // 0x0024bf69
    void ReportLostLink();                              // 0x0024b497
    UBOOL Exec(const TCHAR* Cmd, FOutputDevice& Ar);    // 0x0024b35f
};

// one controller's state and rumble feedback. 0x8c bytes.
struct FXboxPadState
{
    void* Handle;                   // 0x00
    FVector LeftStick;              // 0x04
    FVector RightStick;             // 0x10
    BYTE Buttons[16];               // 0x1c
    BYTE bDisconnected;             // 0x2c
    FLOAT LeftIntensity;            // 0x34
    FLOAT RightIntensity;           // 0x38
    FLOAT LeftTime;                 // 0x3c
    FLOAT RightTime;                // 0x40
    FXboxFeedback Feedback;         // 0x44
};

// the xbox client.
class UXboxClient : public UClient
{
    DECLARE_CLASS(UXboxClient, UClient, 0xc, UObject)
public:
    FXboxPadState Pads[4];          // 0xf4
    INT Unknown324[4];              // 0x324, cleared by Init and not read
    INT FullscreenViewport;         // 0x334, -1 for the normal split layout
    FLOAT LastRumbleTime;           // 0x338
    FXboxLive* Live;                // 0x33c
    BaseMovie* MoviePlayer;         // 0x340
    UBOOL bDrawingFullscreenMenu;   // 0x344

    // 0x00236032
    UXboxClient();
    void Serialize(FArchive& Ar) override;
    void PostEditChange() override;
    void Destroy() override;
    void ShutdownAfterError() override;

    void Init(UEngine* InEngine) override;
    void ShowViewportWindows(DWORD ShowFlags, INT DoShow) override {}
    void EnableViewportWindows(DWORD ShowFlags, INT DoEnable) override {}
    void Tick() override;
    UBOOL Exec(const TCHAR* Cmd, FOutputDevice& Ar) override;
    UViewport* NewViewport(const FName Name) override;
    void MakeCurrent(UViewport* NewViewport) override {}
    UViewport* GetLastCurrent() override;
    BaseMovie* CreateMoviePlayer() override;
    UBOOL StartMovie(FString Filename, UBOOL bLoop) override;
    void StopMovie() override;
    UBOOL IsMoviePlaying() override;
    UBOOL UpdateMovie() override;
    UBOOL CreateSaveContainer(FString Name, FString& Container) override;
    UBOOL GetSaveContainer(FString Name, FString& Container) override;
    UBOOL GetSavesAndContainers(FString Path, TArray<FString>& Saves, TArray<FString>& Containers) override;
    UBOOL DeleteSaveAndContainer(FString Name) override;
    UBOOL VerifySave(FString Name) override;
    UBOOL VerifyFile(FString Name) override;
    QWORD GetFreeDiscSpace(FString Path) override;
    QWORD GetSaveGameDiscSpaceRequired() override;
    QWORD GetProfileDiscSpaceRequired() override { return 0xc000; }     // 0x002360aa
    QWORD GetXboxLiveDiscSpaceRequired() override { return 0x64000; }   // 0x002360b2
    DWORD GetSaveGamePadSize() const override { return 0xeffd8; }       // 0x002360ba
    void SetRumbleFX(BYTE Pad, FLOAT LeftIntensity, FLOAT LeftTime, FLOAT RightIntensity, FLOAT RightTime) override;
    UBOOL CheckPad(BYTE Pad) override;
    void GetPadState(BYTE Pad, TArray<BYTE>& Buttons, FVector& LeftStick, FVector& RightStick) override;
    void DisassociateViewportPads() override;
    void DialogMenu(FString Menu, FString Args, UViewport* Viewport, UBOOL bOnlyIfNotOpen) override;
    void PendingToBeDestroyed(UPendingLevel* Pending) override;

    void LayoutSplitScreen(UBOOL bSideBySide);
    void UpdateViewports();                     // 0x00235ae1
    void StopRumble(INT Pad);                   // 0x00235d6e
    void TickRumble();                          // 0x00235e23
    void OpenNewViewport(const FURL& URL);      // 0x002366fe
    void ShowLostLinkWarning();                 // 0x0023689a
};

// the xbox viewport. pad input is read here, the rest is passed to the engine.
class UXboxViewport : public UViewport
{
    DECLARE_CLASS(UXboxViewport, UViewport, 0x8, UXboxClient)
public:
    INT Unknown1C4 = 0;             // 0x1c4, width GETCURRENTRES prints. the d3d device sets it, not written yet
    INT Unknown1C8 = 0;             // 0x1c8, height
    BYTE bIgnoreInput;              // 0x1cc

    // 0x00238c8e
    UXboxViewport();
    void Destroy() override;
    void ShutdownAfterError() override;
    UBOOL Exec(const TCHAR* Cmd, FOutputDevice& Ar) override;
    bool CheckPad() override;
    UBOOL IsFullscreen() override { return 1; }
    void ResizeViewport(DWORD BlitFlags, INT NewX, INT NewY, INT NewFullscreen) override;
    void OpenWindow(DWORD ParentWindow, UBOOL Temporary, INT NewX, INT NewY, INT OpenX, INT OpenY) override;
    void UpdateInput(UBOOL Reset, FLOAT DeltaSeconds) override;
    void BeginRenderEvent(const TCHAR* Name, BYTE R, BYTE G, BYTE B, BYTE A) override;
    void EndRenderEvent() override;
    void SetRenderMarker(const TCHAR* Name, BYTE R, BYTE G, BYTE B, BYTE A);
    void IgnoreInput(bool Ignore) override { bIgnoreInput = Ignore; }   // 0x00238209
    bool IgnoringInput() override { return bIgnoreInput != 0; }         // 0x00238cb5
    const TCHAR* GetLocalizedKeyName(BYTE Key) override;
    void Repaint(UBOOL Blit);                                           // 0x002381ed, slot 0xb8

    void ReadPad(UXboxClient* Client, FLOAT DeltaSeconds);              // 0x002384b7
};

// the xbox's d3d device behind a render device (+0x46b4 on UD3DRenderDevice). not written yet.
void* XboxD3DDevice(URenderDevice* RenDev);
