    UGOAL_Follow() = default;
    // 0x00207238
    UGOAL_Follow(AActor* InTarget, FLOAT InMinimumDistance, UBOOL InSucceedOnApproach)
    {
        SucceedOnApproach = InSucceedOnApproach;
        MatchSpeed = 0;
        MinimumDistance = InMinimumDistance;
        FollowTarget = InTarget;
        MaximumDistance = InMinimumDistance + 100.f;
    }
