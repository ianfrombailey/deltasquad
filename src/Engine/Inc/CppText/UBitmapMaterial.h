    void Serialize(FArchive& Ar) override;
    // 0x0002b727
    INT MaterialUSize() override { return USize; }
    // 0x0002b72b
    INT MaterialVSize() override { return VSize; }
    // slot 0xac. the render resource behind this material.
    virtual FBaseTexture* GetRenderInterface() { return nullptr; }
    // the slot after GetRenderInterface. the bitmap to draw for this frame.
    virtual UBitmapMaterial* Get(DOUBLE Time, UViewport* Viewport) { return this; }
