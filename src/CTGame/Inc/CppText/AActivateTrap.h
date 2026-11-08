    // 0x00210776. CT's name. counts the trap on each navigation point inside its radius, once.
    void IncrementRadiusTrapReferences();
    // 0x0021080e. CT's name. takes back what IncrementRadiusTrapReferences counted.
    void DecrementRadiusTrapReferences();
    // 0x002102b0. slot 0x198.
    INT AddMyMarker(AActor* Scout) override;
    // 0x00210913. slot 0x19c.
    void PostNavListBuild() override;
