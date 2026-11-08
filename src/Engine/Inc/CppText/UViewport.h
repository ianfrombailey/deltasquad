    UCanvas* Canvas;            // 0x60
    UInput* Input;              // 0x64
    URenderDevice* RenDev;      // 0x68
    INT SizeX;                  // 0x80
    INT SizeY;                  // 0x84
    INT ColorBytes;             // 0x98
    FViewportRenderTarget RenderTarget{this}; // 0xe0
    // editor show options
    UBOOL bShowBlockingVolumes; // 0x140
    UBOOL bShowPhysicsVolumes;  // 0x144
    FRenderInterface* RI;       // 0x180, only valid while the viewport is locked

    // the controller's view settings, kept while the level is swapped out (RememberActors)
    FLOAT SavedOrthoZoom;
    FLOAT SavedFovAngle;
    INT   SavedShowFlags;
    INT   SavedRendMap;
    INT   SavedMisc1;
    INT   SavedMisc2;

    // 0x000af1da. ticks the input timers, then the UInput.
    virtual void ReadInput(FLOAT DeltaSeconds);
    // slot 0x7c. whether the viewport's pad is plugged in.
    virtual bool CheckPad() = 0;
    // slot 0x90
    virtual UBOOL IsFullscreen() = 0;
    // slot 0xa0, pure on the base viewport
    virtual void OpenWindow(DWORD ParentWindow, UBOOL Temporary, INT NewX, INT NewY, INT OpenX, INT OpenY) = 0;
    // slot 0xa8, pure on the base viewport
    virtual void UpdateInput(UBOOL Reset, FLOAT DeltaSeconds) = 0;
    // slot 0xac. the window handle; none on the xbox.
    virtual void* GetWindow() { return NULL; }
    // slots 0xcc and 0xd0
    virtual void IgnoreInput(bool Ignore) = 0;
    virtual bool IgnoringInput() = 0;
    // slot 0xc0, pure on the base viewport; the platform viewport supplies it
    virtual const TCHAR* GetLocalizedKeyName(BYTE Key) = 0;

    INT NoHUDArms;              // 0x154
    // a client travel waiting for the next tick
    BYTE TravelType;            // 0x160
    FString TravelURL;          // 0x164
    UBOOL bTravelItems;         // 0x16c

    // 0x00070c24. SHOW_PlayerCtrl or SHOW_RealTime.
    UBOOL IsRealtime() { return Actor && (Actor->ShowFlags & 0x4800); }
