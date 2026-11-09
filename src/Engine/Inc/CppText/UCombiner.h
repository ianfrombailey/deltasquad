    // 0x0002d457. the larger of the two materials.
    INT MaterialUSize() override;
    // 0x0002d48f
    INT MaterialVSize() override;
    // 0x0009d96d
    void PreSetMaterial(FLOAT TimeSeconds) override;
    // 0x0009fd13
    UBOOL CheckCircularReferences(TArray<UMaterial*>& History) override;
