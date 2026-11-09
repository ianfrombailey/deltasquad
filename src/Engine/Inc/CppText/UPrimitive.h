    // slot 0x90. CT's name.
    virtual void Illuminate(AActor* Owner, UBOOL bChangedOnly) {}
    FBox    BoundingBox;
    FSphere BoundingSphere;

    void Serialize(FArchive& Ar) override;
    // 0x000b1abf. the bounding box, or the owner's collision cylinder grown by 1.
    virtual FBox GetCollisionBoundingBox(const AActor* Owner) const;
    // 0x000b1b87. the bounding box, or the owner's collision cylinder grown by 1, around the origin.
    virtual FBox GetRenderBoundingBox(const AActor* Owner);
    // 0x000b1c18. the bounding sphere, or one that reaches the owner's collision cylinder.
    virtual FSphere GetRenderBoundingSphere(const AActor* Owner);
    // 0x000b1d10. against the owner's collision cylinder; 0 on a hit.
    virtual UBOOL PointCheck(FCheckResult& Result, AActor* Owner, const FVector& Location, const FVector& Extent, DWORD ExtraNodeFlags);
    // 0x000b2044. against the owner's collision cylinder grown by the extent; 0 on a hit.
    virtual UBOOL LineCheck(FCheckResult& Result, AActor* Owner, const FVector& End, const FVector& Start, const FVector& Extent, DWORD ExtraNodeFlags, DWORD TraceFlags);
    // 0x000c8eb5. whether the owner collides as its cylinder.
    virtual UBOOL UseCylinderCollision(const AActor* Owner) { return 1; }
    // 0x000b1ce6. the half size used to test what the owner encroaches on: its collision cylinder.
    virtual FVector GetEncroachExtent(AActor* Owner);
    // 0x000b1aa5. the owner's location.
    virtual FVector GetEncroachCenter(AActor* Owner);
