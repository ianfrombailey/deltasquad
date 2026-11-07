    UGOAL_ThrowGrenade() = default;
    // 0x00207450
    UGOAL_ThrowGrenade(UClass* InGrenadeType, FName InThrowAnimation)
    {
        GrenadeType = InGrenadeType;
        ThrowAnimation = InThrowAnimation;
    }
    // 0x001fffb2
    explicit UGOAL_ThrowGrenade(FName InThrowAnimation)
    {
        GrenadeType = nullptr;
        ThrowAnimation = InThrowAnimation;
    }
    // 0x002171b5. the pawn calls it out and throws.
    void OnActivate() override;
    // 0x0021719f
    BYTE UpdateSelf(FLOAT DeltaTime) override;
