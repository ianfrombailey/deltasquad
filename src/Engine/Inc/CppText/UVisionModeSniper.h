    // 0x0011d312, slot 0xac
    UHardwareShader* GetVisionShader(UViewport* Viewport, UBitmapMaterial* Scene, UBitmapMaterial* Blur, INT Width, INT Height, FLOAT Fade) override;
    // 0x0011d49c, slot 0xb0. outlines the player's target, red once locked.
    UHardwareShader* GetActorShader(UViewport* Viewport, AActor* Actor, FLOAT Fade) override;
