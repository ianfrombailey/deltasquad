    // 0x0011bc6e
    FBaseTexture* GetRenderInterface() override;
    // 0x0011c942
    UBitmapMaterial* Get(DOUBLE Time, UViewport* Viewport) override;
    // 0x0011c35d (name invented)
    void UpdateShadow(UViewport* Viewport);
    // 0x0011bf59 (name invented)
    void BlurShadow(UViewport* Viewport, FRenderInterface* RI, class FAuxRenderTarget* Source, class FAuxRenderTarget* Target);
    // 0x0011b5a1
    void Destroy() override;
