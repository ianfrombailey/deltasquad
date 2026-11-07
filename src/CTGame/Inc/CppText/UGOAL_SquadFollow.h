    UGOAL_SquadFollow() = default;
    // 0x002232e1
    UGOAL_SquadFollow(AActor* InTarget, FLOAT InMinimumDistance, FLOAT InMaximumDistance) : UGOAL_Follow(InTarget, InMinimumDistance, InMaximumDistance) {}
    // 0x0021251b. the squad's formation offset.
    FVector GetFollowOffset() override;
