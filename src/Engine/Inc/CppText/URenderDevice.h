    UBOOL HighDetailActors;      // 0x38
    UBOOL SuperHighDetailActors; // 0x3c

    // the platform's renderer. own virtuals from xbox slot 0x88, in the pc order. the D3D device on the xbox.
    virtual UBOOL Init() = 0;
    virtual UBOOL SetRes(UViewport* Viewport, INT NewX, INT NewY, UBOOL Fullscreen, INT ColorBytes = 0, UBOOL bSaveSize = 1) = 0;
    virtual void Exit(UViewport* Viewport) = 0;
    virtual void Flush(UViewport* Viewport) = 0;
    virtual void FlushResource(QWORD CacheId) = 0;
    virtual UBOOL ResourceCached(QWORD CacheId) { return 0; }
    virtual FMemCount ResourceMem(FRenderResource* Resource, UObject* Object) { return FMemCount(); }
    virtual FMemCount ResourceMemTotal() { return FMemCount(); }
    virtual void UpdateGamma(UViewport* Viewport) = 0;
    virtual void RestoreGamma() = 0;
    virtual UBOOL VSyncEnabled() = 0;
    virtual void EnableVSync(UBOOL bEnable) = 0;
    virtual FRenderInterface* Lock(UViewport* Viewport, BYTE* HitData, INT* HitSize) = 0;
    virtual void Unlock(FRenderInterface* RI) = 0;
    virtual void Present(UViewport* Viewport) = 0;
    virtual void ReadPixels(UViewport* Viewport, FColor* Pixels) = 0;
    virtual void SetEmulationMode(INT Mode) = 0;
    virtual struct FRenderCaps* GetRenderCaps() = 0;
    virtual void RenderMovie(UViewport* Viewport) {}
    virtual class FMovie* GetNewMovie(INT Codec, FString Filename, UBOOL UseSound, INT FrameRate, INT Unknown) { return NULL; }
    virtual UBOOL GetStateCaching() { return 0; }
    virtual UBOOL SetStateCaching(INT bEnable) { return 0; }
    virtual UBOOL RefreshStates() { return 0; }
    virtual INT DoesSupportFSAA(INT Level) { return 0; }
    virtual void TakeScreenshot(const TCHAR* Name, UViewport* Viewport, INT Width, INT Height) = 0;
    virtual UBOOL SupportsTextureFormat(BYTE Format) = 0;
