    // 0x00219556. a dead victim ends the goals.
    UBOOL UpdatePre(FLOAT DeltaTime) override;
    // 0x002197a6. CT's name. low on health it rears back to kamikaze; shots from afar make it dodge.
    UBOOL ProcessStimulus(UStimulus* Stimulus) override;
    // 0x002195c3
    UBOOL OnActivate() override;
    // 0x00219759. lets go of the enemy it was riding.
    UBOOL OnShutdown() override;
    // 0x00219962. picks a maneuver: shoot, fly to a point, or land on the head of its enemy.
    void UpdateSelf(FLOAT DeltaTime) override;
