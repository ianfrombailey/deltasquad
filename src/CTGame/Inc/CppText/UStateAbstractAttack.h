    // 0x00217749. the follow goal is deleted.
    void Destroy() override;
    // 0x0021792d
    void FixupSubObjectPointers() override;
    // 0x00226adb. red.
    FColor DebugColor() const override;
    // 0x00217765. the move mode is decided again.
    UBOOL Replan() override
    {
        ForceMoveModeDecision = 1;
        return 0;
    }
