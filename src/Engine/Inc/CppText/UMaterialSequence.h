    // 0x0009f73c. the current material is not saved.
    void Serialize(FArchive& Ar) override;
    // 0x0009feab
    UBOOL CheckCircularReferences(TArray<UMaterial*>& History) override;
    // 0x0009f6e6
    void PostEditChange() override;
    // 0x000a0150
    void PreSetMaterial(FLOAT TimeSeconds) override;
