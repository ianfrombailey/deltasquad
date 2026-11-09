    void PrePath() override;
    void PostPath() override;
    // 0x000f65a6. CT's name.
    AActor* AssociatedLevelGeometry() override;
    // 0x000f65c3. CT's name. the door's mover or one of its followers.
    UBOOL HasAssociatedLevelGeometry(AActor* Other) override;
    // 0x000f6b67. every link in and out of a door is marked as a door link.
    void PostaddReachSpecs(APawn* Scout) override;
    // 0x000f6630, slot 0x1f0
    void InitForPathFinding() override;
    // 0x000f6b30
    UBOOL IsIdentifiedAs(FName InName) override;
