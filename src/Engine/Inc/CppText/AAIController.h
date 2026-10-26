    // 0x000313f5. CT's name. does nothing.
    virtual void AddReflexAnimGoal(FName AnimName, FName BoneName, UBOOL bLoop, FLOAT MaxTime, INT Channel) {}
    // 0x0005ec28. CT's name. does nothing.
    virtual void AddReflexSleepGoal(FLOAT MaxTime) {}
    // 0x0010266e. CT's name.
    void AdjustFromWall(const FVector& HitNormal, AActor* HitActor) override;
    // 0x000fd637. CT's name.
    void SetAdjustLocation(const FVector& NewLoc) override
    {
        bAdjusting = 1;
        AdjustLoc = NewLoc;
    }
