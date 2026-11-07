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
    // 0x00217946
    void DebugOutputSelf(FOutputDevice& Ar) override;
    // 0x002179b1
    UBOOL OnActivate() override;
    // 0x002179f1
    UBOOL OnShutdown() override;
    // 0x00217c33
    FLOAT EstimateUtility(ACTBot* InBot, const ULocalSituation* Situation) override;

    // 0x00217cb8. slot 0xbc: queues a maneuver by its mask bit.
    virtual UBOOL PerformManeuver(INT Maneuver);

    // 0x00217821. CT's name.
    void SetMoveMode(INT Id);
    // 0x002177f8
    void ClearMoveMode();
    // 0x0021776c. CT's name is not known. goes defensive.
    void EnterDefensiveMode();
    // 0x0021779f. goes offensive.
    void EnterOffensiveMode();
    // 0x002177ca
    void UpdateOffensiveMode();
    // 0x00217a42. the enemy's direction, distance and visibility.
    void UpdateEnemyInfo();
