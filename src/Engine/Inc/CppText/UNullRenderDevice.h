    UNullRenderDevice();
    // 0x00041ad0 is the destructor on the xbox; DECLARE_CLASS already writes one here.
    void Destroy() override;

    // 0x00041af8
    UBOOL Init() override;
    // 0x00041a81
    UBOOL SetRes(UViewport* Viewport, INT NewX, INT NewY, UBOOL Fullscreen, INT ColorBytes = 0, UBOOL bSaveSize = 1) override;
    void Exit(UViewport* Viewport) override {}
    void Flush(UViewport* Viewport) override {}
    void FlushResource(QWORD CacheId) override {}
    FMemCount GetResourceMemory(FRenderResource* Resource, UObject* Object) override { return FMemCount{1, 0, 0}; }
    void UpdateGamma(UViewport* Viewport) override {}
    void RestoreGamma() override {}
    UBOOL VSyncEnabled() override { return 0; }
    void EnableVSync(UBOOL bEnable) override {}
    // 0x00041a9f
    FRenderInterface* Lock(UViewport* Viewport, BYTE* HitData, INT* HitSize) override;
    void Unlock(FRenderInterface* RI) override {}
    void Present(UViewport* Viewport) override {}
    void ReadPixels(UViewport* Viewport, FColor* Pixels) override {}
    void SetEmulationMode(INT Mode) override {}
    // 0x00041aa8
    struct FRenderCaps* GetRenderCaps() override;
    // 0x00041927
    void TakeScreenshot(const TCHAR* Name, UViewport* Viewport, INT Width, INT Height) override;
    UBOOL SupportsTextureFormat(BYTE Format) override { return 1; }

    // the xbox keeps these inside the object, at +0xb0 and +0xc4
    class FNullRenderInterface* RenderInterface;
    TArray<BYTE>                DynamicData; // 0xbc
    struct FRenderCaps*         RenderCaps;
