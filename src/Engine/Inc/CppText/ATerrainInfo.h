    // 0x00070064
    UPrimitive* GetPrimitive() override;
    void Serialize(FArchive& Ar) override;
    // 0x0006832d. 0 on a hit.
    UBOOL LineCheck(FCheckResult& Result, const FVector& End, const FVector& Start, const FVector& Extent, DWORD TraceFlags, UBOOL bUnknown);
