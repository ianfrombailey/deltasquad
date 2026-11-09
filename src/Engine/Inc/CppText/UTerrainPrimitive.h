    // the terrain this primitive belongs to (name invented)
    ATerrainInfo* Info;

    UTerrainPrimitive() {}
    UTerrainPrimitive(ATerrainInfo* InInfo) : Info(InInfo) {}

    // 0x000617cf
    void Serialize(FArchive& Ar) override;

    // 0x00062328. only the owner's location.
    FBox GetRenderBoundingBox(const AActor* Owner) override;

    // 0x00069648
    UBOOL PointCheck(FCheckResult& Result, AActor* Owner, const FVector& Location, const FVector& Extent, DWORD ExtraNodeFlags) override;
    // 0x00069628
    UBOOL LineCheck(FCheckResult& Result, AActor* Owner, const FVector& End, const FVector& Start, const FVector& Extent, DWORD ExtraNodeFlags, DWORD TraceFlags) override;
