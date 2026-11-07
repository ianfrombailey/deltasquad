    UGOAL_FinishingMove() = default;
    // 0x002071fd
    explicit UGOAL_FinishingMove(ACTPawn* InTarget) { Target = InTarget; }
    // 0x00210d86. drops the pawn back on the floor beside the corpse, or where it started.
    void Deactivate() override;
    // 0x00210f16. plays the paired kill when a move fits the target's side, else an ordinary melee attack.
    void OnActivate() override;
    // part of 0x00210f16. name invented.
    UBOOL TryFinishingMove(APawn* Victim);
