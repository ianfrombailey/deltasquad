    // 0x0022821f. CT's name is Update (slot 0x1e0).
    UBOOL IsLastStage() override;
    // 0x00227fff (slot 0x1ec)
    UBOOL Initiate(APawn* Instigator) override;
    // 0x00228541 (slot 0x1fc)
    UBOOL FinishMarker() override;
    // 0x002281ad (slot 0x204)
    void OnCancel(APawn* Instigator) override;
    // 0x00228031 (slot 0x214). a member who strays from the trap goes back to it crouching.
    void ParticipantResume(APawn* Member, UGoalObject* Goal) override;
