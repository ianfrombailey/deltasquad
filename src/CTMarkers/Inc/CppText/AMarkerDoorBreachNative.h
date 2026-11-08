    // 0x002285ed. CT's name is Update (slot 0x1e0).
    UBOOL IsLastStage() override;
    // 0x002285b9 (slot 0x1ec)
    UBOOL Initiate(APawn* Instigator) override;
    // 0x00228a00 (slot 0x214). a member who lost its goto goal is sent back to its spot.
    void ParticipantResume(APawn* Member, UGoalObject* Goal) override;
