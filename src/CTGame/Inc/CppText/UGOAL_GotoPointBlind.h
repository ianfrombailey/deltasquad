    UGOAL_GotoPointBlind() = default;
    // 0x002072dd
    UGOAL_GotoPointBlind(const FVector& InGoal, FLOAT Tolerance, UBOOL bInStopUponCompletion)
    {
        Goal = InGoal;
        StopUponCompletion = bInStopUponCompletion;
        ToleranceSquared = Tolerance * Tolerance;
    }
    // 0x00213cbd. moves straight at the point, without a move target.
    void OnActivate() override;
    // 0x00213c4e. done within the tolerance.
    BYTE PreUpdate(FLOAT DeltaTime) override;
    // 0x00213bd5. done on arrival, or once the move timer runs out while not falling.
    BYTE UpdateSelf(FLOAT DeltaTime) override;
