    UGOAL_ChangeAimTurn() = default;
    // 0x002070ff
    UGOAL_ChangeAimTurn(AActor* InFocus, UBOOL bInEnableAim, UBOOL bInEnableTurn, UBOOL bInTurnExact, UBOOL bInEnableHead)
    {
        Focus = InFocus;
        AimTurnGoal = 0;
        EnableAim = bInEnableAim;
        EnableTurn = bInEnableTurn;
        TurnExact = bInTurnExact;
        EnableHead = bInEnableHead;
    }
    // 0x000afd8f
    UBOOL IsLatent() const override { return 0; }
    // 0x0021091f. points the bot at the focus actor, point or direction, then sets how the pawn turns.
    void OnActivate() override;
