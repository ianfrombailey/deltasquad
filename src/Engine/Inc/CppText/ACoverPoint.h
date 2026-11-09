    // 0x000f4d2b. works out the point's strafe, height, lean and corner values.
    INT AddMyMarker(AActor* Scout) override;
    // 0x0003226d. CT's name. a cover point whose provider is gone is disabled for good.
    UBOOL IsValidForTarget(const FVector& Target) override;
    // 0x00032258
    UBOOL IsNodeFree() override;
    // 0x000f6e77
    UBOOL IsValidAlongPath();
    // 0x000f7501
    void ClearNodeInfo() override;
