    UGOAL_WaitUntilNear() = default;
    // 0x0021756e
    UGOAL_WaitUntilNear(AActor* InActor, FLOAT Distance)
    {
        Actor = InActor;
        DistanceSqr = Distance * Distance;
    }
    // 0x00217598
    BYTE UpdateSelf(FLOAT DeltaTime) override;
