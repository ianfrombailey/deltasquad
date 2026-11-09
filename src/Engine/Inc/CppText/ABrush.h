    // 0x0010cc88
    void PostEditChange() override;
    // 0x000300af
    FCoords ToLocal() const override;
    // 0x0003099f
    FCoords ToWorld() const override;
    // 0x00109bea. the brush's model, else the engine's cylinder.
    UPrimitive* GetPrimitive() override;
    // 0x00032743
    UBOOL IsABrush() override { return 1; }
    // 0x00127f50
    void CheckForErrors() override;
    // 0x001053c7, slot 0x1e0. CT's name.
    virtual void CopyPosRotScaleFrom(ABrush* Other);
    // 0x0010534a, slot 0x1e4. CT's name.
    virtual void InitPosRotScale();
