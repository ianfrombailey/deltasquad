    // 0x00229395. CT's name is Update (slot 0x1e0).
    UBOOL IsLastStage() override;
    // 0x00229272 (slot 0x1e8). only a bot with a path to the marker's spot.
    UBOOL CanInitiateFor(APawn* P) override;
    // 0x002294bf (slot 0x1fc)
    UBOOL FinishMarker() override;
