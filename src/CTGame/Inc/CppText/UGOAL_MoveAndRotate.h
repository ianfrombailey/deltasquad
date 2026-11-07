    UGOAL_MoveAndRotate() = default;
    // 0x00213dd5. looks at the point while moving.
    UGOAL_MoveAndRotate(const FVector& InLocation, const FVector& InLookAt, UBOOL bInExact)
    {
        Location = InLocation;
        LookAt = InLookAt;
        bUseRotator = 0;
        bExact = bInExact;
    }
    // 0x00226deb. turns to the rotation.
    UGOAL_MoveAndRotate(const FVector& InLocation, const FRotator& InRotation, UBOOL bInExact)
    {
        Location = InLocation;
        Rotation = InRotation;
        bUseRotator = 1;
        bExact = bInExact;
    }
    // 0x00216a38. looks at the point or turns to the rotation while moving.
    void OnActivate() override;
    // 0x0021694a
    void Deactivate() override;
    // 0x00216969. done once there and turned, or the move timer is 2 seconds past.
    BYTE UpdateSelf(FLOAT DeltaTime) override;
