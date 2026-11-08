    // 0x002014b6. CT's name (slot 0x1e4). members below health level 3.
    UBOOL IsRelevantFor(APawn* P) override { return P->HealthLevel < 3; }
    // 0x00225265 (slot 0x1f4). the most hurt member goes first; true unless that member is at full health level.
    UBOOL SortParticipants(INT Count, INT Sorted) override;
    // 0x002252dd. CT's name is Update (slot 0x1e0).
    UBOOL IsLastStage() override;
