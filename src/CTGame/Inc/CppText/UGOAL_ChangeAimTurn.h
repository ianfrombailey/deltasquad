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
