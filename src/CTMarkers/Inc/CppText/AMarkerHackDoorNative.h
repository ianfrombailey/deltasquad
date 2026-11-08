    // 0x00228a8f. CT's name is Update (slot 0x1e0).
    UBOOL IsLastStage() override;
    // 0x0022908a, shared with the demolition marker.
    UBOOL FinishMarker() override;
    // 0x00227c45, shared with the demolition marker.
    void OnCancel(APawn* Instigator) override;
