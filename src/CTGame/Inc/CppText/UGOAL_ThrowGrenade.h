    UGOAL_ThrowGrenade() = default;
    // 0x00207450
    UGOAL_ThrowGrenade(UClass* InGrenadeType, FName InThrowAnimation)
    {
        GrenadeType = InGrenadeType;
        ThrowAnimation = InThrowAnimation;
    }
